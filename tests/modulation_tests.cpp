#include "TestSupport.h"

#include <doctest.h>

#include <limits>

using namespace nebula;
using namespace test;

namespace
{
constexpr double rate = 48000.0;

GrainEngine makeEngine (const EngineParams& p, EngineConfig c = {})
{
    GrainEngine e;
    e.prepare (c);
    e.setParams (p);
    e.reset();
    return e;
}

BlockHook play (double bpm, double from = 0.0)
{
    return [=] (GrainEngine& e, std::size_t pos) {
        const double now = from + static_cast<double> (pos) * bpm / 60.0 / rate;
        e.setTransport ({ .bpm = bpm, .playing = true, .position = now, .barStart = std::floor (now / 4) * 4 });
    };
}

Mono constant (double seconds) { return Mono (static_cast<std::size_t> (seconds * rate), 0.5f); }

struct Pulse { int start, length; };

// Separate grains in a render of a constant input. A window is zero on its first sample.
std::vector<Pulse> pulses (const Mono& x)
{
    std::vector<Pulse> found;
    for (int i = 1; i < static_cast<int> (x.size()); ++i)
    {
        const auto at = static_cast<std::size_t> (i);
        if (x[at] != 0.0f && x[at - 1] == 0.0f) found.push_back ({ i - 1, 0 });
        if (x[at] != 0.0f) found.back().length = i - found.back().start + 1;
    }
    return found;
}

EngineParams synced (double size, double density)
{
    EngineParams p;
    p.sync = true;
    p.sizeNote = { .quarters = size };
    p.densityNote = { .quarters = density };
    p.positionNote = {};
    return p;
}
}

TEST_CASE ("LFO shapes")
{
    struct Row { LfoShape shape; float at0, at1, at2, at3; };
    for (auto [shape, a, b, c, d] : { Row { LfoShape::sine, 0, 1, 0, -1 }, Row { LfoShape::triangle, 0, 1, 0, -1 },
                                      Row { LfoShape::rampUp, -1, -0.5f, 0, 0.5f }, Row { LfoShape::rampDown, 1, 0.5f, 0, -0.5f },
                                      Row { LfoShape::square, 1, 1, -1, -1 } })
        for (double cycle : { 0.0, 3.0, -2.0 })
        {
            CAPTURE (static_cast<int> (shape));
            CHECK (lfoValue (shape, cycle) == doctest::Approx (a));
            CHECK (lfoValue (shape, cycle + 0.25) == doctest::Approx (b));
            CHECK (lfoValue (shape, cycle + 0.5) == doctest::Approx (c));
            CHECK (lfoValue (shape, cycle + 0.75) == doctest::Approx (d));
        }
}

namespace
{
// With POSITION further back than the recording, the wet signal is silent and the output shows MIX.
void checkSquareOnMix (EngineParams p, const BlockHook& hook, double halfCycle, double offset)
{
    p.mix = 0.5f;
    p.positionMs = 20000;
    p.positionNote = { .bars = 4 };
    const auto in = constant (3);
    auto e = makeEngine (p);
    const auto out = render (e, in, in, 480, hook).left;
    for (std::size_t i = 0; i < out.size(); ++i)
    {
        const double cycle = (static_cast<double> (i) + offset) / halfCycle;
        const double since = (cycle - std::floor (cycle)) * halfCycle;
        if (i < 1200 || since < 1200 || since > halfCycle - 10) continue; // MIX takes 20 ms to move
        const bool high = static_cast<long> (std::floor (cycle)) % 2 == 0;
        if (std::abs (out[i] - (high ? 0.0f : 0.5f)) > 0.001f)
        {
            FAIL ("sample " << i << " is " << out[i]);
        }
    }
}
}

TEST_CASE ("an LFO runs in Hz in FREE")
{
    EngineParams p;
    p.lfos[0] = { .target = ModTarget::mix, .shape = LfoShape::square, .rateHz = 2.0f, .depth = 1.0f };
    checkSquareOnMix (p, {}, 12000, 0);
    p.lfos[1] = p.lfos[0];
    p.lfos[0] = {};
    p.lfos[1].phase = 0.5f;
    checkSquareOnMix (p, {}, 12000, 12000);
    p.lfos[1].phase = 0.0f;
    p.lfos[1].depth = -1.0f;
    checkSquareOnMix (p, {}, 12000, 12000);
}

