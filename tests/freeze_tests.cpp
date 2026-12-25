#include "TestSupport.h"

#include <doctest.h>

using namespace nebula;
using namespace test;

namespace
{
constexpr std::size_t second = 48000;

GrainEngine makeEngine (const EngineParams& p, const EngineConfig& c = {})
{
    GrainEngine e;
    e.setParams (p);
    e.prepare (c);
    return e;
}

struct Range { double from, to; };

// Renders with FREEZE on during the given times, in seconds.
Stereo renderFrozen (EngineParams p, const Mono& in, std::vector<Range> frozen, const EngineConfig& c = {}, int block = 480)
{
    auto e = makeEngine (p, c);
    return render (e, in, in, block, [&] (GrainEngine& g, std::size_t pos)
    {
        p.freeze = std::any_of (frozen.begin(), frozen.end(), [&] (Range r)
        {
            const double t = static_cast<double> (pos) / static_cast<double> (second);
            return t >= r.from - 1.0e-9 && t < r.to - 1.0e-9;
        });
        g.setParams (p);
    });
}

Mono slice (const Mono& x, double from, double to)
{
    return { x.begin() + static_cast<std::ptrdiff_t> (from * second), x.begin() + static_cast<std::ptrdiff_t> (to * second) };
}

// One tone per part, each lasting the given number of seconds.
Mono sequence (std::initializer_list<std::pair<double, double>> parts)
{
    Mono out;
    for (auto [hz, seconds] : parts)
    {
        const auto part = sine (hz, seconds);
        out.insert (out.end(), part.begin(), part.end());
    }
    return out;
}

double share (const Mono& x, double hz)
{
    // Pad so levelAt's skipped first second is silence, then scale back.
    Mono padded (second, 0.0f);
    padded.insert (padded.end(), x.begin(), x.end());
    double power = 0.0;
    const double binHz = 48000.0 / static_cast<double> (x.size());
    for (double f = hz - 40; f <= hz + 40; f += binHz) power += std::pow (levelAt (padded, f), 2) / 2.0;
    return power / std::pow (rms (x), 2);
}
}

TEST_CASE ("FREEZE keeps sounding after the input stops")
{
    Mono in = tone (110, 8);
    std::fill (in.begin() + second, in.end(), 0.0f);
    const double before = rms (slice (in, 0, 1));
    for (float texture : { 0.0f, 0.5f, 1.0f })
    {
        CAPTURE (texture);
        const auto held = renderFrozen ({ .texture = texture }, in, { { 1, 8 } });
        CHECK (rms (slice (held.left, 2, 4)) > 0.4 * before);
        CHECK (rms (slice (held.left, 6, 8)) > 0.4 * before);
        CHECK (rms (slice (held.left, 6, 8)) < 1.6 * before);
    }
    const auto live = renderFrozen ({}, in, {});
    CHECK (rms (slice (live.left, 2, 8)) == 0.0);
}

TEST_CASE ("new input is not granulated while frozen, but stays in the dry signal")
{
    const auto in = sequence ({ { 300, 2 }, { 1000, 3 } });
    const auto wet = renderFrozen ({ .texture = 0.5f }, in, { { 2, 5 } });
    CHECK (share (slice (wet.left, 2.5, 5), 300) > 0.9);
    CHECK (share (slice (wet.left, 2.5, 5), 1000) < 0.001);
    const auto half = renderFrozen ({ .texture = 0.5f, .mix = 0.5f }, in, { { 2, 5 } });
    CHECK (share (slice (half.left, 2.5, 5), 1000) > 0.3);
}

TEST_CASE ("after release the sound is as if it had never been frozen")
{
    // POSITION reaches back past the whole frozen period.
    const float ms = 1000.0f / 48000.0f;
    const auto in = tone (110, 6);
    const auto out = renderFrozen ({ .sizeMs = 4096 * ms, .density = 4, .positionMs = 2000 }, in, { { 3, 3.5 } });
    float worst = 0.0f;
    for (std::size_t i = static_cast<std::size_t> (3.7 * second); i < in.size(); ++i)
        worst = std::max (worst, std::abs (out.left[i] - in[i - 2 * second]));
    CHECK (worst < 0.001f);
}

