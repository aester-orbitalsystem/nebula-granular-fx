#include "Interlude.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <cmath>
#include <limits>
#include <map>

namespace nebula
{

namespace
{
constexpr double firstSample = -1.5;                    // the stems' files begin here
constexpr double barSeconds = 12.0 / 7.0;               // 140 BPM
constexpr double bar (int n) { return (n - 17) * barSeconds; }   // the song's own numbers: the drop is bar 17
constexpr double tail = 5.0, tailFade = 2.6;            // after the last impact
constexpr float loudness = 0.56f;
constexpr float rageLoudness = 0.24f;                   // its level, as a mean, which the outburst never goes over

using Values = std::map<juce::String, juce::String>;
struct Moment
{
    double at;
    Values values;
    double glide = 0.0;
};

Values with (Values v, const Values& more)
{
    for (const auto& [name, value] : more)
        v[name] = value;
    return v;
}

const std::vector<Moment>& moments()
{
    static const Values cloud { { "size", "900" }, { "density", "18" }, { "position", "140" }, { "texture", "30" }, { "spread", "70" }, { "width", "130" }, { "mix", "100" } };
    static const Values grains { { "size", "320" }, { "density", "18" }, { "position", "120" }, { "texture", "20" }, { "spread", "40" }, { "width", "120" }, { "mix", "100" } };
    static const Values bare { { "size", "500" }, { "density", "12" }, { "position", "130" }, { "texture", "8" }, { "spread", "40" }, { "width", "110" }, { "mix", "100" } };
    static const Values drift { { "algorithm", "Drift" }, { "size", "300" }, { "density", "18" }, { "position", "120" }, { "texture", "15" }, { "spread", "40" }, { "mix", "85" },
                                { "driftReach", "900" }, { "driftRate", "0.3" }, { "driftWander", "50" } };
    static const Values orbit { { "algorithm", "Orbit" }, { "sync", "On" }, { "sizeNote", "1/8" }, { "densityNote", "1/16" }, { "positionNote", "1/16" }, { "texture", "0" }, { "mix", "90" },
                                { "orbitRadius", "45" }, { "orbitRateNote", "1 BAR" }, { "orbitGapNote", "1/8" } };
    static const Values after { { "algorithm", "Afterimage" }, { "size", "200" }, { "density", "14" }, { "position", "100" }, { "texture", "30" }, { "mix", "85" }, { "width", "130" },
                                { "afterExpose", "70" }, { "afterRate", "2.2" }, { "afterLinger", "8000" }, { "afterBlur", "15" } };
    static const Values recast { { "recastOn", "On" }, { "recastMatter", "SAW" }, { "recastAmount", "100" }, { "recastNotes", "5" }, { "recastBright", "20" } };
    static const std::vector<Moment> all {
        { -10.0, with (cloud, { { "size", "1300" }, { "density", "34" }, { "texture", "45" } }) },
        // MAIN: one knob after the other
        { bar (17) - 0.05, bare },
        { bar (17) + 0.5, with (bare, { { "size", "1500" } }), 0.8 },
        { bar (18) - 0.35, with (bare, { { "size", "1500" }, { "density", "40" } }), 0.8 },
        { bar (18) + 0.55, with (bare, { { "size", "1500" }, { "density", "40" }, { "texture", "64" } }), 0.8 },
        // ADV
        { bar (19) - 0.05, drift },
        { bar (20) - 0.4, with (drift, { { "driftReach", "2200" }, { "driftRate", "0.55" }, { "driftWander", "90" } }), 1.4 },
        { bar (21) - 0.05, orbit },
        { bar (22) - 0.4, with (orbit, { { "orbitRadius", "98" } }), 1.4 },
        { bar (23) - 0.05, after },
        { bar (24) - 0.4, with (after, { { "afterExpose", "98" }, { "afterLinger", "14000" }, { "afterBlur", "70" } }), 1.4 },
        // FX
        { bar (25) - 0.05, with (grains, recast) },
        { bar (26) - 0.6, with (grains, with (recast, { { "recastBright", "75" } })), 1.5 },
        { bar (27) - 0.05, with (grains, { { "smearOn", "On" }, { "smearAmount", "45" }, { "smearLength", "600" } }) },
        { bar (28) - 0.9, with (grains, { { "smearOn", "On" }, { "smearAmount", "92" }, { "smearLength", "2600" } }), 1.6 },
        // The LFOs, which the window drags onto their knobs
        { bar (29) - 0.05, with (cloud, { { "size", "300" }, { "density", "20" }, { "texture", "35" }, { "lfo1Rate", "0.6" }, { "lfo2Rate", "0.3" }, { "lfo1Depth", "100" }, { "lfo2Depth", "100" } }) },
        { bar (31) - 0.05, with (grains, { { "sinkOn", "On" }, { "sinkCycle", "1 BAR" }, { "sinkDepth", "1.5" }, { "sinkTail", "2500" } }) },
        { bar (32) - 0.9, with (grains, { { "sinkOn", "On" }, { "sinkCycle", "1 BAR" }, { "sinkDepth", "4" }, { "sinkTail", "6000" } }), 1.6 },
        { bar (33) - 0.05, with (cloud, { { "size", "1100" }, { "density", "26" } }) },
    };
    return all;
}

// For each pair of bars: what brings the second Nebula to the level of its melody, and how late its effects answer, in
// samples at 48 kHz.
struct Section { double at; float gain; double late; };
constexpr std::array sections { Section { -10.0, 8.0f, 0.0 },           Section { bar (17) - 0.05, 2.0f, 0.0 }, Section { bar (19) - 0.05, 3.1f, 0.0 },
                                Section { bar (21) - 0.05, 9.0f, 0.0 }, Section { bar (23) - 0.05, 5.9f, 0.0 }, Section { bar (25) - 0.05, -1.2f, 1536.0 },
                                Section { bar (27) - 0.05, 3.2f, 4608.0 }, Section { bar (29) - 0.05, 6.0f, 0.0 }, Section { bar (31) - 0.05, 8.0f, 0.0 },
                                Section { bar (33) - 0.05, 4.0f, 0.0 } };

const Section& sectionAt (double time)
{
    std::size_t i = 0;
    while (i + 1 < sections.size() && sections[i + 1].at <= time)
        ++i;
    return sections[i];
}

double smoothly (double x)
{
    x = juce::jlimit (0.0, 1.0, x);
    return x * x * (3.0 - 2.0 * x);
}

// To another sample rate: a sinc of 32 samples, read from a table. JUCE's own takes seven seconds for the stems.
void resample (const float* in, int length, double step, float* out, int count)
{
    constexpr int half = 16, phases = 512;
    const double pass = 0.96 * juce::jmin (1.0, 1.0 / step);
    std::vector<float> table (static_cast<std::size_t> ((phases + 1) * 2 * half));
    for (int phase = 0; phase <= phases; ++phase)
        for (int tap = 0; tap < 2 * half; ++tap)
        {
            const double x = tap - half + 1 - static_cast<double> (phase) / phases, turn = juce::MathConstants<double>::pi * x;
            const double window = 0.42 + 0.5 * std::cos (turn / half) + 0.08 * std::cos (2.0 * turn / half);
            table[static_cast<std::size_t> (phase * 2 * half + tap)] = static_cast<float> (window * (std::abs (x) < 1.0e-9 ? pass : std::sin (turn * pass) / turn));
        }
    for (int i = 0; i < count; ++i)
    {
        const double place = i * step;
        const int whole = static_cast<int> (place), first = whole - half + 1;
        const auto* taps = &table[static_cast<std::size_t> (juce::roundToInt ((place - whole) * phases) * 2 * half)];
        float sum = 0.0f;
        if (first >= 0 && first + 2 * half <= length)
            for (int tap = 0; tap < 2 * half; ++tap)
                sum += taps[tap] * in[first + tap];
        out[i] = sum;
    }
}

// Leaves everything below 0.8 as it is and never reaches 1.
float rounded (float x)
{
    const float size = std::abs (x);
    return size <= 0.8f ? x : std::copysign (0.8f + 0.2f * std::tanh ((size - 0.8f) / 0.2f), x);
}

// They are scrambled, so that nobody finds music by looking through the files. Empty when the file is missing or damaged.
juce::MemoryBlock unscrambled (const juce::File& file)
{
    juce::MemoryBlock all;
    if (file.getSize() < 8 || file.getSize() > 64'000'000 || ! file.loadFileAsData (all) || all.getSize() < 8)
        return {};
    juce::uint32 s = 0x4e42554c;
    for (char& byte : all)
    {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        byte = static_cast<char> (static_cast<juce::uint8> (byte) ^ (s & 255u));
    }
    juce::uint64 sum = 0xcbf29ce484222325;   // FNV-1a of what follows it
    for (std::size_t i = 8; i < all.getSize(); ++i)
        sum = (sum ^ static_cast<juce::uint8> (all[i])) * 0x100000001b3;
    if (sum != juce::ByteOrder::littleEndianInt64 (all.getData()))
        return {};
    all.removeSection (0, 8);
    return all;
}
}

juce::File& Interlude::recordings()
{
    // The plugin is Nebula.vst3/Contents/<system>/<file>.
    static juce::File file = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getParentDirectory().getSiblingFile ("Resources").getChildFile ("aside.bin");
    return file;
}

bool Interlude::exists() { return recordings().existsAsFile(); }

double Interlude::impact() { return bar (33); }

Interlude::Interlude (double sampleRate)
    : Thread ("Nebula stems"), file (recordings()), rate (sampleRate), second (std::make_unique<NebulaProcessor>())
{
    second->setPlayHead (this);
    second->nebulaOpening.stars = 0;
    second->nebulaOpening.seen = true;
    second->setPlayConfigDetails (2, 2, rate, mostSamples);
    follow (-lead);
    second->prepareToPlay (rate, mostSamples);
    wet.setSize (2, mostSamples);
    lastLate = late = 0.0;
    startThread();
}

Interlude::~Interlude()
{
    stopThread (4000);
    second->setPlayHead (nullptr);
}

void Interlude::run()
{
    const auto all = unscrambled (file);
    juce::MemoryInputStream head { all, false };
    if (head.readInt() != numStems)
        return;
    std::array<int, numStems> sizes {};
    for (int& size : sizes)
        size = head.readInt();
    auto from = static_cast<std::size_t> (head.getPosition());
    juce::OggVorbisAudioFormat format;
    for (std::size_t i = 0; i < stems.size(); ++i)
    {
        const auto size = static_cast<std::size_t> (juce::jmax (0, sizes[i]));
        if (from + size > all.getSize() || threadShouldExit())
            return;
        const std::unique_ptr<juce::AudioFormatReader> reader { format.createReaderFor (new juce::MemoryInputStream { static_cast<const char*> (all.getData()) + from, size, false }, true) };
        from += size;
        if (reader == nullptr)
            return;
        const int length = static_cast<int> (reader->lengthInSamples);
        juce::AudioBuffer<float> read { 2, length + 64 };
        read.clear();
        reader->read (&read, 0, length, 0, true, true);
        const double step = reader->sampleRate / rate;
        if (juce::approximatelyEqual (step, 1.0))
        {
            stems[i] = std::move (read);
            continue;
        }
        stems[i].setSize (2, static_cast<int> (length / step));
        for (int c = 0; c < 2; ++c)
            resample (read.getReadPointer (c), length, step, stems[i].getWritePointer (c), stems[i].getNumSamples());
    }
    at = static_cast<juce::int64> ((-lead - firstSample) * rate);
    ready = true;
}

juce::Optional<juce::AudioPlayHead::PositionInfo> Interlude::getPosition() const
{
    // The grid of the song's project, at half the tempo.
    PositionInfo i;
    const double quarters = (heardTime + 16.0 * barSeconds) * 70.0 / 60.0;
    i.setBpm (70.0);
    i.setPpqPosition (quarters);
    i.setIsPlaying (true);
    i.setTimeSignature (TimeSignature { 4, 4 });
    i.setPpqPositionOfLastBarStart (4.0 * std::floor (quarters / 4.0));
    return i;
}

void Interlude::letGo (float seconds) { fadeSeconds = juce::jmax (0.005f, seconds); }

void Interlude::follow (double time, const juce::RangedAudioParameter* held, float pull)
{
    if (anger() >= 0.0)
        return rave (anger());
    const auto& all = moments();
    std::size_t k = 0;
    while (k + 1 < all.size() && all[k + 1].at <= time)
        ++k;
    const auto place = [] (juce::RangedAudioParameter& p, const Values& values)
    {
        const auto found = values.find (p.getParameterID());
        if (found == values.end())
            return p.getDefaultValue();
        return dynamic_cast<juce::AudioParameterFloat*> (&p) != nullptr ? p.convertTo0to1 (found->second.getFloatValue()) : p.getValueForText (found->second);
    };
    for (auto* any : second->getParameters())
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (any))
        {
            float value = place (*p, all[k].values);
            if (dynamic_cast<juce::AudioParameterFloat*> (p) != nullptr && k > 0 && all[k].glide > 0.0)
            {
                const float before = place (*p, all[k - 1].values);
                value = before + (value - before) * static_cast<float> (smoothly ((time - all[k].at) / all[k].glide));
            }
            if (p == held)
                value = juce::jlimit (0.0f, 1.0f, value + pull);
            if (std::abs (p->getValue() - value) > 1.0e-6f)
                p->setValueNotifyingHost (value);
        }
}

