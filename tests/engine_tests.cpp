#include "TestSupport.h"

#include <doctest.h>

#include <limits>

using namespace nebula;
using namespace test;

namespace
{
GrainEngine makeEngine (const EngineParams& p, EngineConfig c = {})
{
    GrainEngine e;
    e.prepare (c);
    e.setParams (p);
    e.reset();
    return e;
}
}

TEST_CASE ("neutral settings return the input, delayed by POSITION")
{
    // 4096-sample grains, one every 1024 samples, no pitch or texture: the windows sum to a constant.
    const float ms = 1000.0f / 48000.0f;
    auto e = makeEngine ({ .sizeMs = 4096 * ms, .density = 4, .positionMs = 9600 * ms });
    const auto l = tone (110, 2), r = tone (165, 2);
    const auto out = render (e, l, r, 512);
    float worst = 0.0f;
    for (std::size_t i = 20000; i < l.size(); ++i)
        worst = std::max ({ worst, std::abs (out.left[i] - l[i - 9600]), std::abs (out.right[i] - r[i - 9600]) });
    CHECK (worst < 0.001f);
}

TEST_CASE ("output is bit-identical at every buffer size")
{
    const EngineParams p { .sizeMs = 83, .density = 11.3f, .positionMs = 340, .pitchSemitones = 5, .texture = 0.8f, .mix = 0.7f };
    // Few voices, so skipped grains must also be the same.
    for (int voices : { 128, 9 })
    {
        const auto l = tone (110, 3), r = tone (165, 3);
        auto a = makeEngine (p, { .maxGrains = voices });
        const auto reference = render (a, l, r, 480);
        REQUIRE (rms (reference.left) > 0.01);
        for (int block : { 1, 7, 32, 64, 65, 333, 1024, 4096, 200000 })
        {
            CAPTURE (block);
            auto b = makeEngine (p, { .maxGrains = voices });
            const auto out = render (b, l, r, block);
            CHECK (out.left == reference.left);
            CHECK (out.right == reference.right);
        }
    }
}

TEST_CASE ("PITCH moves the tone by the requested interval")
{
    struct Row { float semitones; double hz; };
    for (auto [semitones, hz] : { Row { 12, 600 }, Row { -12, 150 }, Row { 7, 449.4921 } })
    {
        CAPTURE (semitones);
        auto e = makeEngine ({ .sizeMs = 200, .density = 1, .positionMs = 500, .pitchSemitones = semitones });
        const auto in = sine (300, 4);
        const auto out = render (e, in, in, 512);
        // Grains blur a sine into a narrow band, so measure the share of energy within 20 Hz.
        double near = 0.0;
        for (int bin = -60; bin <= 60; ++bin) near += std::pow (levelAt (out.left, hz + bin / 3.0), 2) / 2.0;
        CHECK (near > 0.95 * std::pow (rms (out.left, 48000), 2));
        CHECK (rms (out.left, 48000) > 0.1);
    }
}

TEST_CASE ("DENSITY sets how many grains overlap")
{
    for (float density : { 1.0f, 8.0f, 32.0f })
        for (float texture : { 0.0f, 1.0f })
        {
            CAPTURE (density);
            CAPTURE (texture);
            auto e = makeEngine ({ .sizeMs = 100, .density = density, .texture = texture });
            const auto in = tone (110, 40);
            render (e, in, in, 512);
            // 40 seconds of 100 ms grains. Random spacing alone varies the count by about 3%.
            CHECK (static_cast<double> (e.grainsStarted()) == doctest::Approx (density * 400).epsilon (0.08));
        }
}

TEST_CASE ("SIZE sets how long a sound keeps ringing")
{
    for (float size : { 50.0f, 400.0f })
    {
        auto e = makeEngine ({ .sizeMs = size, .density = 8, .positionMs = 10 });
        Mono in = tone (110, 2);
        std::fill (in.begin() + 48000, in.end(), 0.0f);
        const auto out = render (e, in, in, 512);
        std::size_t last = 0;
        for (std::size_t i = 0; i < out.left.size(); ++i)
            if (std::abs (out.left[i]) > 1.0e-6f) last = i;
        // At normal pitch a grain only replays the past, so size must not lengthen the tail.
        CHECK (last < 48000 + 600);
    }
    // Pitched down, a grain falls behind the input for as long as it lasts.
    auto tailAfter = [] (float size)
    {
        auto e = makeEngine ({ .sizeMs = size, .density = 8, .positionMs = 10, .pitchSemitones = -12 });
        Mono in = tone (110, 3);
        std::fill (in.begin() + 48000, in.end(), 0.0f);
        const auto out = render (e, in, in, 512);
        std::size_t last = 0;
        for (std::size_t i = 0; i < out.left.size(); ++i)
            if (std::abs (out.left[i]) > 1.0e-4f) last = i;
        return static_cast<double> (last - 48000) / 48.0;
    };
    CHECK (tailAfter (50) < 40);
    CHECK (tailAfter (400) > 150);
}