TEST_CASE ("freezing again soon after a long freeze captures the newest audio")
{
    const auto in = sequence ({ { 300, 1 }, { 1000, 4 }, { 2000, 0.3 }, { 300, 3 } });
    SUBCASE ("near the capture point")
    {
        const auto out = renderFrozen ({ .texture = 0 }, in, { { 1, 5 }, { 5.3, 8.3 } });
        CHECK (share (slice (out.left, 5.6, 8.3), 2000) > 0.9);
    }
    SUBCASE ("further back, in audio that arrived during the first freeze")
    {
        const auto out = renderFrozen ({ .positionMs = 1500 }, in, { { 1, 5 }, { 5.3, 8.3 } });
        CHECK (share (slice (out.left, 5.6, 8.3), 1000) > 0.9);
    }
    SUBCASE ("with almost no time in between")
    {
        const auto out = renderFrozen ({ .positionMs = 1500 }, in, { { 1, 5 }, { 5.02, 8.3 } });
        CHECK (share (slice (out.left, 5.6, 8.3), 1000) > 0.9);
    }
}

TEST_CASE ("frozen grains stop at the capture point")
{
    const EngineParams p { .sizeMs = 400, .density = 3, .positionMs = 0, .freeze = true };
    auto e = makeEngine (p);
    // A 400 ms grain needs 400 ms of recorded audio in front of it.
    CHECK (e.effectivePositionMs() == doctest::Approx (400));
    const auto in = sine (100, 5);
    const auto out = renderFrozen (p, in, { { 2, 5 } });
    CHECK (rms (slice (out.left, 3, 5)) > 0.1);
    CHECK (largestStep (out.left) < 0.03f);
}

TEST_CASE ("PITCH can change while the sound is frozen")
{
    Mono in = sine (300, 8);
    std::fill (in.begin() + 2 * second, in.end(), 0.0f);
    auto e = makeEngine ({});
    const auto out = render (e, in, in, 480, [] (GrainEngine& g, std::size_t pos)
    {
        g.setParams ({ .pitchSemitones = pos >= 4 * second ? 3.0f : 0.0f, .texture = 0.5f, .freeze = pos >= 2 * second });
    });
    CHECK (share (slice (out.left, 2.5, 4), 300) > 0.9);
    CHECK (share (slice (out.left, 5, 8), 356.76) > 0.9);
}

TEST_CASE ("no clicks from FREEZE, however it is switched")
{
    const auto in = sine (100, 14);
    std::vector<Range> rapid;
    for (double t = 1; t < 4; t += 0.05) rapid.push_back ({ t, t + 0.02 });
    // A freeze longer than the short buffer, then released and pressed again at awkward moments.
    const std::vector<Range> longThenShort { { 1, 6 }, { 6.01, 7 }, { 7.3, 7.31 }, { 7.32, 12.5 }, { 12.52, 13 } };
    for (const auto& pattern : { rapid, longThenShort })
        for (double buffer : { 1.0, 32.0 })
            for (float position : { 0.0f, 700.0f, 1300.0f })
                for (float size : { 60.0f, 600.0f })
                {
                    CAPTURE (pattern.size());
                    CAPTURE (buffer);
                    CAPTURE (position);
                    CAPTURE (size);
                    const auto out = renderFrozen ({ .sizeMs = size, .density = 3, .positionMs = position }, in, pattern, { .bufferSeconds = buffer });
                    CHECK (rms (out.left) > 0.1);
                    CHECK (largestStep (out.left) < 0.04f);
                }
}

TEST_CASE ("FREEZE is bit-identical at every buffer size")
{
    const auto in = tone (110, 5);
    const std::vector<Range> pattern { { 1, 2.5 }, { 3.5, 4 } };
    const EngineParams p { .sizeMs = 90, .density = 9, .texture = 0.6f };
    const auto reference = renderFrozen (p, in, pattern, {}, 480);
    for (int block : { 32, 96, 4800 })
        CHECK (renderFrozen (p, in, pattern, {}, block).left == reference.left);
}