// Every control at once.
void Interlude::rave (double time)
{
    if (time < outburst - 0.1)
        return;
    const bool isOver = time >= exhaustion;
    const int beats = static_cast<int> ((time - outburst) / beat);
    const auto wild = [time] (int i, double speed)   // from 0 to 1, each its own way
    {
        const double turn = time * speed * (3.0 + (i * 7 % 5)) + i * 2.4;
        return static_cast<float> (0.5 + 0.32 * std::sin (turn) + 0.18 * std::sin (2.7 * turn + i));
    };
    static const std::map<juce::String, float> fixed { { "mix", 1.0f }, { "recastOn", 1.0f }, { "smearOn", 1.0f }, { "siftOn", 1.0f }, { "auroraOn", 1.0f }, { "combOn", 1.0f }, { "sinkOn", 1.0f }, { "width", 0.75f } };
    // How far the others may go, from and to.
    static const std::map<juce::String, std::pair<float, float>> limits { { "density", { 0.55f, 1.0f } }, { "size", { 0.15f, 0.75f } }, { "position", { 0.0f, 0.4f } }, { "combAmount", { 0.1f, 0.7f } }, { "combFreq", { 0.1f, 0.6f } },
                                                                       { "recastBright", { 0.0f, 0.5f } }, { "recastAmount", { 0.2f, 0.8f } }, { "smearAmount", { 0.1f, 0.6f } }, { "inLevel", { 0.62f, 0.76f } }, { "outLevel", { 0.6f, 0.7f } } };
    int i = 0;
    for (auto* any : second->getParameters())
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (any))
        {
            ++i;
            const auto name = p->getParameterID();
            float value = p->getValue();
            if (isOver)
            {
                if (name.endsWith ("On") || name == "freeze")
                    value = 0.0f;
            }
            else if (const auto found = fixed.find (name); found != fixed.end())
                value = found->second;
            else if (name == "algorithm")
                value = p->convertTo0to1 (static_cast<float> (1 + beats % 5));
            else if (name == "freeze")
                value = beats >= 8 && beats % 4 == 3 ? 1.0f : 0.0f;
            else if (name == "pitch")
                value = wild (i, 1.6);
            else if (name.endsWith ("Rate") || dynamic_cast<juce::AudioParameterFloat*> (p) != nullptr)
            {
                if (name.startsWith ("cleanLow") || name == "monoLow" || p->getNumSteps() == 2)
                    continue;
                value = wild (i, 1.0);
                if (const auto limit = limits.find (name); limit != limits.end())
                    value = limit->second.first + (limit->second.second - limit->second.first) * value;
            }
            if (std::abs (p->getValue() - value) > 1.0e-6f)
                p->setValueNotifyingHost (value);
        }
}

