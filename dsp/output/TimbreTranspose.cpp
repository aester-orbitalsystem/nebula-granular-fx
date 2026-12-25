#include "TimbreTranspose.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <numbers>
#include <utility>

namespace nebula
{

namespace
{
constexpr double twoPi = 2.0 * std::numbers::pi;
// The windows, and where one gives way to the next.
constexpr std::array<double, 4> windowSeconds { 0.170, 0.100, 0.060, 0.025 };
constexpr std::array<double, 3> crossoverHz { 250.0, 700.0, 2000.0 };
// The low bands work on every fourth or second sample only: they have nothing above, and their windows are long.
constexpr std::array<int, 4> samplesApart { 4, 4, 2, 1 };
constexpr double crossoverWidth = std::numbers::sqrt2;   // to each side
constexpr int overlapping = 4;                           // of the shortest window
constexpr float quiet = 1.0e-10f;                        // of the loudest power: such bins do not lead the others
constexpr float silence = 1.0e-22f;

// The timbre is the power around a frequency, over this share of it to each side and never less than this many hertz,
// which is wider than the space between the notes of a chord.
constexpr double timbreShare = 0.3, timbreHz = 200.0;
constexpr double timbreFloor = 1.0e-6;                   // of the mean power, so that nothing is made out of noise
constexpr double leastGain = 0.03, mostGain = 8.0;
// Beside its loudest places the timbre falls by no more than this, in dB per octave. A sound of a few pure notes has
// nothing between and above them, and they must be able to move there.
constexpr double steepest = 24.0;
// Keeping the timbre changes how loud the sound is. This makes up for it, slowly, as the ear weighs lows and highs.
constexpr double loudnessHz = 50.0, makeUpSeconds = 0.15;
constexpr double leastMakeUp = 0.25, mostMakeUp = 8.0;

constexpr int filterReach = 3;                          // in samples of the lower rate
constexpr int readerHalf = 24, readerSteps = 512;
constexpr double readerCutoff = 0.93;

std::size_t at (int i) { return static_cast<std::size_t> (i); }
int lengthOf (double seconds, double rate) { return 8 * std::max (4, static_cast<int> (std::lround (seconds * rate / 8.0))); }
std::size_t ringSize (double atLeast) { return std::bit_ceil (static_cast<std::size_t> (std::ceil (atLeast))); }
float wrapped (float phase) { return phase - static_cast<float> (twoPi) * std::nearbyint (phase * static_cast<float> (1.0 / twoPi)); }
// Empties a part of a ring. The size of a ring is a power of two.
void clear (std::vector<float>& ring, std::int64_t from, int count)
{
    const auto first = static_cast<std::size_t> (from) & (ring.size() - 1);
    const auto now = std::min (at (count), ring.size() - first);
    std::fill_n (ring.begin() + static_cast<std::ptrdiff_t> (first), now, 0.0f);
    std::fill_n (ring.begin(), at (count) - now, 0.0f);
}

void addScaled (float* __restrict sum, const float* __restrict sound, float level, int count)
{
    for (int i = 0; i < count; ++i)
        sum[i] += level * sound[i];
}
// How far a bin turns in so many samples, without the whole turns.
float turned (int bin, int samples, int size) { return static_cast<float> (twoPi / size * static_cast<double> ((static_cast<std::int64_t> (bin) * samples) % size)); }
}

void TimbreTranspose::prepare (double sampleRate)
{
    rate = sampleRate;
    nodes.clear();
    int previousTop = 0;
    for (std::size_t b = 0; b < numBands; ++b)
    {
        auto& band = bands[b];
        band.length = lengthOf (windowSeconds[b], rate);
        band.span = static_cast<int> (std::bit_ceil (static_cast<unsigned> (band.length)));
        band.apart = samplesApart[b];
        band.size = band.span / band.apart;
        band.hzPerBin = rate / band.span;
        band.fourier.prepare (band.size);
        band.window.resize (at (band.length));
        for (int i = 0; i < band.length; ++i)
            band.window[at (i)] = static_cast<float> (0.5 - 0.5 * std::cos (twoPi * (i + 0.5) / band.length));

        band.finer = b == 0 ? 1 : bands[b - 1].span / band.span;
        band.first = b == 0 ? 0 : previousTop / band.finer + 1;
        const int nyquist = band.size / 2;
        if (b + 1 < numBands)
        {
            // The top of a band is a bin of the next one too.
            const int step = band.span / static_cast<int> (std::bit_ceil (static_cast<unsigned> (lengthOf (windowSeconds[b + 1], rate))));
            band.last = step * static_cast<int> (std::floor (crossoverHz[b] * crossoverWidth / (step * band.hzPerBin)));
        }
        else
        {
            band.last = nyquist;
        }
        previousTop = band.last;

        band.halfFilter = band.apart == 1 ? 0 : filterReach * band.apart;
        band.filter.assign (at (2 * band.halfFilter + 1), 1.0f);
        if (band.apart > 1)
        {
            // Cuts at half of the lower rate, softly: what it lets through falls on bins that nobody uses.
            double sum = 0.0;
            for (int i = -band.halfFilter; i <= band.halfFilter; ++i)
            {
                const double x = std::numbers::pi * i / band.apart, u = std::numbers::pi * i / (band.halfFilter + 1);
                const double level = (i == 0 ? 1.0 : std::sin (x) / x) * (0.42 + 0.5 * std::cos (u) + 0.08 * std::cos (2.0 * u));
                band.filter[at (i + band.halfFilter)] = static_cast<float> (level);
                sum += level;
            }
            for (auto& level : band.filter)
                level = static_cast<float> (level / sum);
        }

        const auto bins = at (nyquist + 1);
        for (std::size_t c = 0; c < 2; ++c)
        {
            band.now[c].assign (bins, {});
            band.before[c].assign (bins, {});
        }
        // Between two bands both windows play, and their shares add up to one.
        const auto risen = [] (double hz, double crossover, double top)
        {
            const double bottom = crossover / crossoverWidth;
            const double x = std::clamp (std::log (std::max (hz, 1.0e-3) / bottom) / std::log (top / bottom), 0.0, 1.0);
            return 0.5 - 0.5 * std::cos (std::numbers::pi * x);
        };
        band.share.assign (bins, 0.0f);
        band.lowest = band.first;
        for (int k = 0; k <= band.last; ++k)
        {
            const double hz = k * band.hzPerBin;
            double share = 1.0;
            if (b > 0)
                share *= risen (hz, crossoverHz[b - 1], bands[b - 1].last * bands[b - 1].hzPerBin);
            if (b + 1 < numBands)
                share *= 1.0 - risen (hz, crossoverHz[b], band.last * band.hzPerBin);
            band.share[at (k)] = static_cast<float> (share);
            if (share > 0.0)
                band.lowest = std::min (band.lowest, k);
        }
        band.firstNode = static_cast<int> (nodes.size());
        for (int k = band.first; k <= band.last; ++k)
            nodes.push_back ({ static_cast<int> (b), k, k * band.hzPerBin });
    }

    // The filter of the low bands reads a little past the window: that sound must have come in too.
    half = bands[0].length / 2;
    for (const auto& band : bands)
        half = std::max (half, band.length / 2 + band.halfFilter);
    longestHop = bands.back().length / overlapping;
    // Going down an octave needs the most: every stretched sample then lasts two.
    delay = half + 2 * longestHop + 2 * (half + readerHalf + 4);
    inputMask = ringSize (2 * half + 4 * longestHop) - 1;
    stretchedMask = ringSize (2.0 * (delay + longestHop) + 2 * half + 2 * readerHalf) - 1;
    summingMask = ringSize (2 * half + 4 * longestHop) - 1;
    for (auto* ring : { &input[0], &input[1] })
        ring->assign (inputMask + 1, 0.0f);
    for (auto* ring : { &ready[0], &ready[1] })
        ring->assign (stretchedMask + 1, 0.0f);
    for (auto& band : bands)
        for (auto* ring : { &band.sum[0], &band.sum[1], &band.windows })
            ring->assign (summingMask + 1, 0.0f);
    stretches.resize (ringSize (4.0 * delay / longestHop + 8));

    for (auto* values : { &power, &powerBefore, &phase, &phaseBefore })
        values->assign (nodes.size(), 0.0f);
    gain.assign (nodes.size(), 1.0f);
    energy.assign (nodes.size(), 0.0);
    timbre.assign (nodes.size(), 0.0);
    fall.assign (nodes.size(), 1.0);
    for (std::size_t i = 2; i < nodes.size(); ++i)
        fall[i] = std::pow (nodes[i - 1].hz / nodes[i].hz, steepest / (10.0 * std::log10 (2.0)));
    isDone.assign (nodes.size(), 0);
    rotation.assign (nodes.size(), {});
    steps.reserve (3 * nodes.size());
    for (auto& row : scratch)
        row.assign (at (bands[0].length), 0.0f);

    constexpr int taps = 2 * readerHalf;
    reader.resize (at ((readerSteps + 1) * taps));
    for (int s = 0; s <= readerSteps; ++s)
        for (int i = 0; i < taps; ++i)
        {
            const double x = static_cast<double> (s) / readerSteps + readerHalf - 1 - i, u = std::numbers::pi * x / readerHalf;
            const double sinc = std::abs (x) < 1.0e-9 ? readerCutoff : std::sin (std::numbers::pi * readerCutoff * x) / (std::numbers::pi * x);
            reader[at (s * taps + i)] = std::abs (x) >= readerHalf ? 0.0f : static_cast<float> (sinc * (0.42 + 0.5 * std::cos (u) + 0.08 * std::cos (2.0 * u)));
        }

    const int numNodes = static_cast<int> (nodes.size());
    work.clear();
    for (int b = 0; b < static_cast<int> (numBands); ++b)
    {
        auto& band = bands[at (b)];
        work.add (&TimbreTranspose::takeFrame, b, band.length / band.apart, band.apart == 1 ? 2.0 : 8.0);
        for (int pass = 0; pass < band.fourier.numPasses(); ++pass)
            work.add (&TimbreTranspose::transform, 100 * b + pass, band.size / 2, SplitFourier::costOf (pass));
        work.add (&TimbreTranspose::separate, b, band.last + 2, 4.0);
    }
    work.add (&TimbreTranspose::measure, 0, numNodes, 8.0);
    work.add (&TimbreTranspose::findTimbre, 0, numNodes, 30.0);
    work.add (&TimbreTranspose::keepTimbre, 0, numNodes, 25.0);
    work.add (&TimbreTranspose::startPhases, 0, numNodes, 6.0);
    work.add (&TimbreTranspose::spreadPhases, 0, 2 * numNodes, 45.0);
    work.add (&TimbreTranspose::turn, 0, numNodes, 30.0);
    for (int b = 0; b < static_cast<int> (numBands); ++b)
    {
        auto& band = bands[at (b)];
        const int passes = band.fourier.numPasses();
        work.add (&TimbreTranspose::join, b, band.size / 2 + 1, 4.0);
        for (int pass = passes; pass < 2 * passes; ++pass)
            work.add (&TimbreTranspose::transform, 100 * b + pass, band.size / 2, SplitFourier::costOf (pass - passes));
        work.add (&TimbreTranspose::addFrame, b, band.length / band.apart, band.apart == 1 ? 3.0 : 14.0);
    }
    work.add (&TimbreTranspose::finish, 0, 2 * longestHop + 4, 10.0);
    placed = finished = 0;
    reset();
}

void TimbreTranspose::reset()
{
    // Only what can still be read: this happens within one buffer, each time a sound starts after a silence.
    for (std::size_t c = 0; c < 2; ++c)
    {
        clear (input[c], -2 * half, 2 * half);
        clear (ready[c], -half - 2 * readerHalf, 2 * readerHalf);
    }
    for (auto* values : { &power, &powerBefore, &phase, &phaseBefore })
        std::fill (values->begin(), values->end(), 0.0f);
    for (auto& band : bands)
    {
        for (auto* ring : { &band.sum[0], &band.sum[1], &band.windows })
            clear (*ring, finished, static_cast<int> (placed - finished) + half);
        for (auto& spectrum : band.before)
            std::fill (spectrum.begin(), spectrum.end(), Complex {});
    }
    time = 0;
    isFirst = true;
    speed = wantedSpeed;
    place = 0.0;
    placed = frameAt = 0;
    finished = -half;
    hop = stretchedHop = 0;
    sinceFrame = nextHop = 0;
    newest = reading = 0;
    makeUp = 1.0f;
    steps.clear();
    std::fill (stretches.begin(), stretches.end(), Stretch {});
}

void TimbreTranspose::setSemitones (float semitones)
{
    wantedSpeed = std::exp2 (std::clamp (semitones, -mostSemitones, mostSemitones) / 12.0);
}

// Takes the frame whose last sample has just come in.
void TimbreTranspose::beginFrame()
{
    const auto middle = time - half;
    const double before = std::exchange (speed, wantedSpeed);
    if (isFirst)
    {
        hop = stretchedHop = 0;
        stretches[newest] = { middle, 0.0, speed, 0.0, 0 };
        speed = wantedSpeed;
    }
    else
    {
        hop = static_cast<int> (middle - frameAt);
        // The last stretch now gets its end.
        stretches[newest] = { frameAt, place, before, (speed - before) / hop, hop };
        newest = (newest + 1) & (stretches.size() - 1);
        place += 0.5 * (before + speed) * hop;
        stretches[newest] = { middle, place, speed, 0.0, 0 };
        const auto now = std::llround (place);
        stretchedHop = static_cast<int> (now - placed);
        placed = now;
    }
    frameAt = middle;
    nextHop = std::max (1, static_cast<int> (longestHop / std::max (1.0, speed)));
    sinceFrame = 0;
    work.restart();
}

void TimbreTranspose::takeFrame (int b, int from, int to)
{
    auto& band = bands[at (b)];
    auto& samples = band.fourier.samples();
    if (from == 0)
        std::fill (samples.begin(), samples.end(), Complex {});
    // The middle of the window is at 0, so that a phase tells how far a sound is from it.
    const int middle = band.length / 2, count = to - from, apart = band.apart;
    std::array<float*, 2> sums { scratch[0].data(), scratch[1].data() };
    for (auto* sum : sums)
        std::fill (sum, sum + count, 0.0f);
    const auto first = static_cast<std::size_t> (frameAt + from * apart - middle - band.halfFilter);
    const int taps = static_cast<int> (band.filter.size());
    for (std::size_t c = 0; c < 2; ++c)
        for (int fine = 0; fine < std::min (apart, taps); ++fine)
        {
            // Every sample of this offset in a row, so that compilers use vector instructions below.
            const int own = (taps - 1 - fine) / apart + 1;
            float* row = scratch[2].data();
            for (int i = 0; i < count + own - 1; ++i)
                row[i] = input[c][(first + at (i * apart + fine)) & inputMask];
            for (int t = 0; t < own; ++t)
                addScaled (sums[c], row + t, band.filter[at (t * apart + fine)], count);
        }
    for (int i = from; i < to; ++i)
    {
        const float level = band.window[at (i * apart)];
        samples[at ((i - middle / apart) & (band.size - 1))] = { level * sums[0][i - from], level * sums[1][i - from] };
    }
}

void TimbreTranspose::transform (int which, int from, int to) { bands[at (which / 100)].fourier.run (which % 100, from, to); }

void TimbreTranspose::separate (int b, int from, int to)
{
    auto& band = bands[at (b)];
    const auto& spectrum = band.fourier.spectrum();
    const float scale = static_cast<float> (band.apart) / static_cast<float> (band.length);
    for (int k = from; k < std::min (to, band.size / 2 + 1); ++k)
    {
        const auto x = spectrum[at (k)], y = std::conj (spectrum[at ((band.size - k) & (band.size - 1))]);
        const auto difference = scale * (x - y);
        band.now[0][at (k)] = scale * (x + y);
        band.now[1][at (k)] = { difference.imag(), -difference.real() };
    }
}

void TimbreTranspose::measure (int, int from, int to)
{
    if (from == 0)
        loudest = 0.0f;
    for (int i = from; i < to; ++i)
    {
        const auto node = nodes[at (i)];
        const auto& band = bands[at (node.band)];
        power[at (i)] = std::norm (band.now[0][at (node.bin)]) + std::norm (band.now[1][at (node.bin)]);
        loudest = std::max (loudest, power[at (i)]);
        // The power per hertz, which does not depend on the window.
        const double density = [&] (int n) { const auto& own = bands[at (nodes[at (n)].band)]; return static_cast<double> (power[at (n)]) * own.length; } (i);
        const double before = i == 0 ? density : power[at (i - 1)] * static_cast<double> (bands[at (nodes[at (i - 1)].band)].length);
        energy[at (i)] = i == 0 ? 0.0 : energy[at (i - 1)] + 0.5 * (before + density) * (node.hz - nodes[at (i - 1)].hz);
    }
}

// The value of a curve over the nodes at any frequency.
template <typename Value>
double TimbreTranspose::between (const std::vector<Value>& curve, double hz) const
{
    std::size_t b = 0;
    while (b + 1 < numBands && hz >= bands[b].last * bands[b].hzPerBin)
        ++b;
    const auto& band = bands[b];
    const double bin = hz / band.hzPerBin;
    // Below the first bin of its own, a band has the last one of the band before it.
    const int low = std::clamp (static_cast<int> (bin), b == 0 ? 0 : band.first - 1, band.last - 1);
    const auto node = at (band.firstNode + low - band.first);
    const double share = std::clamp (bin - low, 0.0, 1.0);
    return curve[node] + share * (curve[node + 1] - curve[node]);
}

double TimbreTranspose::energyAround (double hz) const
{
    const double reach = std::max (timbreHz, timbreShare * hz);
    const double from = std::max (0.0, hz - reach), to = std::min (0.5 * rate, hz + reach);
    return to > from ? (between (energy, to) - between (energy, from)) / (to - from) : 0.0;
}

void TimbreTranspose::findTimbre (int, int from, int to)
{
    for (int i = from; i < to; ++i)
        timbre[at (i)] = energyAround (nodes[at (i)].hz);
    if (to < static_cast<int> (nodes.size()))
        return;
    for (std::size_t i = 1; i < nodes.size(); ++i)
        timbre[i] = std::max (timbre[i], timbre[i - 1] * fall[i]);
    for (std::size_t i = nodes.size() - 1; i > 0; --i)
        timbre[i - 1] = std::max (timbre[i - 1], timbre[i] * fall[i]);
}

// Gives each frequency the level that the sound had there before it moved.
void TimbreTranspose::keepTimbre (int, int from, int to)
{
    const double least = energy.back() / (0.5 * rate) * timbreFloor + 1.0e-20;
    for (int i = from; i < to; ++i)
    {
        const double moved = nodes[at (i)].hz * speed;
        gain[at (i)] = moved >= 0.5 * rate ? 0.0f
                                           : static_cast<float> (std::clamp (std::sqrt ((between (timbre, moved) + least) / (timbre[at (i)] + least)), leastGain, mostGain));
    }
    if (to < static_cast<int> (nodes.size()))
        return;
    double before = 1.0e-20, after = 1.0e-20;
    for (std::size_t i = 0; i < nodes.size(); ++i)
    {
        const auto& band = bands[at (nodes[i].band)];
        const auto heard = [] (double hz) { return hz * hz / (hz * hz + loudnessHz * loudnessHz); };
        const double here = static_cast<double> (power[i]) * band.length * band.hzPerBin;
        before += here * heard (nodes[i].hz);
        after += here * gain[i] * gain[i] * heard (nodes[i].hz * speed);
    }
    const auto wanted = static_cast<float> (std::clamp (std::sqrt (before / after), leastMakeUp, mostMakeUp));
    if (loudest > silence)
        makeUp = isFirst ? wanted : makeUp + static_cast<float> (1.0 - std::exp (-hop / (makeUpSeconds * rate))) * (wanted - makeUp);
    for (auto& g : gain)
        g *= makeUp;
}

// The rotation is what the stretching adds to the phase of a bin. Both channels get the same, so the stereo image stays.
float TimbreTranspose::fromBefore (int i) const
{
    const auto node = nodes[at (i)];
    const auto& band = bands[at (node.band)];
    const auto k = at (node.bin);
    const std::size_t c = std::norm (band.now[1][k]) > std::norm (band.now[0][k]) ? 1 : 0;
    const float off = wrapped (std::arg (band.now[c][k] * std::conj (band.before[c][k])) - turned (node.bin, hop, band.span));
    const int added = stretchedHop - hop;
    return turned (node.bin, added, band.span) + off * static_cast<float> (added) / static_cast<float> (hop);
}

float TimbreTranspose::toNext (int i) const
{
    const auto next = nodes[at (i + 1)];
    const auto& band = bands[at (next.band)];
    const auto k = at (next.bin);
    const auto a = band.now[0][k] * std::conj (band.now[0][k - 1]), b = band.now[1][k] * std::conj (band.now[1][k - 1]);
    return static_cast<float> (speed - 1.0) * std::arg (std::norm (b) > std::norm (a) ? b : a);
}

void TimbreTranspose::push (Step step)
{
    steps.push_back (step);
    std::push_heap (steps.begin(), steps.end());
}

void TimbreTranspose::startPhases (int, int from, int to)
{
    if (from == 0)
    {
        steps.clear();
        left = 0;
    }
    const float least = loudest * quiet + silence;
    for (int i = from; i < to; ++i)
    {
        isDone[at (i)] = power[at (i)] <= least;
        if (isFirst)
        {
            phase[at (i)] = 0.0f;
        }
        else if (isDone[at (i)])
        {
            phase[at (i)] = phaseBefore[at (i)] + fromBefore (i);
        }
        else
        {
            ++left;
            steps.push_back ({ powerBefore[at (i)], i, false });
        }
    }
    if (to == static_cast<int> (nodes.size()))
        std::make_heap (steps.begin(), steps.end());
}

void TimbreTranspose::spreadPhases (int, int from, int to)
{
    const int last = static_cast<int> (nodes.size()) - 1;
    const auto settle = [this, last] (int node, float value)
    {
        phase[at (node)] = value;
        isDone[at (node)] = 1;
        --left;
        if ((node > 0 && isDone[at (node - 1)] == 0) || (node < last && isDone[at (node + 1)] == 0))
            push ({ power[at (node)], node, true });
    };
    for (int i = from; i < to && left > 0 && ! steps.empty(); ++i)
    {
        std::pop_heap (steps.begin(), steps.end());
        const auto step = steps.back();
        steps.pop_back();
        const int n = step.node;
        if (! step.isNow)
        {
            if (isDone[at (n)] == 0)
                settle (n, phaseBefore[at (n)] + fromBefore (n));
            continue;
        }
        if (n < last && isDone[at (n + 1)] == 0)
            settle (n + 1, phase[at (n)] + toNext (n));
        if (n > 0 && isDone[at (n - 1)] == 0)
            settle (n - 1, phase[at (n)] - toNext (n - 1));
    }
}

void TimbreTranspose::turn (int, int from, int to)
{
    for (int i = from; i < to; ++i)
    {
        phase[at (i)] = wrapped (phase[at (i)]);
        rotation[at (i)] = std::polar (gain[at (i)], phase[at (i)]);
    }
}

void TimbreTranspose::join (int b, int from, int to)
{
    auto& band = bands[at (b)];
    auto& spectrum = band.fourier.spectrum();
    const int nyquist = band.size / 2;
    for (int k = from; k < to; ++k)
    {
        Complex l {}, r {};
        if (k >= band.lowest && k <= band.last && band.share[at (k)] > 0.0f)
        {
            const auto node = k >= band.first ? band.firstNode + k - band.first
                                              : bands[at (b - 1)].firstNode + k * band.finer - bands[at (b - 1)].first;
            const auto change = band.share[at (k)] * rotation[at (node)];
            l = band.now[0][at (k)] * change;
            r = band.now[1][at (k)] * change;
        }
        if (k == 0 || k == nyquist)
        {
            spectrum[at (k)] = { l.real(), r.real() };
            continue;
        }
        spectrum[at (k)] = { l.real() - r.imag(), l.imag() + r.real() };
        spectrum[at (band.size - k)] = { l.real() + r.imag(), r.real() - l.imag() };
    }
}

void TimbreTranspose::addFrame (int b, int from, int to)
{
    auto& band = bands[at (b)];
    const auto& samples = band.fourier.samples();
    const int middle = band.length / 2, apart = band.apart;
    const float scale = 0.5f * static_cast<float> (band.length) / static_cast<float> (band.span);
    const int count = to - from, around = apart == 1 ? 0 : filterReach;
    for (int i = -around; i < count + around; ++i)
    {
        const auto sample = samples[at ((from + i - middle / apart) & (band.size - 1))];
        scratch[0][at (i + around)] = sample.real();
        scratch[1][at (i + around)] = sample.imag();
    }
    for (int fine = 0; fine < apart; ++fine)
    {
        std::array<const float*, 2> sound { scratch[0].data(), scratch[1].data() };
        if (apart > 1)   // the same filter fills in the samples between
            for (std::size_t c = 0; c < 2; ++c)
            {
                float* sum = scratch[2 + c].data();
                std::fill (sum, sum + count, 0.0f);
                for (int t = -around; t <= around; ++t)
                    if (const int reach = fine - t * apart; std::abs (reach) <= band.halfFilter)
                        addScaled (sum, scratch[c].data() + around + t, static_cast<float> (apart) * band.filter[at (reach + band.halfFilter)], count);
                sound[c] = sum;
            }
        for (int i = 0; i < count; ++i)
        {
            const int k = (from + i) * apart + fine;
            const auto target = static_cast<std::size_t> (placed + k - middle) & summingMask;
            const float level = band.window[at (k)];
            band.sum[0][target] += scale * level * sound[0][i];
            band.sum[1][target] += scale * level * sound[1][i];
            band.windows[target] += level * level;
        }
    }
}

// No later frame reaches back before the start of this one.
void TimbreTranspose::finish (int, int from, int to)
{
    const auto end = placed - half;
    if (from == 0)
    {
        std::swap (power, powerBefore);
        std::swap (phase, phaseBefore);
        for (auto& band : bands)
            std::swap (band.now, band.before);
        isFirst = false;
    }
    for (int i = from; i < to && finished < end; ++i, ++finished)
    {
        const auto here = static_cast<std::size_t> (finished) & summingMask, there = static_cast<std::size_t> (finished) & stretchedMask;
        float sums[2] {};
        for (auto& band : bands)
        {
            const float windows = std::exchange (band.windows[here], 0.0f);
            for (std::size_t c = 0; c < 2; ++c)
            {
                const float sum = std::exchange (band.sum[c][here], 0.0f);
                if (windows > 1.0e-3f)
                    sums[c] += sum / windows;
            }
        }
        ready[0][there] = sums[0];
        ready[1][there] = sums[1];
    }
}

void TimbreTranspose::process (const float* inLeft, const float* inRight, float* outLeft, float* outRight, int numSamples)
{
    constexpr int taps = 2 * readerHalf;
    for (int from = 0; from < numSamples;)
    {
        if (sinceFrame == nextHop)
            beginFrame();
        const int to = std::min (numSamples, from + nextHop - sinceFrame);
        for (int i = from; i < to; ++i, ++time)
        {
            const auto in = static_cast<std::size_t> (time) & inputMask;
            input[0][in] = inLeft[i];
            input[1][in] = inRight[i];

            outLeft[i] = outRight[i] = 0.0f;
            const auto heard = time - delay;
            while (reading != newest && stretches[reading].length > 0 && heard >= stretches[reading].from + stretches[reading].length)
                reading = (reading + 1) & (stretches.size() - 1);
            const auto& stretch = stretches[reading];
            const auto x = static_cast<double> (heard - stretch.from);
            if (x < 0.0)
                continue;
            const double exact = stretch.at + x * (stretch.speed + 0.5 * stretch.change * x);
            const double whole = std::floor (exact);
            const double fine = (exact - whole) * readerSteps;
            const int step = static_cast<int> (fine);
            const auto share = static_cast<float> (fine - step);
            const float* a = &reader[at (step * taps)];
            const float* b = a + taps;
            const auto first = static_cast<std::size_t> (static_cast<std::int64_t> (whole) - readerHalf + 1) & stretchedMask;
            // Where the ring ends, the few samples are put in a row first.
            float rows[2][taps];
            const float* sound[2] { &ready[0][first], &ready[1][first] };
            if (first + taps > stretchedMask + 1)
                for (std::size_t c = 0; c < 2; ++c)
                {
                    for (std::size_t t = 0; t < taps; ++t)
                        rows[c][t] = ready[c][(first + t) & stretchedMask];
                    sound[c] = rows[c];
                }
            float sums[2] {};
            for (int t = 0; t < taps; ++t)
            {
                const float level = a[t] + share * (b[t] - a[t]);
                sums[0] += level * sound[0][t];
                sums[1] += level * sound[1][t];
            }
            outLeft[i] = sums[0];
            outRight[i] = sums[1];
        }
        sinceFrame += to - from;
        work.run (*this, static_cast<double> (sinceFrame) / nextHop + 1.0e-9);
        from = to;
    }
}

} // namespace nebula
