#include "Recast.h"

#include "Sift.h"

namespace nebula::fx
{

namespace
{
constexpr int spectrumSize = 4096, overlap = 16;   // at 44.1 or 48 kHz
constexpr double lowestPeakHz = 28.0, highestPeakHz = 7000.0, highestNoteHz = 2100.0;

// What counts as a peak: this far under the loudest frequency lately, less for the highs.
constexpr double loudestFallSeconds = 1.5;
constexpr float peakShare = 1.0e-3f, silentPower = 1.0e-10f, faintShare = 1.0e-6f;   // of power

// When the long windows are right: they show frequencies that go on alone. Those of a note that moves, or that short
// grains repeat, would take the place of several notes.
constexpr float steadyFrom = 0.98f, steadyShare = 0.95f;   // of the power around a peak
constexpr float lineReach = 30.0f;                   // Hz around a peak
constexpr float faintLine = 0.05f, faintSide = 0.03f;   // of the strongest line there, and of the middle one of a row
constexpr float nearestSide = 7.0f, furthestSide = 40.0f, evenly = 1.5f, widestRow = 0.095f;   // Hz, and a share of the frequency
constexpr float mostRise = 1.5f;

// What counts as a note. The strongest one takes its overtones with it, then the next is looked for in the rest.
constexpr int mostOvertones = 12;
constexpr float sameNote = 0.0163f;                  // 28 cents
constexpr float overtoneTrust = 0.88f;               // each overtone says less about the note
constexpr float candidateShare = 0.03f, weakestNote = 1.0e-3f;
constexpr int sureAfter = 4;                         // spectra of numSpectra that hold the note

constexpr double riseSeconds = 0.006, fallSeconds = 0.07;
constexpr int newAfter = 30;                         // quiet spectra, then the pitch starts afresh
constexpr float pitchShare = 0.045f;                 // of the way to the pitch heard, at each spectrum
constexpr double habit = 0.24 / 9;                   // semitones a pitch leans towards a note, for each spectrum that had it. More would hold wrong notes
constexpr int furthestPass = 5;                      // semitones a voice may glide to its next note
constexpr float leastPassed = 0.1f;                  // how loud it must still be, of the next note
constexpr float endingShare = 0.5f;                  // a note that has fallen this far, of its loudest lately, makes way
constexpr float stillShare = 0.35f, faintPartial = 0.02f;   // of a partial's power lately, for a note that is only masked. Of the strongest partial, to count
constexpr double sameTone = 0.6;                     // semitones
constexpr float quietestVoice = 1.0e-4f;             // of the loudest frequency

constexpr double levelSeconds = 1100.0 / 44100.0;    // window that the rhythm is measured with
constexpr double quickSeconds = 0.004, slowSeconds = 0.09, struckSeconds = 0.22, softSeconds = 100.0 / 44100.0;
constexpr double struckFrom = 1.15;
constexpr double matchSeconds = 1.5;
constexpr float mostMatch = 8.0f, mostAboveMatch = 3.0f;

constexpr int waveSize = 1024;                       // for one cycle
constexpr int mostSawOvertones = 40;
constexpr double brightestSawHz = 15000.0, highestShare = 0.45;   // of the sample rate
constexpr double softenerWidth = std::numbers::sqrt2;
constexpr float usualBright = 0.55f;                 // where the matters sound as they were designed
constexpr float sawCut = 4.0f, struckSawCut = 10.0f, brightOctaves = 4.0f;   // in overtones
constexpr float struckOvertone = 0.25f, brightOvertone = 0.3f;
constexpr double swayHz = 0.7, swaySeconds = 0.00056, swayAside = 1.6;
constexpr float matterDetune[] { 0.0025f, 0.0f, 0.0032f, 0.0032f };
constexpr double mostAside = 0.45;
constexpr int powersPerOctave = 4, numSawPowers = 48;   // of cuts from 1/4 of an overtone up

struct Overtone { double ratio, level; };
constexpr Overtone organLow[] { { 0.5, 0.35 }, { 1.0, 0.8 } }, organHigh[] { { 2.0, 0.5 }, { 3.0, 0.28 }, { 4.0, 0.2 }, { 6.0, 0.08 } };

double pitchOf (float hz) { return 69.0 + 12.0 * std::log2 (static_cast<double> (hz) / 440.0); }   // MIDI

// One bit for each semitone from the key, in the order of Scale.
constexpr unsigned scales[] { 0b111111111111, 0b111111111111, 0b101010110101, 0b010110101101, 0b100110101101, 0b001010010101, 0b010010101001 };

template <typename Overtones>
float meanPower (const Overtones& overtones)
{
    double sum = 0.0;
    for (const auto& o : overtones)
        sum += 0.5 * o.level * o.level;
    return static_cast<float> (sum);
}

template <typename Overtones>
std::vector<float> organWave (const Overtones& overtones)   // two cycles
{
    std::vector<float> wave (2 * waveSize + 1);
    for (std::size_t i = 0; i < wave.size(); ++i)
        for (const auto& o : overtones)
            wave[i] += static_cast<float> (o.level * std::sin (2.0 * std::numbers::pi * o.ratio * static_cast<double> (i) / waveSize + o.ratio));
    return wave;
}

// place in cycles
float read (const float* wave, double place)
{
    const double at = place * waveSize;
    const int whole = static_cast<int> (at);
    const float part = static_cast<float> (at - static_cast<double> (whole));
    return wave[whole] + part * (wave[whole + 1] - wave[whole]);
}

double withinOne (double cycles) { return cycles >= 1.0 ? cycles - 1.0 : cycles; }
double withinTwo (double cycles) { return cycles >= 2.0 ? cycles - 2.0 : cycles < 0.0 ? cycles + 2.0 : cycles; }

double shareFor (double seconds, double samples, double sampleRate) { return 1.0 - std::exp (-samples / (seconds * sampleRate)); }
}

void RecastLine::prepare (double sampleRate)
{
    const int newSize = spectrumSize * sizeFactor (sampleRate), newHop = newSize / overlap;
    quickShare = shareFor (quickSeconds, 1.0, sampleRate);
    slowShare = shareFor (slowSeconds, 1.0, sampleRate);
    struckFall = static_cast<float> (std::exp (-1.0 / (struckSeconds * sampleRate)));
    struckShare = static_cast<float> (shareFor (softSeconds, 1.0, sampleRate));
    riseShare = static_cast<float> (shareFor (riseSeconds, newHop, sampleRate));
    fallShare = static_cast<float> (shareFor (fallSeconds, newHop, sampleRate));
    loudestFall = static_cast<float> (std::exp (-2.0 * newHop / (loudestFallSeconds * sampleRate)));

    const double half = 0.5 * levelSeconds * sampleRate / interval;   // intervals
    levelWindow.resize (2 * static_cast<std::size_t> (std::ceil (half)));
    double sum = 0.0;
    for (std::size_t i = 0; i < levelWindow.size(); ++i)
    {
        const double off = (static_cast<double> (i) + 0.5 - 0.5 * static_cast<double> (levelWindow.size())) / half;
        const double weight = std::abs (off) < 1.0 ? 0.5 + 0.5 * std::cos (std::numbers::pi * off) : 0.0;
        levelWindow[i] = static_cast<float> (weight);
        sum += weight;
    }
    for (auto& weight : levelWindow)
        weight /= static_cast<float> (sum);
    steady.prepare (sampleRate, newSize, newHop);
    const int newLater = (steady.lookahead() - newSize / 2 + newHop - 1) / newHop * newHop;
    energies.resize (static_cast<std::size_t> ((2 * newSize + newLater) / interval));

    rate = sampleRate;
    makeWaves();
    SpectralLine::prepare (sampleRate, newSize, overlap, true, newLater);
}

void RecastLine::makeWaves()
{
    sineWave.resize (waveSize + 1);
    for (std::size_t i = 0; i < sineWave.size(); ++i)
        sineWave[i] = static_cast<float> (std::sin (2.0 * std::numbers::pi * static_cast<double> (i) / waveSize));
    organLows = organWave (organLow);
    organHighs = organWave (organHigh);
    sawWaves.assign (static_cast<std::size_t> (mostSawOvertones) + 1, std::vector<float> (waveSize + 1));
    squareWaves = sawWaves;
    for (std::size_t n = 1; n < sawWaves.size(); ++n)
        for (std::size_t i = 0; i <= waveSize; ++i)
        {
            const float overtone = sineWave[i * n % waveSize] / static_cast<float> (n);
            sawWaves[n][i] = sawWaves[n - 1][i] + overtone;
            squareWaves[n][i] = squareWaves[n - 1][i] + (n % 2 == 1 ? overtone : 0.0f);
        }
    sawPowers.resize (static_cast<std::size_t> (numSawPowers));
    squarePowers.resize (sawPowers.size());
    for (std::size_t i = 0; i < sawPowers.size(); ++i)
    {
        const double edge = 0.25 * std::exp2 (static_cast<double> (i) / powersPerOctave);
        double sum = 0.0, odd = 0.0;
        for (int n = 1; n <= mostSawOvertones; ++n)
        {
            const double one = 0.5 / (n * n * (1.0 + std::pow (n / edge, 4.0)));
            sum += one;
            odd += n % 2 == 1 ? one : 0.0;
        }
        sawPowers[i] = static_cast<float> (sum);
        squarePowers[i] = static_cast<float> (odd);
    }
    for (std::size_t c = 0; c < voices.size(); ++c)
    {
        auto& voice = voices[c];
        const auto sides = sidesOf (c);
        voice.left.jump (sides[0]);
        voice.right.jump (sides[1]);
        const double highest = 440.0 * std::exp2 ((lowestNote + static_cast<double> (c) + 0.5 - 69.0) / 12.0);
        const double most = std::min (brightestSawHz, highestShare * rate) / highest;
        const auto overtones = static_cast<std::size_t> (std::clamp (most, 1.0, static_cast<double> (mostSawOvertones)));
        voice.waves = { sawWaves[overtones].data(), squareWaves[overtones].data() };
    }
}

std::array<float, 2> RecastLine::sidesOf (std::size_t note) const
{
    const double turn = (static_cast<double> (note) - 12.0) * 0.6180339887;   // neighbours stand apart
    const double aside = mostAside * (2.0 * (turn - std::floor (turn)) - 1.0);
    return { static_cast<float> (std::sqrt (1.0 - aside)), static_cast<float> (std::sqrt (1.0 + aside)) };
}

void RecastLine::shapeSpectrum()
{
    lastBin = std::min (bins - 2, static_cast<int> (highestPeakHz * size / rate) + 1);
    power.resize (static_cast<std::size_t> (bins));
    peaks.reserve (static_cast<std::size_t> (bins));
    separated.reserve (static_cast<std::size_t> (bins));
    lineLevels.reserve (256);
    add (&RecastLine::measure, 0, bins, 1.5);
    for (int band = 0; band < 2; ++band)
    {
        add (&RecastLine::takeLong, band, 1, 2000.0);
        for (int pass = 0; pass < steady.passesOf (band); ++pass)
            add (&RecastLine::transformLong, 100 * band + pass, SteadyLines::sizeOf (band) / 2, SplitFourier::costOf (pass));
    }
    add (&RecastLine::findLines, 0, 1, 12000.0);
    add (&RecastLine::collectPeaks, 0, lastBin, 4.0);
    add (&RecastLine::separateLows, 0, 1, 20000.0);
    add (&RecastLine::findNote, 0, mostNotes, 12000.0);
    add (&RecastLine::keepNotes, 0, 1, 500.0);
}

void RecastLine::forget()
{
    loudest = peakPower = 0.0f;
    peaks.clear();
    steady.forget();
    notesLeft = 0;
    finding = {};
    spectra = {};
    partials = {};
    newest = 0;
    for (std::size_t c = 0; c < voices.size(); ++c)
    {
        auto& voice = voices[c];
        const auto sides = sidesOf (c);
        Voice fresh;
        fresh.left.jump (sides[0]);
        fresh.right.jump (sides[1]);
        fresh.waves = voice.waves;
        voice = fresh;
    }
    shown.fill (-1);
    std::fill (energies.begin(), energies.end(), 0.0f);
    quick = slow = 0.0;
    struck = softStruck = 0.0f;
    gain = {};
    isFirst = true;
    swayTime = 0.0;
    compared = 0.0;
    match.reset();
}

void RecastLine::measure (int, int from, int to)
{
    if (from == 0)
        peakPower = 0.0f;
    for (int i = from; i < to; ++i)
    {
        const auto k = static_cast<std::size_t> (i);
        power[k] = powerOf (k);
        peakPower = std::max (peakPower, power[k]);
    }
    if (to == bins)
        loudest = std::max (peakPower, loudest * loudestFall);
}

void RecastLine::collectPeaks (int, int from, int to)
{
    if (from == 0)
        peaks.clear();
    if (peakPower < silentPower)
        return;
    const float least = std::max (silentPower, faintShare * peakPower);
    for (int i = std::max (2, from); i < to; ++i)
    {
        const auto k = static_cast<std::size_t> (i);
        const float here = power[k];
        if (! (here > least && here > power[k - 1] && here >= power[k + 1] && here > power[k - 2] && here >= power[k + 2]))
            continue;
        const float a = std::log (power[k - 1] + 1.0e-20f), b = std::log (here), c = std::log (power[k + 1] + 1.0e-20f);
        const double hz = (i + 0.5 * static_cast<double> (a - c) / static_cast<double> (a - 2.0f * b + c)) * rate / size;
        if (hz > lowestPeakHz && hz < highestPeakHz && here > loudest * peakShare * static_cast<float> (std::clamp (300.0 / hz, 0.05, 2.0)))
            peaks.push_back ({ static_cast<float> (hz), here, std::sqrt (here) });
    }
}

// Three lines or more, evenly apart: one note that starts again and again.
bool RecastLine::isRepeated (const SteadyLines::Line& line) const
{
    const auto& lines = steady.found();
    const auto isThere = [&] (float hz) { return std::any_of (lines.begin(), lines.end(), [&] (const auto& l) { return std::abs (l.hz - hz) < evenly && l.power > faintSide * line.power; }); };
    return std::any_of (lines.begin(), lines.end(), [&] (const auto& l)
    {
        const float apart = std::abs (l.hz - line.hz);
        return apart > nearestSide && apart < std::min (furthestSide, widestRow * line.hz) && l.power > faintSide * line.power
            && (isThere (2.0f * line.hz - l.hz) || isThere (2.0f * l.hz - line.hz));
    });
}

// One low peak can hold several notes. The long windows then put their own lines in its place, as loud as they are now.
void RecastLine::separateLows (int, int, int)
{
    const auto& lines = steady.found();
    if (peaks.empty())
        return;
    // What the short window would show of these lines, against what it does show.
    const double perHz = size / rate;
    const auto lows = static_cast<std::size_t> (static_cast<double> (SteadyLines::highestHz) * perHz) + 4;
    std::array<std::complex<float>, 128> shownLeft {}, shownRight {};
    for (const auto& line : lines)
    {
        const double place = static_cast<double> (line.hz) * perHz;
        const int nearest = static_cast<int> (std::lround (place));
        const double off = nearest - place, turn = std::sin (std::numbers::pi * off) / std::numbers::pi;
        for (int d = -8; d <= 8; ++d)
        {
            const int k = nearest + d;
            if (k < 0 || k >= static_cast<int> (lows))
                continue;
            const double x = off + d, below = x * (1.0 - x * x);
            const auto seen = static_cast<float> (std::abs (x) < 1.0e-5 ? 1.0 : std::abs (std::abs (x) - 1.0) < 1.0e-5 ? 0.5 : (d % 2 == 0 ? turn : -turn) / below);
            shownLeft[static_cast<std::size_t> (k)] += seen * line.left;
            shownRight[static_cast<std::size_t> (k)] += seen * line.right;
        }
    }
    lineLevels.clear();
    for (const auto& line : lines)
    {
        const auto nearest = static_cast<std::size_t> (std::lround (static_cast<double> (line.hz) * perHz));
        float shown = 1.0e-20f, real = 0.0f;
        for (std::size_t k = nearest < 2 ? 0 : nearest - 2; k <= nearest + 2 && k < lows; ++k)
        {
            shown += 0.5f * (std::norm (shownLeft[k]) + std::norm (shownRight[k]));
            real += power[k];
        }
        lineLevels.push_back (line.power * std::min (real / shown, mostRise));
    }
    const auto isPeak = [this] (float hz, float level) { return static_cast<double> (hz) > lowestPeakHz && level > silentPower && level > loudest * peakShare * std::clamp (300.0f / hz, 0.05f, 2.0f); };
    separated.clear();
    for (std::size_t p = 0; p < peaks.size(); ++p)
    {
        const auto& peak = peaks[p];
        const float from = std::max (peak.hz - lineReach, p == 0 ? 0.0f : 0.5f * (peaks[p - 1].hz + peak.hz));
        const float to = std::min (peak.hz + lineReach, p + 1 == peaks.size() ? 1.0e6f : 0.5f * (peak.hz + peaks[p + 1].hz));
        const auto isHere = [&] (std::size_t i) { return lines[i].hz > from && lines[i].hz <= to && isPeak (lines[i].hz, lineLevels[i]); };
        float most = 0.0f, all = 0.0f, sure = 0.0f;
        if (peak.hz < SteadyLines::highestHz)
            for (std::size_t i = 0; i < lines.size(); ++i)
                if (isHere (i))
                {
                    most = std::max (most, lineLevels[i]);
                    all += lineLevels[i];
                }
        const auto before = separated.size();
        for (std::size_t i = 0; i < lines.size() && most > 0.0f; ++i)
            if (isHere (i) && lineLevels[i] > faintLine * most && lines[i].steady >= steadyFrom && ! isRepeated (lines[i]))
            {
                separated.push_back ({ lines[i].hz, lineLevels[i], std::sqrt (lineLevels[i]) });
                sure += lineLevels[i];
            }
        if (sure <= steadyShare * all)
        {
            separated.resize (before);
            separated.push_back (peak);
        }
    }
    std::swap (peaks, separated);
    if (peaks.size() > mostPeaks)   // noise
    {
        std::nth_element (peaks.begin(), peaks.begin() + mostPeaks, peaks.end(), [] (const Peak& a, const Peak& b) { return a.power > b.power; });
        peaks.resize (mostPeaks);
    }
}

void RecastLine::findNote (int, int from, int)
{
    if (from == 0)
        notesLeft = peaks.empty() ? 0 : std::clamp (wanted.notes, 1, mostNotes);
    if (notesLeft == 0)
        return;
    --notesLeft;
    float strongest = 0.0f;
    for (const auto& p : peaks)
        strongest = std::max (strongest, p.power);
    if (strongest < weakestNote * peakPower)
    {
        notesLeft = 0;
        return;
    }
    const auto overtoneOf = [] (float hz, float note)   // 0 for none
    {
        const float ratio = hz / note;
        const int n = static_cast<int> (ratio + 0.5f);
        return n >= 1 && n <= mostOvertones && std::abs (ratio - static_cast<float> (n)) < sameNote * static_cast<float> (n) ? n : 0;
    };
    std::array<float, mostOvertones + 1> trust {};
    for (std::size_t n = 1; n < trust.size(); ++n)
        trust[n] = n == 1 ? 1.0f : trust[n - 1] * overtoneTrust;
    const Peak* best = nullptr;
    float bestScore = 0.0f;
    for (const auto& candidate : peaks)
    {
        if (candidate.hz >= highestNoteHz || candidate.power <= candidateShare * strongest)
            continue;
        float score = 0.0f;
        for (const auto& p : peaks)
            score += p.root * trust[static_cast<std::size_t> (overtoneOf (p.hz, candidate.hz))];
        if (score > bestScore)
        {
            bestScore = score;
            best = &candidate;
        }
    }
    if (best == nullptr)
    {
        notesLeft = 0;
        return;
    }
    const float hz = best->hz, own = best->power;
    float whole = 0.0f;
    for (auto& p : peaks)
        if (const int n = overtoneOf (p.hz, hz); n > 0)
        {
            whole += p.power;
            const auto overtone = static_cast<float> (n);
            p.power = &p == best ? 0.0f : std::max (0.0f, p.power - 2.0f * own / (overtone * std::sqrt (overtone)));
            p.root = std::sqrt (p.power);
        }
    auto& heard = finding[placeInScale (hz)];
    heard = { std::hypot (heard.level, std::sqrt (whole)), hz };
}

bool RecastLine::isInScale (std::size_t note) const
{
    const int fromKey = (lowestNote + static_cast<int> (note) + 12 - wanted.key) % 12;
    return (scales[static_cast<std::size_t> (wanted.scale)] >> fromKey & 1u) != 0;
}

int RecastLine::timesHeard (std::size_t note, int newestSpectra) const
{
    int times = 0;
    for (std::size_t back = 0; back < static_cast<std::size_t> (newestSpectra); ++back)
        times += spectra[(newest + spectra.size() - back) % spectra.size()][note].level > 0.0f ? 1 : 0;
    return times;
}

// The nearest one. Between two of them, rather the one that has had it lately, so that it does not waver.
std::size_t RecastLine::placeInScale (float hz) const
{
    const double exact = pitchOf (hz) - lowestNote;
    std::size_t best = 0;
    double least = 1000.0;
    for (std::size_t note = 0; note < finding.size(); ++note)
    {
        const double off = std::abs (exact - static_cast<double> (note));
        if (off - 1.0 >= least || ! isInScale (note))
            continue;
        if (const double cost = off - habit * timesHeard (note); cost < least)
        {
            least = cost;
            best = note;
        }
    }
    return best;
}

void RecastLine::keepNotes (int, int, int)
{
    if (isTuned())
        followPartials();
    newest = (newest + 1) % spectra.size();
    spectra[newest] = finding;
    finding = {};
}

// The attack of another note can hide a held one for some 30 ms. Its partials then stay, while those of a note that ends fall.
void RecastLine::followPartials()
{
    for (std::size_t note = 0; note < partials.size(); ++note)
    {
        auto& own = partials[note];
        const bool isHeard = finding[note].level > 0.0f;
        if (isHeard)
            own.hz = finding[note].hz;
        if (own.hz <= 0.0f)
            continue;
        const float least = faintPartial * *std::max_element (own.power.begin(), own.power.end());
        own.isStill = least > 0.0f;
        for (std::size_t n = 0; n < own.power.size(); ++n)
        {
            const auto k = static_cast<std::size_t> (std::lround (static_cast<double> (own.hz) * static_cast<double> (n + 1) * size / rate));
            const float now = k + 1 < power.size() ? std::max ({ power[k - 1], power[k], power[k + 1] }) : 0.0f;
            if (own.power[n] > least && now < stillShare * own.power[n])
                own.isStill = false;
            if (isHeard)
                own.power[n] = std::max (now, 0.9f * own.power[n]);
        }
        if (! isHeard && ! own.isStill)
            own = {};
    }
}

// Still there, and not itself the new note: a pitch that slides, or a scale that changes, takes its voice along.
bool RecastLine::isMasked (std::size_t note, float byHz) const
{
    return partials[note].isStill && std::abs (pitchOf (byHz) - pitchOf (partials[note].hz)) > sameTone;
}

// The newest spectrum is a few ahead of the one that plays.
bool RecastLine::isEnding (std::size_t note) const
{
    float most = 0.0f;
    for (const auto& s : spectra)
        most = std::max (most, s[note].level);
    return spectra[newest][note].level < endingShare * most;
}

// With a scale, a voice whose note ends glides on to a new one close by, instead of fading beside it.
void RecastLine::passVoicesOn (const Notes& now)
{
    for (std::size_t c = 0; c < voices.size(); ++c)
        voices[c].isPassedOn = voices[c].isPassedOn && now[c].level > 0.0f && isEnding (c);
    for (std::size_t c = 0; c < voices.size(); ++c)
    {
        if (now[c].level <= 0.0f || voices[c].level > 0.0f || voices[c].isPassedOn || timesHeard (c) < sureAfter)
            continue;
        const int here = static_cast<int> (c);
        int from = -1;
        for (int d = std::max (0, here - furthestPass); d <= std::min (numNotes - 1, here + furthestPass); ++d)
        {
            const auto place = static_cast<std::size_t> (d);
            if (voices[place].sounds && voices[place].level > leastPassed * now[c].level && (now[place].level <= 0.0f || isEnding (place)) && ! isMasked (place, now[c].hz)
                && (from < 0 || std::abs (d - here) < std::abs (from - here)))
                from = d;
        }
        if (from < 0)
            continue;
        auto& last = voices[static_cast<std::size_t> (from)];
        std::swap (voices[c], last);
        std::swap (voices[c].waves, last.waves);         // they belong to the note
        voices[c].quietFor = 0;
        last.isPassedOn = true;
        for (auto& place : shown)
            if (place == from)
                place = here;
    }
}

// Once a spectrum: where the voices are when the next one follows.
void RecastLine::nextNotes()
{
    const auto& now = spectra[(newest + spectra.size() - static_cast<std::size_t> (middle)) % spectra.size()];
    const float quietest = quietestVoice * std::sqrt (loudest) + 1.0e-7f;
    if (isTuned())
        passVoicesOn (now);
    const float retune = wanted.retuneMs <= 0.0f ? 1.0f : static_cast<float> (shareFor (0.001 * static_cast<double> (wanted.retuneMs), hop, rate));
    for (std::size_t c = 0; c < voices.size(); ++c)
    {
        auto& voice = voices[c];
        const auto& heard = now[c];
        const int times = timesHeard (c);
        const auto sides = sidesOf (c);
        const auto moveTo = [this] (Glide& side, float home) { side.aim (std::abs (home - side.now) < 0.001f ? home : side.now + pitchShare * (home - side.now), hop); };
        moveTo (voice.left, sides[0]);
        moveTo (voice.right, sides[1]);
        const bool wasNew = voice.quietFor > newAfter;
        if (heard.level > 0.0f)
        {
            if (wasNew)
                voice.hz = heard.hz;
            if (isTuned())
                voice.hz *= std::exp2 (retune * static_cast<float> (lowestNote + static_cast<int> (c) - pitchOf (voice.hz)) / 12.0f);
            else
                voice.hz += pitchShare * (heard.hz - voice.hz);
            voice.quietFor = 0;
        }
        else
            voice.quietFor = std::min (voice.quietFor + 1, 1000);
        const float target = times >= sureAfter && ! (isTuned() && voice.isPassedOn) ? heard.level : 0.0f;
        const bool wasSilent = voice.level == 0.0f;
        voice.level += (target > voice.level ? riseShare : fallShare) * (target - voice.level);
        if (target == 0.0f && voice.level < quietest)
            voice.level = 0.0f;
        if (wasSilent && voice.level == 0.0f)
        {
            voice.sounds = false;
            voice.left.jump (sides[0]);
            voice.right.jump (sides[1]);
            continue;
        }
        const float cyclesPerSample = voice.hz / static_cast<float> (rate);
        if (! voice.sounds || wasNew)
            voice.pitch.jump (cyclesPerSample);
        if (! voice.sounds)
        {
            voice.sounds = true;
            voice.loudness.jump (0.0f);
            voice.first = voice.second = {};
            for (auto& s : voice.softener)
                s = {};
        }
        voice.loudness.aim (voice.level, hop);
        voice.pitch.aim (cyclesPerSample, hop);
    }
    showNotes();
}

// A note keeps its place in the picture for as long as it sounds.
void RecastLine::showNotes()
{
    const float least = 0.02f * std::sqrt (loudest);
    const auto isLoud = [&] (int c) { return voices[static_cast<std::size_t> (c)].level > least; };
    for (auto& place : shown)
        if (place >= 0 && ! isLoud (place))
            place = -1;
    for (auto& place : shown)
    {
        if (place >= 0)
            continue;
        for (int c = 0; c < numNotes; ++c)
            if (isLoud (c) && std::find (shown.begin(), shown.end(), c) == shown.end()
                && (place < 0 || voices[static_cast<std::size_t> (c)].level > voices[static_cast<std::size_t> (place)].level))
                place = c;
    }
}

void RecastLine::report (FxNow& now) const
{
    for (std::size_t i = 0; i < shown.size(); ++i)
    {
        if (shown[i] < 0 || loudest <= 0.0f)
            continue;
        const auto& voice = voices[static_cast<std::size_t> (shown[i])];
        now.recastPitch[i] = 69.0f + 12.0f * std::log2 (voice.hz / 440.0f);
        now.recastLevel[i] = std::min (1.0f, voice.level / std::sqrt (loudest));
    }
}

void RecastLine::advance()
{
    // The sound that has just come in.
    if (time >= interval)
    {
        double sum = 0.0;
        for (auto t = time - interval; t < time; ++t)
            sum += 0.5 * static_cast<double> (input[0][placeOf (t)] * input[0][placeOf (t)] + input[1][placeOf (t)] * input[1][placeOf (t)]);
        energies[static_cast<std::size_t> (time / interval - 1) % energies.size()] = static_cast<float> (sum / interval);
    }
    for (auto t = time - interval + 1; t <= time; ++t)
        if (t % steady.step() == 0)
            steady.hear (input, t);
    if (time % hop == 0)
        nextNotes();
    SpectralLine::advance();
    listenToRhythm();
    aimMatter();
    aimLevel (aimVoices());
    isFirst = false;
}

// How freshly the sound was struck, up to the end of this interval.
void RecastLine::listenToRhythm()
{
    for (auto t = time - latency(); t < time - latency() + interval; ++t)
    {
        const float l = t < 0 ? 0.0f : input[0][placeOf (t)], r = t < 0 ? 0.0f : input[1][placeOf (t)];
        const double now = 0.5 * static_cast<double> (l * l + r * r);
        quick += quickShare * (now - quick);
        slow += slowShare * (now - slow);
        const double rise = std::sqrt (std::max (quick, 1.0e-12) / std::max (slow, 1.0e-12)) - struckFrom;
        struck = std::max (struck * struckFall, static_cast<float> (std::clamp (rise, 0.0, 1.0)));
        softStruck += struckShare * (struck - softStruck);
    }
}

void RecastLine::aimMatter()
{
    const auto move = [this] (Glide& glide, float target, float share = 1.0f)
    {
        if (isFirst)
            glide.jump (target);
        else
            glide.aim (std::abs (target - glide.now) < 1.0e-4f ? target : glide.now + share * (target - glide.now));
    };
    const auto blending = static_cast<float> (shareFor (0.3 * blendSeconds, interval, rate));
    float apart = 0.0f;
    for (std::size_t m = 0; m < shares.size(); ++m)
    {
        const float target = m == static_cast<std::size_t> (wanted.matter) ? 1.0f : 0.0f;
        if (! isFirst && std::abs (shares[m].now - target) < 1.0e-4f)
            shares[m].jump (target);
        else
            move (shares[m], target, blending);
        apart += (shares[m].now + interval * shares[m].step) * matterDetune[m];
    }
    move (detune, apart);
    const double amount = 0.5 * std::numbers::pi * std::clamp (static_cast<double> (wanted.amount), 0.0, 1.0);
    move (direct, static_cast<float> (std::cos (amount)));
    move (wet, static_cast<float> (std::sin (amount)));
    const float bright = std::clamp (wanted.bright, 0.0f, 1.0f);
    move (overtone, struckOvertone * softStruck * bright / usualBright + brightOvertone * std::max (0.0f, bright - usualBright) / (1.0f - usualBright));
    move (highs, bright / usualBright);
    cut = (sawCut + struckSawCut * softStruck) * std::exp2 (brightOctaves * (bright - usualBright));
}

float RecastLine::aimVoices()
{
    const auto atEnd = [] (const Glide& g) { return g.now + interval * g.step; };
    const float sine = atEnd (shares[0]), organ = atEnd (shares[1]), saw = atEnd (shares[2]), square = atEnd (shares[3]);
    const float place = std::clamp (std::log2 (cut * 4.0f) * powersPerOctave, 0.0f, numSawPowers - 1.001f);
    const auto whole = static_cast<std::size_t> (place);
    const auto atCut = [&] (const std::vector<float>& powers) { return powers[whole] + (place - static_cast<float> (whole)) * (powers[whole + 1] - powers[whole]); };
    static const float lows = meanPower (organLow), organTop = meanPower (organHigh);
    const float each = sine * sine * 0.5f * (1.0f + atEnd (overtone) * atEnd (overtone)) + organ * organ * (lows + organTop * atEnd (highs) * atEnd (highs)) + saw * saw * atCut (sawPowers)
                     + square * (square + 2.0f * saw) * atCut (squarePowers);   // the overtones they share add up

    swayTime += swayHz * interval / rate;
    swayTime -= std::floor (swayTime);
    const bool hasEdges = shares[2].now > 0.0f || saw > 0.0f || shares[3].now > 0.0f || square > 0.0f, isOrgan = shares[1].now > 0.0f || organ > 0.0f;
    float sum = 0.0f;
    for (std::size_t c = 0; c < voices.size(); ++c)
    {
        auto& voice = voices[c];
        if (! voice.sounds)
            continue;
        const float loud = atEnd (voice.loudness);
        sum += loud * loud * each;
        if (isOrgan)
            for (std::size_t side = 0; side < 2; ++side)
            {
                const double depth = swaySeconds * static_cast<double> (voice.hz);
                voice.sway[side].aim (static_cast<float> (depth * std::sin (2.0 * std::numbers::pi * swayTime + swayAside * static_cast<double> (side) + static_cast<double> (c))));
            }
        if (! hasEdges)
        {
            voice.first = voice.second = {};
            voice.softener[0].now = 0.0f;
            continue;
        }
        const double g = std::tan (std::numbers::pi * std::min (highestShare, static_cast<double> (cut * atEnd (voice.pitch))));
        const double a1 = 1.0 / (1.0 + g * (g + softenerWidth));
        const double targets[] { a1, g * a1, g * g * a1 };
        const bool isFresh = voice.softener[0].now == 0.0f;
        for (std::size_t i = 0; i < 3; ++i)
            if (isFresh)
                voice.softener[i].jump (static_cast<float> (targets[i]));
            else
                voice.softener[i].aim (static_cast<float> (targets[i]));
    }
    return sum;
}

// The mean power of the sound around the end of this interval.
double RecastLine::sourceEnergy() const
{
    const auto end = (time - latency()) / interval + 1 - static_cast<std::int64_t> (levelWindow.size() / 2);
    double sum = 0.0;
    for (std::size_t i = 0; i < levelWindow.size(); ++i)
        if (const auto at = end + static_cast<std::int64_t> (i); at >= 0)
            sum += static_cast<double> (levelWindow[i] * energies[static_cast<std::size_t> (at) % energies.size()]);
    return sum;
}

// The voices are as loud as the sound at every moment. That is the rhythm.
void RecastLine::aimLevel (float voicePower)
{
    const double source = time < latency() ? 0.0 : sourceEnergy();
    const auto power = static_cast<double> (voicePower);
    float usual = match.follow (0.0, 0.0, 0.0, mostMatch);
    if (power > 0.01 * source && source > 0.0)
    {
        compared += interval / rate;
        usual = match.follow (source, power, interval / rate / std::min (compared, matchSeconds), mostMatch);
    }
    gain.aim (power > 0.0 ? std::min (static_cast<float> (std::sqrt (source / power)), mostAboveMatch * usual) : 0.0f);
}

// What every voice shares, for each of the next samples.
void RecastLine::shareGlides (int numSamples)
{
    const auto isHeard = [this] (std::size_t m) { return shares[m].now != 0.0f || shares[m].step != 0.0f; };
    for (std::size_t m = 0; m < heardMatters.size(); ++m)
        heardMatters[m] = isHeard (m);
    auto each = shares;
    auto over = overtone, top = highs, apart = detune;
    for (std::size_t i = 0; i < static_cast<std::size_t> (numSamples); ++i)
    {
        const float off = apart.next();
        shared.pace[0][i] = static_cast<double> (1.0f + off);
        shared.pace[1][i] = static_cast<double> (1.0f - off);
        for (std::size_t m = 0; m < each.size(); ++m)
            shared.share[m][i] = each[m].next();
        shared.over[i] = over.next();
        shared.top[i] = top.next();
    }
}

// In short loops, one step of the work after the other, because that is much quicker than sample by sample.
void RecastLine::play (Voice& voice, int numSamples)
{
    const auto n = static_cast<std::size_t> (numSamples);
    Block<float> loud, pitch;
    for (std::size_t i = 0; i < n; ++i)
    {
        loud[i] = voice.loudness.next();
        pitch[i] = voice.pitch.next();
    }
    const bool hasEdges = heardMatters[2] || heardMatters[3];
    std::array<Block<float>, 2> sound {}, raw {};
    for (std::size_t side = 0; side < 2; ++side)
    {
        Block<double> phase, cycle;
        double at = voice.phase[side];
        for (std::size_t i = 0; i < n; ++i)
        {
            at = withinTwo (at + static_cast<double> (pitch[i]) * shared.pace[side][i]);
            phase[i] = at;
            cycle[i] = withinOne (at);
        }
        voice.phase[side] = at;
        if (heardMatters[0])
            for (std::size_t i = 0; i < n; ++i)
                sound[side][i] += shared.share[0][i] * (read (sineWave.data(), cycle[i]) + shared.over[i] * read (sineWave.data(), withinOne (2.0 * cycle[i])));
        if (heardMatters[1])
            for (std::size_t i = 0; i < n; ++i)
            {
                const double place = withinTwo (phase[i] + static_cast<double> (voice.sway[side].next()));
                sound[side][i] += shared.share[1][i] * (read (organLows.data(), place) + shared.top[i] * read (organHighs.data(), place));
            }
        if (heardMatters[2])
            for (std::size_t i = 0; i < n; ++i)
                raw[side][i] = shared.share[2][i] * read (voice.waves.saw, cycle[i]);
        if (heardMatters[3])
            for (std::size_t i = 0; i < n; ++i)
                raw[side][i] += shared.share[3][i] * read (voice.waves.square, cycle[i]);
    }
    if (hasEdges)
    {
        auto softener = voice.softener;
        auto first = voice.first, second = voice.second;
        for (std::size_t i = 0; i < n; ++i)
        {
            const float a = softener[0].next(), b = softener[1].next(), c = softener[2].next();
            for (std::size_t side = 0; side < 2; ++side)
            {
                const float v3 = raw[side][i] - second[side];
                const float v1 = a * first[side] + b * v3, v2 = second[side] + b * first[side] + c * v3;
                first[side] = 2.0f * v1 - first[side];
                second[side] = 2.0f * v2 - second[side];
                sound[side][i] += v2;
            }
        }
        voice.softener = softener;
        voice.first = first;
        voice.second = second;
    }
    for (std::size_t i = 0; i < n; ++i)
    {
        mixLeft[i] += voice.left.next() * loud[i] * sound[0][i];
        mixRight[i] += voice.right.next() * loud[i] * sound[1][i];
    }
}

void RecastLine::process (const float* inLeft, const float* inRight, float* outLeft, float* outRight, int numSamples)
{
    std::fill_n (mixLeft.begin(), numSamples, 0.0f);
    std::fill_n (mixRight.begin(), numSamples, 0.0f);
    shareGlides (numSamples);
    for (auto& voice : voices)
        if (voice.sounds)
            play (voice, numSamples);
    for (int i = 0; i < numSamples; ++i, ++time)
    {
        for (auto* glide : { &shares[0], &shares[1], &shares[2], &shares[3], &overtone, &highs, &detune, &direct, &wet, &gain })
            glide->next();
        take (placeOf (time), inLeft[i], inRight[i]);
        const auto late = placeOf (time - latency());
        const auto k = static_cast<std::size_t> (i);
        const float level = wet.now * gain.now;
        outLeft[i] = direct.now * input[0][late] + level * mixLeft[k];
        outRight[i] = direct.now * input[1][late] + level * mixRight[k];
    }
}

void Recast::prepare (double sampleRate)
{
    lines.line (0).prepare (sampleRate);
    lines.prepare (sampleRate);
}

void Recast::advance (const FxValues::Recast& v)
{
    lines.advance (v.on ? 0 : Lines::through, [&v] (RecastLine& line) { line.set (v); });
}

void Recast::report (FxNow& now) const
{
    if (lines.latency() > 0)
        lines.line (0).report (now);
}

} // namespace nebula::fx
