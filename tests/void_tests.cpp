#include "TestSupport.h"

#include <doctest.h>

using namespace nebula;
using namespace test;

namespace
{
constexpr std::size_t second = 48000;

EngineParams hollowed (float hollow = 0.65f, float rim = 0.6f, float rateHz = 0.25f, float fallMs = 400.0f)
{
    EngineParams p;
    p.density = 16;
    p.algorithm = Algorithm::voids;
    p.voids = { .hollow = hollow, .rim = rim, .rateHz = rateHz, .fallMs = fallMs };
    return p;
}

Stereo play (const EngineParams& p, const Mono& in, int block = 512, const BlockHook& hook = {})
{
    GrainEngine e;
    e.prepare ({});
    e.setParams (p);
    e.reset();
    return render (e, in, in, block, hook);
}

double decibels (double level) { return 20.0 * std::log10 (level + 1.0e-12); }

double level (const Mono& x, double from, double seconds)
{
    const auto first = x.begin() + static_cast<std::ptrdiff_t> (from * second);
    return decibels (rms (Mono (first, first + static_cast<std::ptrdiff_t> (seconds * second))));
}

// Noise has no phase to line up, so the levels of the two sides tell where the grains are.
Mono hiss (double seconds)
{
    Mono out (static_cast<std::size_t> (seconds * second));
    Random random;
    random.seed (3);
    for (auto& v : out)
        v = 0.4f * (random.next() - 0.5f);
    return out;
}
}

TEST_CASE ("no grain lands inside the empty zone, and the edges are the densest part")
{
    for (float centre : { -0.8f, -0.2f, 0.0f, 0.5f })
        for (float hollow : { 0.3f, 0.5f, 0.65f })
        {
            CAPTURE (centre); CAPTURE (hollow);
            const auto field = voids::Field::at (centre, hollow, 0.6f);
            const float half = voids::widest * hollow;
            int near = 0, far = 0;
            for (int i = 0; i < 1000; ++i)
            {
                const auto spot = field.spot (voids::turnOf (i));
                CHECK (std::abs (spot.pan) <= 1.0f);
                CHECK ((spot.pan <= centre - half + 1.0e-4f || spot.pan >= centre + half - 1.0e-4f || std::abs (spot.pan) > 0.999f));
                near += spot.distance < 0.25f;
                far += spot.distance > 0.75f;
            }
            CHECK (near > 3 * far);
        }
}

TEST_CASE ("the path of VOID covers both sides and never settles into a pattern")
{
    int changes = 0, leftward = 0;
    for (int i = 0; i < 1000; ++i)
    {
        const float here = voids::centreAt (0.5 * i), next = voids::centreAt (0.5 * (i + 1));
        changes += (here < 0.0f) != (next < 0.0f);
        leftward += here < 0.0f;
        CHECK (std::abs (here) <= 1.0f);
        CHECK (std::abs (voids::centreAt (0.5 * i + 1.0e-6) - here) < 1.0e-3f);
    }
    // It mostly crosses, and sometimes stays: neither a swing nor a random walk.
    CHECK (changes > 500);
    CHECK (changes < 850);
    CHECK (std::abs (leftward - 500) < 80);
}

TEST_CASE ("VOID moves the sound far to both sides")
{
    const auto in = hiss (24);
    const auto out = play (hollowed(), in);
    double most = -100.0, least = 100.0;
    for (double t = 2; t < 23.5; t += 0.25)
    {
        const double balance = level (out.right, t, 0.25) - level (out.left, t, 0.25);
        most = std::max (most, balance);
        least = std::min (least, balance);
    }
    CHECK (most > 10.0);
    CHECK (least < -10.0);
}

TEST_CASE ("HOLLOW 0 is exactly the engine alone")
{
    const auto in = tone (110, 4);
    auto p = hollowed (0.0f);
    const auto with = play (p, in);
    p.algorithm = Algorithm::off;
    const auto without = play (p, in);
    CHECK (with.left == without.left);
    CHECK (with.right == without.right);
}

TEST_CASE ("a very small HOLLOW is close to the engine alone")
{
    const auto in = tone (110, 4);
    auto p = hollowed (0.0005f);
    const auto with = play (p, in);
    p.algorithm = Algorithm::off;
    const auto without = play (p, in);
    CHECK (std::abs (level (with.left, 1, 3) - level (without.left, 1, 3)) < 0.5);
}

TEST_CASE ("VOID keeps the level even")
{
    for (const auto& in : { hiss (12), tone (110, 12) })
    {
        EngineParams alone;
        alone.density = 16;
        const auto plain = play (alone, in);
        const auto both = [] (const Stereo& s, double from, double length) {
            return decibels (std::sqrt (0.5 * (std::pow (10.0, level (s.left, from, length) / 10.0) + std::pow (10.0, level (s.right, from, length) / 10.0))));
        };
        for (float hollow : { 0.3f, 0.65f, 1.0f })
            for (float rim : { 0.0f, 0.6f, 1.0f })
                for (float fallMs : { 0.0f, 400.0f, 2000.0f })
                {
                    CAPTURE (hollow); CAPTURE (rim); CAPTURE (fallMs);
                    const auto out = play (hollowed (hollow, rim, 0.25f, fallMs), in);
                    CHECK (both (out, 3, 9) - both (plain, 3, 9) < 3.0);
                    CHECK (both (out, 3, 9) - both (plain, 3, 9) > -3.0);
                }
    }
}