TEST_CASE ("TEXTURE widens the stereo image and is mono-focused at zero")
{
    const auto in = tone (110, 4);
    auto sideLevel = [&] (float texture)
    {
        auto e = makeEngine ({ .density = 6, .texture = texture });
        const auto out = render (e, in, in, 512);
        Mono side (in.size());
        for (std::size_t i = 0; i < in.size(); ++i) side[i] = out.left[i] - out.right[i];
        return rms (side);
    };
    CHECK (sideLevel (0.0f) == 0.0);
    CHECK (sideLevel (0.3f) > 0.001);
    CHECK (sideLevel (1.0f) > 2.0 * sideLevel (0.3f));
}

TEST_CASE ("MIX at zero is the untouched input")
{
    auto e = makeEngine ({ .texture = 1, .mix = 0 });
    const auto l = tone (110, 1), r = tone (165, 1);
    const auto out = render (e, l, r, 512);
    CHECK (out.left == l);
    CHECK (out.right == r);
}

TEST_CASE ("no clicks when every control jumps while playing")
{
    // A 100 Hz sine moves at most 0.0065 per sample, or 0.013 an octave up. A click is far larger.
    const auto in = sine (100, 12);
    auto e = makeEngine ({});
    const auto out = render (e, in, in, 480, [] (GrainEngine& g, std::size_t pos)
    {
        const auto step = pos / 4800;
        g.setParams ({ .sizeMs = step % 2 ? 40.0f : 600.0f,
                       .density = step % 3 ? 3.0f : 24.0f,
                       .positionMs = step % 5 ? 0.0f : 3000.0f,
                       .pitchSemitones = static_cast<float> (static_cast<int> (step % 25) - 12),
                       .texture = step % 4 ? 0.2f : 1.0f,
                       .mix = step % 2 ? 1.0f : 0.3f });
    });
    CHECK (rms (out.left) > 0.05);
    CHECK (largestStep (out.left) < 0.06f);
    CHECK (largestStep (out.right) < 0.06f);
}

TEST_CASE ("grains never cross the recording point")
{
    const auto in = sine (100, 6);
    SUBCASE ("pitched up at zero delay")
    {
        auto e = makeEngine ({ .sizeMs = 250, .density = 2, .positionMs = 0, .pitchSemitones = 12 });
        // Reading at double speed for 250 ms needs a 250 ms head start.
        CHECK (e.effectivePositionMs() == doctest::Approx (250).epsilon (0.002));
        const auto out = render (e, in, in, 512);
        CHECK (largestStep (out.left) < 0.03f);
    }
    SUBCASE ("pitched down at the far end of a short buffer")
    {
        auto e = makeEngine ({ .sizeMs = 400, .density = 2, .positionMs = 1265, .pitchSemitones = -12 },
                             { .bufferSeconds = 1.0 });
        // The buffer holds 1365 ms. A 400 ms grain at half speed falls 200 ms behind, so it must
        // start by 1165 ms or new audio overwrites it halfway through.
        CHECK (e.effectivePositionMs() < 1165.0f);
        const auto out = render (e, in, in, 512);
        CHECK (rms (out.left) > 0.02);
        CHECK (largestStep (out.left) < 0.03f);
    }
}

TEST_CASE ("level stays close to the input across settings")
{
    const auto in = tone (110, 6);
    for (float density : { 2.0f, 8.0f, 64.0f })
        for (float pitch : { -12.0f, 0.0f, 0.3f, 7.0f })
            for (float texture : { 0.0f, 0.3f, 1.0f })
            {
                CAPTURE (density);
                CAPTURE (pitch);
                CAPTURE (texture);
                auto e = makeEngine ({ .sizeMs = 150, .density = density, .positionMs = 500, .pitchSemitones = pitch, .texture = texture });
                const auto out = render (e, in, in, 512);
                const double both = std::sqrt (0.5 * (std::pow (rms (out.left, 48000), 2) + std::pow (rms (out.right, 48000), 2)));
                const double db = 20.0 * std::log10 (both / rms (in, 48000));
                CHECK (db > -7.0);
                CHECK (db < 4.0);
            }
}

