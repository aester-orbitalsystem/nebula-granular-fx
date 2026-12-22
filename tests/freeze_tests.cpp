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