TEST_CASE ("FREEZE begins at the same sample for every buffer size, also when it has to wait")
{
    // On from the start it waits for enough sound, and pressed again it waits for the grains of the freeze before.
    const auto in = tone (110, 5);
    const std::vector<Range> pattern { { 0, 2 }, { 2.1, 3 }, { 3.1, 4 } };
    for (bool loops : { false, true })
    {
        const EngineParams p { .sizeMs = 337, .density = 7, .positionMs = 611, .texture = 0.4f, .freezeLoops = loops };
        const auto reference = renderFrozen (p, in, pattern, {}, 480);
        for (int block : { 32, 96, 4800 })
            CHECK (renderFrozen (p, in, pattern, {}, block).left == reference.left);
    }
}

TEST_CASE ("HOLD and LOOP BAR can change at any moment and the buffer size does not matter")
{
    // Soon after another change, the next one waits for a crossfade of 20 ms, which here ends inside every buffer.
    constexpr std::size_t rate = 44100;
    const auto in = tone (110, 5, rate);
    const auto played = [&] (int block)
    {
        EngineParams p { .sizeMs = 90, .density = 9 };
        p.texture = 0.5f;   // without it, grains go on from each other and hide a small difference
        auto e = makeEngine (p, { .sampleRate = rate });
        return render (e, in, in, block, [&] (GrainEngine& g, std::size_t pos)
        {
            p.freeze = pos >= 3 * rate;
            p.freezeLoops = pos < 3 * rate + 490 || (pos >= 4 * rate && pos < 4 * rate + 490);
            g.setParams (p);
        }).left;
    };
    const auto reference = played (490);
    CHECK (played (10) == reference);
    CHECK (played (70) == reference);
}

TEST_CASE ("isFrozen reports the state for the interface")
{
    auto e = makeEngine ({});
    Mono x = tone (110, 1);
    float* io[] { x.data() };
    e.process (io, 1, io, 1, 24000);
    CHECK_FALSE (e.isFrozen());
    e.setParams ({ .freeze = true });
    e.process (io, 1, io, 1, 4800);
    CHECK (e.isFrozen());
    e.setParams ({});
    e.process (io, 1, io, 1, 4800);
    CHECK_FALSE (e.isFrozen());
}

TEST_CASE ("a project that opens with FREEZE on captures sound instead of silence")
{
    const auto in = tone (110, 4);
    const auto out = renderFrozen ({ .positionMs = 500 }, in, { { 0, 4 } });
    CHECK (rms (slice (out.left, 2, 4)) > 0.05);
}

namespace
{
// A held chord with overtones. Its level hardly moves over a grain or more.
Mono chord (double seconds)
{
    Mono out (static_cast<std::size_t> (seconds * 48000));
    for (double hz : { 110.0, 164.8, 220.0, 277.2 })
        for (int h = 1; h <= 5; ++h)
            for (std::size_t i = 0; i < out.size(); ++i)
                out[i] += static_cast<float> (0.08 / h * std::sin (2.0 * std::numbers::pi * hz * h * static_cast<double> (i) / 48000.0 + h));
    return out;
}
}

TEST_CASE ("a frozen chord stays clear, at the level it had")
{
    const auto in = chord (8);
    for (float sizeMs : { 60.0f, 120.0f, 500.0f })
    {
        EngineParams p;
        p.sizeMs = sizeMs;
        GrainEngine e;
        e.prepare ({});
        e.setParams (p);
        const auto out = render (e, in, in, 512, [&] (GrainEngine& g, std::size_t at) {
            p.freeze = at >= 3 * 48000;
            g.setParams (p);
        }).left;
        const Mono before (out.begin() + 48000, out.begin() + 3 * 48000), after (out.begin() + 4 * 48000, out.end());
        CAPTURE (sizeMs);
        CHECK (std::abs (20.0 * std::log10 (rms (after) / rms (before))) < 1.0);

        // Grains that cancel each other show as fast changes of level.
        double low = 1.0e9, high = 0.0;
        for (std::size_t i = 0; i + 1920 <= after.size(); i += 1920)
        {
            const double level = rms (Mono (after.begin() + static_cast<std::ptrdiff_t> (i), after.begin() + static_cast<std::ptrdiff_t> (i + 1920)));
            low = std::min (low, level);
            high = std::max (high, level);
        }
        CHECK (20.0 * std::log10 (high / low) < 4.0);
    }
}