TEST_CASE ("wet output never exceeds full scale")
{
    const auto in = sine (100, 3, 48000, 4.0f);
    auto e = makeEngine ({ .density = 40, .texture = 0.5f });
    const auto out = render (e, in, in, 512);
    CHECK (peak (out.left) <= 1.0f);
    CHECK (peak (out.left) > 0.5f);
}

TEST_CASE ("a full voice pool skips grains instead of failing")
{
    auto e = makeEngine ({ .sizeMs = 500, .density = 100 }, { .maxGrains = 16 });
    const auto in = sine (100, 2);
    int most = 0;
    const auto out = render (e, in, in, 64, [&] (GrainEngine& g, std::size_t) { most = std::max (most, g.activeGrains()); });
    CHECK (most == 16);
    CHECK (largestStep (out.left) < 0.06f);
}

TEST_CASE ("bad samples from another plugin do not persist")
{
    auto e = makeEngine ({});
    auto in = tone (110, 1);
    in[1000] = std::numeric_limits<float>::quiet_NaN();
    in[2000] = std::numeric_limits<float>::infinity();
    const auto out = render (e, in, in, 512);
    CHECK (std::all_of (out.left.begin(), out.left.end(), [] (float v) { return std::isfinite (v); }));
}

TEST_CASE ("bad parameter values are limited to a safe range")
{
    const float nan = std::numeric_limits<float>::quiet_NaN();
    for (float bad : { nan, -1.0e9f, 1.0e9f })
    {
        auto e = makeEngine ({ bad, bad, bad, bad, bad, bad });
        const auto in = tone (110, 1);
        const auto out = render (e, in, in, 512);
        CHECK (std::all_of (out.left.begin(), out.left.end(), [] (float v) { return std::isfinite (v) && std::abs (v) <= 1.5f; }));
    }
}

TEST_CASE ("a render can be repeated, and the seed changes it")
{
    const EngineParams p { .texture = 1 };
    const auto in = tone (110, 2);
    auto e = makeEngine (p);
    const auto first = render (e, in, in, 512);
    e.reset();
    CHECK (render (e, in, in, 512).left == first.left);
    auto other = makeEngine (p, { .seed = 2 });
    CHECK (render (other, in, in, 512).left != first.left);
}

TEST_CASE ("timing is the same at other sample rates")
{
    for (double rate : { 44100.0, 96000.0, 192000.0 })
    {
        CAPTURE (rate);
        auto e = makeEngine ({ .sizeMs = 100, .density = 4, .positionMs = 250 }, { .sampleRate = rate });
        Mono in = tone (110, 2, rate);
        std::fill (in.begin(), in.begin() + static_cast<std::ptrdiff_t> (rate), 0.0f);
        const auto out = render (e, in, in, 512);
        std::size_t first = 0;
        while (first < out.left.size() && std::abs (out.left[first]) < 1.0e-4f) ++first;
        CHECK (static_cast<double> (first) / rate == doctest::Approx (1.25).epsilon (0.005));
    }
}

TEST_CASE ("mono input, mono output and in-place processing")
{
    const EngineParams p { .texture = 1 };
    const auto in = tone (110, 1);
    auto a = makeEngine (p);
    const auto stereo = render (a, in, in, 512);

    auto b = makeEngine (p);
    Mono l (in.size()), r (in.size());
    const float* src[] { in.data() };
    float* dst[] { l.data(), r.data() };
    b.process (src, 1, dst, 2, static_cast<int> (in.size()));
    CHECK (l == stereo.left);
    CHECK (r == stereo.right);

    auto c = makeEngine (p);
    Mono il = in, ir = in;
    float* both[] { il.data(), ir.data() };
    c.process (both, 2, both, 2, static_cast<int> (in.size()));
    CHECK (il == stereo.left);
    CHECK (ir == stereo.right);

    auto d = makeEngine (p);
    Mono m (in.size());
    float* one[] { m.data() };
    d.process (src, 1, one, 1, static_cast<int> (in.size()));
    CHECK (rms (m) > 0.05);
}