// Audio thread. What the stems do next, in sixteenths of the bar.
void Interlude::nextPiece (double time)
{
    const double sixteenth = barSeconds / 16.0;
    const auto place = [this] (double seconds) { return (seconds - firstSample) * rate; };
    pieceBefore = piece;
    pieceAge = 0;
    if (time < 0.01)   // the plug is pulled
    {
        piece = { static_cast<double> (at), 1.0, 1.0 / (0.32 * rate) };
        pieceLength = juce::roundToInt (outburst * rate);
        return;
    }
    if (time > exhaustion - 2.0 * beat - 0.01)   // and it runs down
    {
        piece = { place (bar (31)), 1.25, 1.25 / (2.0 * beat * rate) };
        pieceLength = std::numeric_limits<int>::max();
        return;
    }
    if (repeats > 0)
    {
        --repeats;
        repeatStep *= 1.09;
        piece = { repeatFrom, repeatStep, 0.0 };
        return;   // as long as the one before
    }
    const int step = juce::roundToInt ((time - outburst) / sixteenth), inBar = step % 16;
    const double wildness = (time - outburst) / (exhaustion - outburst);
    static constexpr std::array sources { 17, 23, 19, 27, 31 };
    const double from = place (bar (sources[static_cast<std::size_t> (juce::jmin (4, step / 16))]) + inBar * sixteenth);
    const float chance = dice.nextFloat();
    int length = 1;
    piece = { from, 1.0, 0.0 };
    if (inBar == 0)   // each bar begins with its own weight
        length = 2;
    else if (inBar % 2 == 0 && chance < 0.30 + 0.35 * wildness)
    {
        // The same instant again and again, higher each time
        length = 2;
        const int times = wildness > 0.5 ? 4 + 2 * dice.nextInt (3) : 3 + dice.nextInt (2);
        repeats = times - 1;
        repeatFrom = from;
        repeatStep = wildness > 0.3 && dice.nextBool() ? 0.6 : 1.0;
        piece.step = repeatStep;
        pieceLength = juce::roundToInt (length * sixteenth * rate / times);
        return;
    }
    else if (chance < 0.50f)
        piece = { from + sixteenth * rate, -1.0, 0.0 };
    else if (chance < 0.62f)
        piece.step = 0.5;
    else if (chance < 0.74f)
        piece.step = 1.5;
    pieceLength = juce::roundToInt (length * sixteenth * rate);
}