TEST_CASE ("in SYNC, slow frozen grains that overlap do not cancel a held chord")
{
    const auto in = chord (10);
    for (double density : { 0.125, 0.25 })
    {
        CAPTURE (density);
        EngineParams p { .sync = true, .sizeNote = { .quarters = 1.0 }, .densityNote = { .quarters = density } };
        auto e = makeEngine (p);
        const auto out = render (e, in, in, 512, [&] (GrainEngine& g, std::size_t at) {
            p.freeze = at >= 4 * second;
            g.setTransport ({ .bpm = 97 });
            g.setParams (p);
        }).left;
        CHECK (std::abs (20.0 * std::log10 (rms (slice (out, 6, 10)) / rms (slice (out, 2, 4)))) < 1.5);
        double low = 1.0e9, high = 0.0;
        for (double t = 6; t < 9.9; t += 0.04)
        {
            const double now = rms (slice (out, t, t + 0.04));
            low = std::min (low, now);
            high = std::max (high, now);
        }
        CHECK (20.0 * std::log10 (high / low) < 4.0);
    }
}

TEST_CASE ("FREEZE holds the moment that STRETCH had reached")
{
    // The pitch rises all the time, so it tells which moment is heard.
    Mono in (6 * 48000);
    double phase = 0.0;
    for (std::size_t i = 0; i < in.size(); ++i)
        in[i] = 0.4f * static_cast<float> (std::sin (phase += 2.0 * std::numbers::pi * (200.0 + 100.0 * static_cast<double> (i) / 48000.0) / 48000.0));
    EngineParams p;
    p.stretch = 0.5f;
    p.stretchMs = 8000;
    p.density = 8;
    GrainEngine e;
    e.prepare ({});
    e.setParams (p);
    const auto out = render (e, in, in, 512, [&] (GrainEngine& g, std::size_t at) {
        p.freeze = at >= 4 * 48000;
        g.setParams (p);
    }).left;
    const auto pitch = [&] (double from) {
        int crossings = 0;
        for (auto i = static_cast<std::size_t> (from * 48000); i < static_cast<std::size_t> ((from + 0.5) * 48000); ++i)
            crossings += out[i - 1] < 0.0f && out[i] >= 0.0f;
        return 2.0 * crossings;
    };
    CHECK (std::abs (pitch (5.0) - pitch (3.5)) < 30.0);
}

namespace
{
constexpr std::size_t bar = 2 * second;   // at 120 BPM in 4/4, which is used without a host

// Notes that change all the time, so every moment can be told from the others.
Mono melody (double seconds, std::uint64_t seed = 5)
{
    Mono out (static_cast<std::size_t> (seconds * 48000));
    Random random;
    random.seed (seed);
    double phase = 0.0, hz = 200.0;
    for (std::size_t i = 0; i < out.size(); ++i)
    {
        if (i % 6000 == 0)
            hz = 150.0 + 500.0 * static_cast<double> (random.next());
        phase += 2.0 * std::numbers::pi * hz / 48000.0;
        out[i] = 0.3f * static_cast<float> (std::sin (phase) + 0.4 * std::sin (2.0 * phase));
    }
    return out;
}

float furthestApart (const Mono& a, const Mono& b, double from = 0.0)
{
    float worst = 0.0f;
    for (auto i = static_cast<std::size_t> (from * second); i < std::min (a.size(), b.size()); ++i)
        worst = std::max (worst, std::abs (a[i] - b[i]));
    return worst;
}
}