TEST_CASE ("an LFO follows the song position in SYNC")
{
    auto p = synced (0.5, 0.5);
    p.lfos[0] = { .target = ModTarget::mix, .shape = LfoShape::square, .rateHz = 7.0f, .rateNote = { .quarters = 1.0 }, .depth = 1.0f };
    checkSquareOnMix (p, play (120), 12000, 0);
    checkSquareOnMix (p, play (120, 5.25), 12000, 6000);
    checkSquareOnMix (p, play (100), 14400, 0);
}

TEST_CASE ("SIZE steps through note lengths in SYNC, from the very grain on the line")
{
    for (float pitch : { 0.0f, 3.0f })
    {
        CAPTURE (pitch);
        auto p = synced (0.25, 2.0);
        p.pitchSemitones = pitch;
        p.positionNote = { .quarters = pitch == 0.0f ? 0.0 : 1.0 };
        // High on one grain, low on the next.
        p.lfos[0] = { .target = ModTarget::size, .shape = LfoShape::square, .rateNote = { .quarters = 4.0 }, .depth = 1.0f };
        const auto in = pitch == 0.0f ? constant (8) : sine (400, 8);
        auto e = makeEngine (p);
        const auto out = render (e, in, in, 512, play (120)).left;
        if (pitch == 0.0f)
        {
            const auto found = pulses (out);
            REQUIRE (found.size() == 8);
            for (std::size_t i = 0; i < found.size(); ++i)
            {
                CHECK (std::abs (found[i].start - static_cast<int> (i) * 48000) <= 1);
                CHECK (std::abs (found[i].length - (i % 2 == 0 ? 24000 : 1500)) <= 2); // 1/4 and 1/64
            }
        }
        else
        {
            // The transposer delays the sound, but the pattern must not shift by a grain.
            for (std::size_t i = 2; i < 8; ++i)
            {
                double energy = 0.0;
                for (std::size_t s = i * 48000 - 4000; s < i * 48000 + 30000 && s < out.size(); ++s) energy += out[s] * out[s];
                CHECK ((energy > 400) == (i % 2 == 0));
            }
        }
    }
}

TEST_CASE ("SIZE moves smoothly in FREE")
{
    EngineParams p { .sizeMs = 40, .density = 0.2f, .positionMs = 0 };
    p.lfos[0] = { .target = ModTarget::size, .shape = LfoShape::sine, .rateHz = 0.21f, .depth = 0.5f };
    const auto in = constant (10);
    auto e = makeEngine (p);
    const auto found = pulses (render (e, in, in, 512).left);
    REQUIRE (found.size() > 20);
    int lowest = 1 << 30, highest = 0;
    for (std::size_t i = 0; i + 1 < found.size(); ++i)
    {
        const double cycle = 0.21 * found[i].start / rate;
        CHECK (found[i].length == doctest::Approx (1920 * std::pow (2.0, std::sin (2 * std::numbers::pi * cycle))).epsilon (0.01));
        lowest = std::min (lowest, found[i].length);
        highest = std::max (highest, found[i].length);
    }
    CHECK (lowest < 1000);
    CHECK (highest > 3700);
}

TEST_CASE ("DENSITY stays on the grid in SYNC, without repeated grains")
{
    for (double bpm : { 120.0, 133.7 })
    {
        CAPTURE (bpm);
        auto p = synced (1.0 / 16, 0.5);
        p.lfos[0] = { .target = ModTarget::density, .shape = LfoShape::sine, .rateNote = { .quarters = 3.7 }, .depth = 1.0f };
        const auto in = constant (12);
        // A steady pace of 120 thirty-second notes a second leaves room to see doubled grains.
        p.sizeNote = { .quarters = 1.0 / 32 };
        auto e = makeEngine (p);
        const auto found = pulses (render (e, in, in, 512, play (bpm)).left);
        const double line = 0.125 * 60 / bpm * rate; // 1/32, the shortest gap
        int shortest = 1 << 30, longest = 0;
        for (std::size_t i = 0; i < found.size(); ++i)
        {
            const double lines = found[i].start / line;
            CHECK (std::abs (lines - std::round (lines)) * line <= 1.01);
            if (i == 0) continue;
            const int gap = static_cast<int> (std::lround ((found[i].start - found[i - 1].start) / line));
            shortest = std::min (shortest, gap);
            longest = std::max (longest, gap);
        }
        CHECK (shortest == 1);
        CHECK (longest >= 8);
        CHECK (e.grainsStarted() - found.size() <= 1);   // one may start within the latency
    }
}