float Interlude::rageSample (int stem, int c, int i) const
{
    const auto& s = stems[static_cast<std::size_t> (stem)];
    const auto* samples = s.getReadPointer (c);
    const auto value = [&] (double place)
    {
        const int whole = static_cast<int> (std::floor (place));
        if (whole < 0 || whole + 1 >= s.getNumSamples())
            return 0.0f;
        const auto part = static_cast<float> (place - whole);
        return samples[whole] * (1.0f - part) + samples[whole + 1] * part;
    };
    const auto& spot = spots[static_cast<std::size_t> (i)];
    const float now = value (spot.now);
    return spot.level * (spot.share >= 1.0f ? now : spot.share * now + (1.0f - spot.share) * value (spot.before));
}

void Interlude::add (juce::AudioBuffer<float>& audio, int channels, double sampleRate)
{
    if (! running || ! ready || ended)
        return;
    if (! juce::approximatelyEqual (sampleRate, rate))
    {
        ended = true;
        return;
    }
    const auto length = static_cast<juce::int64> (stems[0].getNumSamples());
    const int lateFade = juce::jmax (1, juce::roundToInt (0.02 * rate));
    const auto read = [&] (int stem, int c, juce::int64 i)
    {
        const auto& s = stems[static_cast<std::size_t> (stem)];
        return i >= 0 && i < s.getNumSamples() ? s.getSample (c, static_cast<int> (i)) : 0.0f;
    };
    for (int from = 0; from < audio.getNumSamples();)
    {
        const int n = juce::jmin (mostSamples, audio.getNumSamples() - from);
        heardTime = firstSample + static_cast<double> (at) / rate;
        if (enraged && rageAt < 0 && heardTime < impact() - 1.0)
            rageAt = 0;
        const bool rages = rageAt >= 0;
        const double anger = rages ? static_cast<double> (rageAt) / rate : -1.0;
        if (rages)
            for (int i = 0; i < n; ++i)
            {
                if (pieceLeft <= 0)
                {
                    nextPiece (static_cast<double> (rageAt + i) / rate);
                    pieceLeft = pieceLength;
                }
                --pieceLeft;
                for (auto* p : { &piece, &pieceBefore })
                {
                    p->at += p->step;
                    if (p->slowing > 0.0)
                        p->step = juce::jmax (0.0, p->step - p->slowing);
                }
                const float share = juce::jmin (1.0f, static_cast<float> (++pieceAge) / static_cast<float> (0.004 * rate));
                spots[static_cast<std::size_t> (i)] = { piece.at, pieceBefore.at, share, piece.slowing > 0.0 ? static_cast<float> (juce::jmin (1.0, 5.0 * piece.step)) : 1.0f };
            }
        const auto& section = sectionAt (heardTime);
        if (const double wanted = (section.late / 48000.0) * rate + second->getLatencySamples(); std::abs (wanted - late) > 0.5 && lateLeft == 0)
        {
            lastLate = late;
            late = wanted;
            lateLeft = lateFade;
        }
        for (int i = 0; i < n; ++i)
        {
            const float old = static_cast<float> (juce::jmax (0, lateLeft - i)) / static_cast<float> (lateFade);
            for (int c = 0; c < 2; ++c)
            {
                if (rages)
                {
                    wet.setSample (c, i, rageSample (melody, c, i));
                    continue;
                }
                float value = (1.0f - old) * read (melody, c, at + i + static_cast<juce::int64> (late));
                if (old > 0.0f)
                    value += old * read (melody, c, at + i + static_cast<juce::int64> (lastLate));
                wet.setSample (c, i, value);
            }
        }
        lateLeft = juce::jmax (0, lateLeft - n);
        juce::AudioBuffer<float> part { wet.getArrayOfWritePointers(), 2, n };
        second->processBlock (part, noMidi);

        const float gainNow = juce::Decibels::decibelsToGain (section.gain), share = 1.0f - std::exp (-1.0f / static_cast<float> (0.012 * rate));
        const float fading = fadeSeconds, step = fading > 0.0f ? 1.0f / (fading * static_cast<float> (rate)) : 0.0f;
        const float soon = 1.0f - std::exp (-1.0f / static_cast<float> (0.02 * rate)), later = 1.0f - std::exp (-1.0f / static_cast<float> (0.2 * rate));
        const float dullness = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * 8500.0f / static_cast<float> (rate));
        for (int i = 0; i < n; ++i)
        {
            const double time = heardTime + i / rate;
            level = juce::jmax (0.0f, level - step);
            std::array<float, 2> out {};
            if (rages)
            {
                // Its sound swings a lot. Both the melody and the whole are held at one level, so it can only get wilder, not louder.
                const double t = anger + i / rate;
                const auto wetShape = static_cast<float> (t < outburst ? 1.0 - smoothly (t / 0.3) : 1.0 - smoothly ((t - exhaustion + 2.0 * beat) / (2.0 * beat)));
                const float square = 0.5f * (juce::square (part.getSample (0, i)) + juce::square (part.getSample (1, i)));
                wetPower += (square - wetPower) * (square > wetPower ? soon : later);
                const float wetNow = wetShape * juce::jmin (6.0f, 0.22f / std::sqrt (wetPower + 1.0e-6f));
                std::array<float, 2> sum {};
                for (int c = 0; c < 2; ++c)
                {
                    const auto channel = static_cast<std::size_t> (c);
                    float value = wetNow * part.getSample (c, i);
                    for (int stem = 0; stem < melody; ++stem)
                        value += rageSample (stem, c, i);
                    for (auto& pole : dull)
                        value = pole[channel] += (value - pole[channel]) * dullness;
                    sum[channel] = loudness * value;
                }
                const float whole = 0.5f * (sum[0] * sum[0] + sum[1] * sum[1]);
                power += (whole - power) * (whole > power ? soon : later);
                const float held = juce::jmin (1.0f, rageLoudness / std::sqrt (power + 1.0e-9f));
                for (std::size_t c = 0; c < 2; ++c)
                    out[c] = rounded (held * sum[c]) * level * level;
            }
            else
            {
                wetGain += (gainNow - wetGain) * share;
                const auto shape = static_cast<float> (smoothly ((time + lead) / 0.35) * (1.0 - smoothly ((time - impact() - tail) / tailFade)));
                for (int c = 0; c < 2; ++c)
                {
                    float others = 0.0f;
                    for (int stem = 0; stem < melody; ++stem)
                        others += read (stem, c, at + i);
                    out[static_cast<std::size_t> (c)] = melodyAlone ? part.getSample (c, i) : rounded (loudness * (others + wetGain * part.getSample (c, i))) * shape * level * level;
                }
            }
            if (channels == 1)
                audio.addSample (0, from + i, 0.5f * (out[0] + out[1]));
            else
                for (int c = 0; c < 2; ++c)
                    audio.addSample (c, from + i, out[static_cast<std::size_t> (c)]);
        }
        from += n;
        if (rages)
        {
            rageAt += n;
            shownAnger = static_cast<double> (rageAt) / rate;
            if (level <= 0.0f || shownAnger > calm)
            {
                ended = true;
                return;
            }
            continue;
        }
        at += n;
        shownTime = firstSample + static_cast<double> (at) / rate;
        if (level <= 0.0f || at >= length || shownTime > impact() + tail + tailFade)
        {
            ended = true;
            return;
        }
    }
}

} // namespace nebula