TEST_CASE ("FREEZE can repeat the last bar")
{
    // Even grains at a steady overlap give back the recording, POSITION later.
    const float ms = 1000.0f / 48000.0f;
    const auto in = melody (12);
    const auto out = renderFrozen ({ .sizeMs = 4096 * ms, .density = 4, .positionMs = 500, .freezeLoops = true }, in, { { 4, 12 } });
    float worst = 0.0f;
    for (std::size_t i = 4 * second; i < in.size() - second / 2; ++i)
        if (const auto place = (i - 4 * second) % bar; place > second / 40)   // after the short crossfade
            worst = std::max (worst, std::abs (out.left[i + second / 2] - in[4 * second - bar + place]));
    CHECK (worst < 0.001f);
}

TEST_CASE ("a repeated bar sounds exactly like the same bar played live, with every setting")
{
    const auto once = melody (2);
    Mono in;
    for (int i = 0; i < 6; ++i)
        in.insert (in.end(), once.begin(), once.end());
    const auto check = [&] (EngineParams p, const std::string& name)
    {
        CAPTURE (name);
        const auto live = renderFrozen (p, in, {}).left;
        p.freezeLoops = true;
        const auto looped = renderFrozen (p, in, { { 5.3, 12 } }).left;
        CHECK (rms (slice (live, 6, 12)) > 0.02);
        // HALO's phases wander on their own, so there only the level can be compared.
        if (p.algorithm == Algorithm::halo)
            CHECK (levelDifference (live, looped) < 1.5);
        else
            CHECK (furthestApart (live, looped) < 0.002f);
    };
    check ({}, "plain");
    check ({ .texture = 0.8f }, "texture");
    check ({ .positionMs = 0, .shape = 0.6f, .reverse = 0.5f }, "shape and reverse");
    check ({ .stretch = 0.5f }, "stretch");
    check ({ .pitchSemitones = 5 }, "pitch");
    check ({ .sync = true }, "sync");
    check ({ .texture = 0.5f, .sync = true, .algorithm = Algorithm::drift }, "drift in sync");
    check ({ .algorithm = Algorithm::drift }, "drift");
    check ({ .algorithm = Algorithm::orbit }, "orbit");
    check ({ .algorithm = Algorithm::halo }, "halo");
    check ({ .algorithm = Algorithm::tide }, "tide");
}

TEST_CASE ("a repeated bar follows the tempo, lets no new input in and ends at release")
{
    const auto in = sequence ({ { 300, 4 }, { 1000, 4 } });
    EngineParams p { .texture = 0.3f, .freeze = false, .freezeLoops = true };
    auto e = makeEngine (p);
    const auto out = render (e, in, in, 480, [&] (GrainEngine& g, std::size_t pos)
    {
        g.setTransport ({ .bpm = 60.0, .quartersPerBar = 3.0 });   // a bar lasts 3 seconds
        p.freeze = pos >= 4 * second && pos < 7 * second;
        g.setParams (p);
    }).left;
    CHECK (share (slice (out, 4.7, 7), 300) > 0.95);
    CHECK (share (slice (out, 4.7, 7), 1000) < 0.001);
    CHECK (share (slice (out, 7.5, 8), 1000) > 0.95);
}

TEST_CASE ("after a repeated bar the sound is as if it had never been frozen")
{
    const float ms = 1000.0f / 48000.0f;
    const auto in = melody (12);
    const auto out = renderFrozen ({ .sizeMs = 4096 * ms, .density = 4, .positionMs = 2000, .freezeLoops = true }, in, { { 4, 9 } });
    float worst = 0.0f;
    for (std::size_t i = static_cast<std::size_t> (9.3 * second); i < in.size(); ++i)
        worst = std::max (worst, std::abs (out.left[i] - in[i - 2 * second]));
    CHECK (worst < 0.001f);
}