TEST_CASE ("FALL makes the grains behind the edge read further back")
{
    // One burst. Without FALL it is over after POSITION and one grain.
    Mono in (4 * second);
    const auto burst = hiss (0.1);
    std::copy (burst.begin(), burst.end(), in.begin() + second);
    const auto still = play (hollowed (0.65f, 0.3f, 0.25f, 0.0f), in);
    const auto falling = play (hollowed (0.65f, 0.3f, 0.25f, 1500.0f), in);
    const auto late = [] (const Stereo& s) { return std::max (level (s.left, 1.5, 1.2), level (s.right, 1.5, 1.2)); };
    CHECK (late (still) < -100.0);
    CHECK (late (falling) > -50.0);
}

TEST_CASE ("in SYNC a loop in the song gives the same VOID every time")
{
    const auto in = hiss (17);
    Mono looped = in;
    // Two bars at 120 BPM last four seconds, and so does the loop.
    for (std::size_t i = 4 * second; i < looped.size(); ++i)
        looped[i] = looped[i - 4 * second];
    auto p = hollowed();
    p.sync = true;
    p.sizeNote = { .quarters = 0.5 };
    p.densityNote = { .quarters = 0.125 };
    p.voids.rateNote = { .bars = 2.0 };
    p.voids.fallNote = { .quarters = 0.5 };
    const auto out = play (p, looped, 480, [] (GrainEngine& e, std::size_t at) {
        e.setTransport ({ .bpm = 120, .playing = true, .position = 8.0 + std::fmod (static_cast<double> (at) / 24000.0, 8.0), .looping = true, .loopStart = 8, .loopEnd = 16 });
    });
    float worst = 0.0f;
    for (std::size_t i = 9 * second; i < 12 * second; ++i)
        worst = std::max ({ worst, std::abs (out.left[i] - out.left[i + 4 * second]), std::abs (out.right[i] - out.right[i + 4 * second]) });
    CHECK (rms (out.left, 9 * second) > 0.02);
    CHECK (worst < 0.01f);
}

TEST_CASE ("VOID never clicks, while its knobs move and it is switched on and off")
{
    const auto in = sine (100, 12);
    auto p = hollowed();
    const auto out = play (p, in, 480, [&] (GrainEngine& e, std::size_t at) {
        const double t = static_cast<double> (at) / second;
        p.voids.hollow = static_cast<float> (0.5 + 0.5 * std::sin (t));
        p.voids.rim = static_cast<float> (0.5 + 0.5 * std::sin (1.7 * t));
        p.voids.fallMs = static_cast<float> (1000 + 1000 * std::sin (0.7 * t));
        p.voids.rateHz = static_cast<float> (1.0 + 0.9 * std::sin (2.3 * t));
        p.algorithm = std::fmod (t, 2.0) < 1.5 ? Algorithm::voids : Algorithm::off;
        e.setParams (p);
    });
    CHECK (largestStep (out.left) < 0.04f);
    CHECK (largestStep (out.right) < 0.04f);
}

TEST_CASE ("turning RATE never makes the zone jump")
{
    FreePhase phase;
    float last = voids::centreAt (0.0);
    for (int i = 0; i < 20000; ++i)
    {
        phase.setCyclesPerSample ((0.1 + 1.9 * (i % 100) / 100.0) / 48000.0);
        phase.advance (64);
        const float now = voids::centreAt (phase.cyclesSinceReset());
        CHECK (std::abs (now - last) < 0.02f);
        last = now;
    }
}

TEST_CASE ("VOID is bit-identical at every buffer size")
{
    const auto in = tone (110, 5);
    for (bool sync : { false, true })
    {
        auto p = hollowed();
        p.sync = sync;
        p.texture = 0.4f;
        p.lfos = { { { .target = ModTarget::hollow, .rateHz = 1, .depth = 0.5f }, { .target = ModTarget::fall, .rateHz = 0.7f, .depth = 0.5f } } };
        const auto reference = play (p, in, 480);
        for (int block : { 32, 100, 4800 })
        {
            const auto other = play (p, in, block);
            CHECK (other.left == reference.left);
            CHECK (other.right == reference.right);
        }
    }
}

TEST_CASE ("VOID works with FREEZE, MEMORY and PITCH together")
{
    auto p = hollowed();
    p.memory = 1.0f;
    p.pitchSemitones = 3;
    for (bool loops : { false, true })
    {
        p.freezeLoops = loops;
        const auto out = play (p, tone (110, 14), 480, [&] (GrainEngine& e, std::size_t at) {
            p.freeze = at >= 5 * second && at < 10 * second;
            e.setParams (p);
        });
        CHECK (peak (out.left) <= 1.0f);
        CHECK (std::abs (level (out.left, 6, 4) - level (out.left, 2, 3)) < 6.0);
    }
}