TEST_CASE ("POSITION swings from zero to twice its value")
{
    // The input rises steadily, so its level says when it was recorded.
    Mono in (12 * 48000);
    for (std::size_t i = 0; i < in.size(); ++i) in[i] = static_cast<float> (i) / static_cast<float> (in.size());
    EngineParams p { .sizeMs = 4096 / 48.0f, .density = 4, .positionMs = 1000 };
    p.lfos[0] = { .target = ModTarget::position, .shape = LfoShape::triangle, .rateHz = 0.25f, .depth = 1.0f };
    auto e = makeEngine (p);
    const auto out = render (e, in, in, 512).left;
    const auto delayMs = [&] (double seconds) {
        const auto i = static_cast<std::size_t> (seconds * rate);
        return 1000.0 * (seconds - out[i] * 12.0);
    };
    CHECK (delayMs (5.05) == doctest::Approx (2000).epsilon (0.05));
    CHECK (delayMs (6.05) == doctest::Approx (1000).epsilon (0.08));
    CHECK (std::abs (delayMs (7.05)) < 100);
}

TEST_CASE ("POSITION moves in quarters of its value in SYNC")
{
    Mono in (12 * 48000);
    for (std::size_t i = 0; i < in.size(); ++i) in[i] = static_cast<float> (i) / static_cast<float> (in.size());
    auto p = synced (0.25, 0.5);
    p.positionNote = { .quarters = 2.0 };   // one second
    p.lfos[0] = { .target = ModTarget::position, .shape = LfoShape::sine, .rateNote = { .quarters = 7.3 }, .depth = 1.0f };
    auto e = makeEngine (p);
    const auto out = render (e, in, in, 512, play (120)).left;
    std::vector<int> seen;
    for (int grain = 10; grain < 45; ++grain)
    {
        // The middle of a window is 1, so the output there is the input at that moment.
        const double middle = grain * 12000 + 3000;
        const double quarters = (middle - out[static_cast<std::size_t> (middle)] * static_cast<double> (in.size())) / 12000.0;
        CHECK (std::abs (quarters - std::round (quarters)) < 0.01);
        seen.push_back (static_cast<int> (std::lround (quarters)));
    }
    CHECK (*std::min_element (seen.begin(), seen.end()) == 0);
    CHECK (*std::max_element (seen.begin(), seen.end()) == 8);
}

TEST_CASE ("TEXTURE is modulated")
{
    EngineParams p { .sizeMs = 60, .density = 6, .texture = 0.5f };
    p.lfos[1] = { .target = ModTarget::texture, .shape = LfoShape::square, .rateHz = 0.5f, .depth = 0.5f };
    const auto in = tone (110, 6);
    auto e = makeEngine (p);
    const auto out = render (e, in, in, 512);
    const auto width = [&] (double from, double to) {
        Mono d;
        for (auto i = static_cast<std::size_t> (from * rate); i < static_cast<std::size_t> (to * rate); ++i) d.push_back (out.left[i] - out.right[i]);
        return rms (d);
    };
    CHECK (width (2.2, 2.9) > 0.01);
    CHECK (width (3.2, 3.9) < 1.0e-6);
}

TEST_CASE ("both LFOs add up on one target")
{
    EngineParams p { .positionMs = 20000, .mix = 0.5f };
    p.lfos[0] = { .target = ModTarget::mix, .shape = LfoShape::square, .rateHz = 0.01f, .depth = 0.25f };
    p.lfos[1] = p.lfos[0];
    const auto in = constant (1);
    auto e = makeEngine (p);
    CHECK (render (e, in, in, 512).left.back() == doctest::Approx (0.0f));
}

TEST_CASE ("an LFO without a target or depth changes nothing")
{
    const EngineParams plain { .sizeMs = 90, .density = 6, .texture = 0.5f, .mix = 0.8f };
    auto off = plain, flat = plain;
    off.lfos[0] = { .shape = LfoShape::square, .rateHz = 3.0f, .depth = 1.0f };
    flat.lfos[0] = { .target = ModTarget::size, .rateHz = 3.0f };
    const auto in = tone (110, 2);
    auto a = makeEngine (plain), b = makeEngine (off), c = makeEngine (flat);
    const auto reference = render (a, in, in, 512).left;
    CHECK (render (b, in, in, 512).left == reference);
    CHECK (render (c, in, in, 512).left == reference);
}