TEST_CASE ("the kind of FREEZE can change while frozen")
{
    const auto in = sequence ({ { 300, 3 }, { 500, 1 }, { 1000, 8 } });
    // Holds 500 Hz, then repeats the bar with 300 and 500 Hz, then holds what the bar has reached.
    EngineParams p;
    auto e = makeEngine (p);
    const auto out = render (e, in, in, 480, [&] (GrainEngine& g, std::size_t pos)
    {
        p.freeze = pos >= 4 * second;
        p.freezeLoops = pos >= 6 * second && pos < static_cast<std::size_t> (10.7 * second);
        g.setParams (p);
    }).left;
    CHECK (share (slice (out, 4.5, 6), 500) > 0.95);
    CHECK (share (slice (out, 6.5, 7), 300) > 0.95);
    CHECK (share (slice (out, 7.5, 8), 500) > 0.95);
    CHECK (share (slice (out, 8.5, 9), 300) > 0.95);
    CHECK (share (slice (out, 11, 12), 300) > 0.95);
}

TEST_CASE ("no clicks from repeating a bar, however it is switched")
{
    const auto in = sine (100, 14);
    for (double buffer : { 1.0, 32.0 })
        for (float position : { 0.0f, 700.0f })
            for (float size : { 60.0f, 600.0f })
            {
                CAPTURE (buffer);
                CAPTURE (position);
                CAPTURE (size);
                EngineParams p { .sizeMs = size, .density = 3, .positionMs = position };
                auto e = makeEngine (p, { .bufferSeconds = buffer });
                Random random;
                random.seed (9);
                const auto out = render (e, in, in, 480, [&] (GrainEngine& g, std::size_t pos)
                {
                    // Quick changes first, then slow ones.
                    if (pos >= 2 * second && random.next() < (pos < 6 * second ? 0.3f : 0.02f))
                        (random.next() < 0.5f ? p.freeze : p.freezeLoops) ^= true;
                    g.setParams (p);
                }).left;
                CHECK (rms (out) > 0.1);
                CHECK (largestStep (out) < 0.04f);
            }
}

TEST_CASE ("a repeated bar is bit-identical at every buffer size")
{
    const auto in = melody (8);
    const std::vector<Range> pattern { { 3, 6.5 }, { 7, 7.5 } };
    const EngineParams p { .sizeMs = 90, .density = 9, .texture = 0.6f, .freezeLoops = true };
    const auto reference = renderFrozen (p, in, pattern, {}, 480);
    for (int block : { 32, 96, 4800 })
        CHECK (renderFrozen (p, in, pattern, {}, block).left == reference.left);
}

namespace
{
constexpr NoteLength quarter { .quarters = 1.0 };   // half a second at 120 BPM
constexpr NoteLength wholeBar { .bars = 1.0 };

// The largest difference between the end of a render and the same sound one period earlier.
float changeAfter (const Mono& out, double from, double to, double period)
{
    float worst = 0.0f;
    for (auto i = static_cast<std::size_t> (from * second); i < static_cast<std::size_t> (to * second); ++i)
        worst = std::max (worst, std::abs (out[i] - out[i - static_cast<std::size_t> (period * second)]));
    return worst;
}

// Even grains at a steady overlap give back what they read.
EngineParams plainLoop (NoteLength length)
{
    return { .sizeMs = 4096 * 1000.0f / 48000.0f, .density = 4, .positionMs = 0, .freezeLoops = true, .freezeLength = length };
}
}

TEST_CASE ("FREEZE can wait for the next line of the song, when pressed and when released")
{
    const auto in = melody (10);
    for (bool loops : { false, true })
        for (bool sync : { false, true })
        {
            CAPTURE (loops);
            CAPTURE (sync);
            EngineParams p { .texture = 0.4f, .sync = sync, .freezeLoops = loops };
            const auto onTheLines = renderFrozen (p, in, { { 4.5, 7.0 } }).left;
            p.freezeStart = quarter;
            CHECK (renderFrozen (p, in, { { 4.1, 6.6 } }).left == onTheLines);
            p.freezeStart = wholeBar;
            CHECK (renderFrozen (p, in, { { 4.1, 6.6 } }).left == renderFrozen ({ .texture = 0.4f, .sync = sync, .freezeLoops = loops }, in, { { 6, 8 } }).left);
        }
}