TEST_CASE ("modulation is bit-identical at every buffer size")
{
    for (bool sync : { false, true })
        for (auto [first, second] : { std::pair { ModTarget::size, ModTarget::density }, std::pair { ModTarget::position, ModTarget::texture },
                                      std::pair { ModTarget::mix, ModTarget::density } })
        {
            CAPTURE (sync);
            CAPTURE (static_cast<int> (first));
            auto p = synced (0.5, 0.25);
            p.sync = sync;
            p.density = 7;
            p.texture = 0.4f;
            p.mix = 0.6f;
            p.positionNote = { .quarters = 0.5 };
            p.lfos[0] = { .target = first, .shape = LfoShape::sine, .rateHz = 1.7f, .rateNote = { .quarters = 1.0 / 3 }, .depth = 0.8f };
            p.lfos[1] = { .target = second, .shape = LfoShape::rampDown, .rateHz = 5.3f, .rateNote = { .quarters = 1.5 }, .depth = -0.9f, .phase = 0.3f };
            const auto l = tone (110, 2), r = tone (165, 2);
            auto a = makeEngine (p);
            const auto reference = render (a, l, r, 480, play (133.7, 7.1));
            REQUIRE (rms (reference.left) > 0.01);
            for (int block : { 1, 65, 333, 4096 })
            {
                CAPTURE (block);
                auto b = makeEngine (p);
                const auto out = render (b, l, r, block, play (133.7, 7.1));
                CHECK (out.left == reference.left);
                CHECK (out.right == reference.right);
            }
        }
}

TEST_CASE ("no clicks from fast, deep modulation")
{
    const auto in = sine (110, 4);
    for (bool sync : { false, true })
        for (auto target : { ModTarget::size, ModTarget::density, ModTarget::position, ModTarget::texture, ModTarget::mix })
        {
            CAPTURE (sync);
            CAPTURE (static_cast<int> (target));
            auto p = synced (0.5, 0.25);
            p.sync = sync;
            p.positionNote = { .quarters = 0.5 };
            p.mix = 0.5f;
            p.lfos[0] = { .target = target, .shape = LfoShape::square, .rateHz = 8.0f, .rateNote = { .quarters = 0.25 }, .depth = 1.0f };
            auto e = makeEngine (p);
            const auto out = render (e, in, in, 512, play (120));
            CHECK (rms (out.left) > 0.01);
            CHECK (largestStep (out.left) < 0.05f);
        }
}

TEST_CASE ("bad LFO values are limited to a safe range")
{
    const auto in = tone (110, 1);
    for (float bad : { std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(), -1.0e30f, 1.0e30f })
        for (auto target : { ModTarget::size, ModTarget::density, ModTarget::position, ModTarget::texture, ModTarget::mix })
        {
            EngineParams p;
            p.sync = target == ModTarget::density;
            p.lfos[0] = { .target = target, .rateHz = bad, .rateNote = { .quarters = static_cast<double> (bad) }, .depth = bad, .phase = bad };
            auto e = makeEngine (p);
            for (float v : render (e, in, in, 512).left) REQUIRE (std::isfinite (v));
        }
}

TEST_CASE ("SIZE only uses halves and doubles of its note in SYNC")
{
    auto p = synced (0.25, 2.0);
    p.lfos[0] = { .target = ModTarget::size, .shape = LfoShape::sine, .rateNote = { .quarters = 13.0 }, .depth = 1.0f };
    const auto in = constant (12);
    auto e = makeEngine (p);
    for (auto [start, length] : pulses (render (e, in, in, 512, play (120)).left))
    {
        const double octaves = std::log2 (length / 6000.0);
        CHECK (std::abs (octaves - std::round (octaves)) < 0.01);
    }
}

TEST_CASE ("a line that has just played does not play again when the step changes")
{
    GridClock clock;
    clock.prepare (48000);
    clock.setStep (0.5);
    REQUIRE (clock.isDue());
    clock.grainStarted();
    clock.advance (1);
    clock.setStep (0.25);
    CHECK_FALSE (clock.isDue());
    CHECK (clock.distance (100000) == 5999);
}