TEST_CASE ("FREEZE pressed just after a line does not wait for the next one")
{
    const auto in = melody (6);
    EngineParams p;
    const auto free = renderFrozen (p, in, { { 4.02, 5.01 } }).left;
    p.freezeStart = quarter;
    CHECK (renderFrozen (p, in, { { 4.02, 5.01 } }).left == free);
}

TEST_CASE ("FREEZE pressed and released between two lines does nothing")
{
    const auto in = melody (6);
    EngineParams p { .texture = 0.4f };
    const auto live = renderFrozen (p, in, {}).left;
    p.freezeStart = wholeBar;
    CHECK (renderFrozen (p, in, { { 2.5, 3.5 } }).left == live);
}

TEST_CASE ("the host is told that a released sound goes on until its line")
{
    EngineParams p { .freeze = true, .freezeStart = wholeBar };
    auto e = makeEngine (p);
    render (e, melody (4.1), melody (4.1), 480);
    const double before = e.tailSeconds();
    p.freeze = false;
    e.setParams (p);
    CHECK (e.isFrozen());
    CHECK (e.tailSeconds() == doctest::Approx (before + 2.0));
}

TEST_CASE ("with PITCH, FREEZE is heard on the line")
{
    const auto in = melody (6);
    EngineParams p { .pitchSemitones = 5, .freezeStart = quarter };
    auto e = makeEngine (p);
    double frozenFrom = 0.0;
    render (e, in, in, 48, [&] (GrainEngine& g, std::size_t pos)
    {
        if (frozenFrom == 0.0 && g.isFrozen())
            frozenFrom = static_cast<double> (pos) / second;
        p.freeze = pos >= static_cast<std::size_t> (4.1 * second);
        g.setParams (p);
    });
    // The host makes up for the delay, so the engine works as without PITCH.
    CHECK (frozenFrom >= 4.49);
    CHECK (frozenFrom < 4.51);
}

TEST_CASE ("FREEZE follows the lines of the song when it starts, jumps or loops")
{
    const auto in = melody (12);
    EngineParams p { .freezeStart = wholeBar };
    const auto frozenAt = [&] (double pressed, auto transportAt)
    {
        auto e = makeEngine (p);
        double from = 0.0;
        render (e, in, in, 480, [&] (GrainEngine& g, std::size_t pos)
        {
            const double t = static_cast<double> (pos) / second;
            if (from == 0.0 && g.isFrozen())
                from = t;
            g.setTransport (transportAt (t));
            p.freeze = t >= pressed;
            g.setParams (p);
        });
        return from;
    };
    // Playback starts at 5.3 s, one beat before a bar.
    CHECK (frozenAt (5.0, [] (double t) {
        return Transport { .playing = t >= 5.3 - 1.0e-9, .position = 7.0 + 2.0 * (t - 5.3), .barStart = 4.0 };
    }) == doctest::Approx (5.81).epsilon (0.002));
    // The song's loop ends in the middle of a bar and goes back to a bar.
    CHECK (frozenAt (4.1, [] (double t) {
        return Transport { .playing = true, .position = std::fmod (2.0 * t, 10.0), .barStart = 4.0 * std::floor (std::fmod (2.0 * t, 10.0) / 4.0),
                           .looping = true, .loopStart = 0.0, .loopEnd = 10.0 };
    }) == doctest::Approx (5.01).epsilon (0.003));
}

TEST_CASE ("FREEZE repeats the chosen length, from a quarter note to four bars")
{
    const auto in = melody (30);
    for (auto [length, seconds] : { std::pair { quarter, 0.5 }, { NoteLength { .quarters = 2.0 }, 1.0 }, { wholeBar, 2.0 },
                                    { NoteLength { .bars = 2.0 }, 4.0 }, { NoteLength { .bars = 4.0 }, 8.0 } })
    {
        CAPTURE (seconds);
        const auto out = renderFrozen (plainLoop (length), in, { { 10, 30 } }).left;
        CHECK (changeAfter (out, 10.3 + seconds, 30, seconds) < 0.001f);
        CHECK (changeAfter (out, 10.3 + seconds, 30, 0.5 * seconds) > 0.1f);
        // It is the end of what was played.
        CHECK (changeAfter (out, 10.1, 10 + seconds, seconds) < 0.001f);
    }
}

TEST_CASE ("a long loop is shorter while little has been recorded, and too long a one is halved")
{
    const auto in = melody (20);
    const auto early = renderFrozen (plainLoop ({ .bars = 4.0 }), in, { { 5, 20 } }).left;   // two and a half bars
    CHECK (changeAfter (early, 9.3, 20, 4.0) < 0.001f);
    CHECK (changeAfter (early, 9.3, 20, 2.0) > 0.1f);

    const auto small = renderFrozen (plainLoop ({ .bars = 4.0 }), in, { { 12, 20 } }, { .bufferSeconds = 10 }).left;
    CHECK (changeAfter (small, 16.3, 20, 4.0) < 0.001f);
}

TEST_CASE ("a shorter length is taken at once while a loop plays, a longer one at the next press")
{
    const auto in = melody (16);
    auto p = plainLoop (wholeBar);
    auto e = makeEngine (p);
    const auto out = render (e, in, in, 480, [&] (GrainEngine& g, std::size_t pos)
    {
        p.freeze = pos >= 4 * second;
        p.freezeLength = pos < 7 * second ? wholeBar : pos < 11 * second ? quarter : wholeBar;
        g.setParams (p);
    }).left;
    CHECK (changeAfter (out, 6.3, 7, 2.0) < 0.001f);
    CHECK (changeAfter (out, 7.1, 7.5, 0.5) < 0.001f);   // the last quarter note heard comes again
    CHECK (changeAfter (out, 7.8, 16, 0.5) < 0.001f);

    // A new tempo leaves the loop as it is.
    p = plainLoop (wholeBar);
    auto steady = makeEngine (p);
    const auto kept = render (steady, in, in, 480, [&] (GrainEngine& g, std::size_t pos)
    {
        p.freeze = pos >= 4 * second;
        g.setTransport ({ .bpm = pos < 7 * second ? 120.0 : 200.0 });
        g.setParams (p);
    }).left;
    CHECK (changeAfter (kept, 6.3, 16, 2.0) < 0.001f);
}

TEST_CASE ("no clicks from FREEZE in time, however its settings change")
{
    const auto in = sine (100, 20);
    const NoteLength starts[] { {}, { .quarters = 0.25 }, quarter }, lengths[] { quarter, { .quarters = 2.0 }, wholeBar, { .bars = 4.0 } };
    for (float size : { 60.0f, 600.0f })
    {
        CAPTURE (size);
        EngineParams p { .sizeMs = size, .density = 3 };
        auto e = makeEngine (p);
        Random random;
        random.seed (4);
        const auto out = render (e, in, in, 480, [&] (GrainEngine& g, std::size_t pos)
        {
            if (pos >= 2 * second && random.next() < 0.05f)
                (random.next() < 0.7f ? p.freeze : p.freezeLoops) ^= true;
            if (random.next() < 0.05f)
                p.freezeStart = starts[static_cast<std::size_t> (random.next() * 2.99f)];
            if (random.next() < 0.1f)
                p.freezeLength = lengths[static_cast<std::size_t> (random.next() * 3.99f)];
            g.setParams (p);
        }).left;
        CHECK (rms (out) > 0.1);
        CHECK (largestStep (out) < 0.04f);
    }
}

TEST_CASE ("FREEZE in time is bit-identical at every buffer size")
{
    const auto in = melody (8);
    for (bool loops : { false, true })
    {
        const EngineParams p { .sizeMs = 90, .density = 9, .texture = 0.6f, .freezeLoops = loops, .freezeStart = { .quarters = 0.7 }, .freezeLength = quarter };
        const auto reference = renderFrozen (p, in, { { 3.1, 6.5 } }, {}, 480);
        for (int block : { 32, 96, 4800 })
            CHECK (renderFrozen (p, in, { { 3.1, 6.5 } }, {}, block).left == reference.left);
    }
}
