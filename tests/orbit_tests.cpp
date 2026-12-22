#include "TestSupport.h"

#include <doctest.h>

#include <memory>

using namespace nebula;
using namespace test;

namespace
{
constexpr double rate = 48000.0;

EngineParams orbiting (float radius = 1.0f, float gapMs = 250.0f, float rateHz = 0.25f)
{
    EngineParams p;
    p.algorithm = Algorithm::orbit;
    p.orbit.radius = radius;
    p.orbit.gapMs = gapMs;
    p.orbit.rateHz = rateHz;
    return p;
}

EngineParams syncedOrbit (bool together = false)
{
    auto p = orbiting();
    p.sync = true;
    p.orbit.together = together;
    return p;
}

GrainEngine makeEngine (const EngineParams& p)
{
    GrainEngine e;
    e.prepare ({});
    e.setParams (p);
    e.reset();
    return e;
}

Stereo play (const EngineParams& p, const Mono& in, int block = 512, const BlockHook& hook = {})
{
    auto e = makeEngine (p);
    return render (e, in, in, block, hook);
}

BlockHook song (double bpm, double loopQuarters = 0.0)
{
    return [=] (GrainEngine& e, std::size_t pos) {
        double now = static_cast<double> (pos) * bpm / 60.0 / rate;
        if (loopQuarters > 0.0)
            now = std::fmod (now, loopQuarters);
        e.setTransport ({ .bpm = bpm, .playing = true, .position = now, .barStart = std::floor (now / 4 + 1.0e-9) * 4,
                          .looping = loopQuarters > 0.0, .loopEnd = loopQuarters });
    };
}

std::vector<float> delays (const EngineParams& p, double seconds, const BlockHook& hook = {})
{
    auto e = makeEngine (p);
    auto feed = std::make_unique<VisualFeed>();
    e.setVisualFeed (feed.get());
    feed->open();
    std::vector<float> found;
    const auto in = tone (220, seconds);
    const auto collect = [&] {
        GrainEvent events[256];
        const int n = feed->readGrains (events, 256);
        for (int i = 0; i < n; ++i) found.push_back (1000.0f * events[i].delaySeconds);
    };
    render (e, in, in, 512, [&] (GrainEngine& engine, std::size_t pos) { collect(); if (hook) hook (engine, pos); });
    collect();
    return found;
}

double decibels (double ratio) { return 20.0 * std::log10 (ratio); }

Mono noise (double seconds)
{
    Random random;
    random.seed (7);
    Mono out (static_cast<std::size_t> (seconds * rate));
    for (auto& s : out) s = 0.5f * random.next() - 0.25f;
    return out;
}

double power (const Stereo& x, std::size_t from = 48000)
{
    return std::hypot (rms (x.left, from), rms (x.right, from));
}
}

TEST_CASE ("ORBIT with RADIUS 0 and GAP 0 is identical to no algorithm")
{
    const auto in = tone (220, 3);
    for (bool sync : { false, true })
        for (bool together : { false, true })
        {
            auto p = syncedOrbit (together);
            p.sync = sync;
            p.texture = 0.4f;
            p.memory = 0.5f;
            p.orbit.radius = 0;
            p.orbit.gapMs = 0;
            p.orbit.gapNote = {};
            const auto with = play (p, in);
            p.algorithm = Algorithm::off;
            CHECK (with.left == play (p, in).left);
        }
}

TEST_CASE ("satellites go left, right, close and far, and meet again after two outer turns")
{
    for (auto resonance : { Resonance::oneOneOne, Resonance::oneTwoFour, Resonance::twoThreeFour })
        for (int i = 0; i < orbit::numSatellites; ++i)
        {
            float left = 0, right = 0, near = 1, far = 0;
            for (double c = 0; c < 1; c += 0.0005)
            {
                const auto at = orbit::placeAt (i, c, resonance, 1.0f);
                left = std::min (left, at.pan);
                right = std::max (right, at.pan);
                near = std::min (near, at.distance);
                far = std::max (far, at.distance);
            }
            CHECK (left == doctest::Approx (-orbit::sizeOf (i)).epsilon (0.001));
            CHECK (right == doctest::Approx (orbit::sizeOf (i)).epsilon (0.001));
            CHECK (near < 0.001f);
            CHECK (far == doctest::Approx (orbit::sizeOf (i)).epsilon (0.001));
            CHECK (orbit::placeAt (i, 0.2, resonance, 1).pan == doctest::Approx (orbit::placeAt (i, 5.2, resonance, 1).pan).epsilon (0.001));
        }
}

TEST_CASE ("the sound of one satellite is where the satellite is, and quieter when it is far")
{
    // With a slow orbit and only the inner satellite fed, the balance of the output follows its place.
    OrbitMixer mixer;
    mixer.prepare (rate);
    const auto in = tone (220, 0.1);
    const auto levels = [&] (orbit::Place place) {
        mixer.reset();
        mixer.moveTo ({ place, place, place }, 1.0f);
        Stereo out { Mono (in.size()), Mono (in.size()) };
        mixer.add (0, in.data(), in.data(), out.left.data(), out.right.data(), static_cast<int> (in.size()));
        return out;
    };
    const auto close = levels ({ 0, 0 }), far = levels ({ 0, 1 }), right = levels ({ 1, 0.5f });
    CHECK (rms (close.left) == doctest::Approx (rms (close.right)));
    CHECK (decibels (rms (far.left) / rms (close.left)) < -9.0);
    CHECK (rms (right.left) < 0.001);
    CHECK (rms (right.right) > 0.05);
}

TEST_CASE ("one side of a stereo sound is never lost")
{
    const auto in = tone (220, 8);
    const Mono silent (in.size());
    auto e = makeEngine (orbiting (1.0f, 250, 0.5f));
    const auto out = render (e, in, silent, 512);
    auto f = makeEngine (orbiting (1.0f, 250, 0.5f));
    const auto centred = render (f, in, in, 512);
    CHECK (decibels (power (out) / power (centred)) > -7.0);
}

TEST_CASE ("the picture is told where the satellites are")
{
    auto e = makeEngine (orbiting (1.0f, 250, 0.5f));
    auto feed = std::make_unique<VisualFeed>();
    e.setVisualFeed (feed.get());
    const Mono in (24000);   // a quarter turn of the outer satellite
    test::renderLate (e, in, in, 512);
    const auto places = feed->satellites();
    for (int i = 0; i < orbit::numSatellites; ++i)
    {
        const auto expected = orbit::placeAt (i, 0.125, Resonance::oneTwoFour, 1.0f);
        CHECK (places[static_cast<std::size_t> (i)].pan == doctest::Approx (expected.pan).epsilon (0.03));
        CHECK (places[static_cast<std::size_t> (i)].distance == doctest::Approx (expected.distance).epsilon (0.03));
    }
}

TEST_CASE ("each satellite reads one GAP further back than the last")
{
    const auto found = delays (orbiting (1.0f, 300), 2);
    REQUIRE (found.size() > 30);
    for (std::size_t i = 0; i < found.size(); ++i)
        CHECK (found[i] == doctest::Approx (200 + 300 * static_cast<double> (i % 3)).epsilon (0.001));
}

TEST_CASE ("in SYNC the turns make 3-3-2 in every bar, or all three play together")
{
    // At 120 BPM a GAP of 1/8 is 250 ms, and POSITION is 500 ms.
    const auto inTurn = delays (syncedOrbit(), 8, song (120));
    REQUIRE (inTurn.size() >= 32);
    for (std::size_t i = 0; i < 32; ++i)
        CHECK (inTurn[i] == doctest::Approx (500 + 250 * static_cast<double> (i % 8 % 3)).epsilon (0.001));
    const auto together = delays (syncedOrbit (true), 8, song (120));
    REQUIRE (together.size() >= 96);
    for (std::size_t i = 0; i < 96; ++i)
        CHECK (together[i] == doctest::Approx (500 + 250 * static_cast<double> (i % 3)).epsilon (0.001));
}

TEST_CASE ("in SYNC every satellite plays, even when DENSITY is longer than a third of a bar")
{
    auto p = syncedOrbit();
    p.densityNote = { .quarters = 2.0 };
    const auto found = delays (p, 12, song (120));
    REQUIRE (found.size() > 6);
    CHECK (*std::max_element (found.begin(), found.end()) == doctest::Approx (1000).epsilon (0.001));
}

TEST_CASE ("a loop as long as the orbits' cycle repeats exactly")
{
    // Bars of 2 s; the cycle is two turns of 2 BARS. The fourth pass must equal the third.
    auto p = syncedOrbit();
    p.orbit.rateNote = { .bars = 1.0 };
    const std::size_t pass = 4 * 48000;
    Mono in (4 * pass);
    const auto once = tone (220, 4);
    for (std::size_t i = 0; i < in.size(); ++i) in[i] = once[i % pass];
    const auto out = play (p, in, 480, song (120, 8.0)).left;
    float most = 0.0f;
    for (std::size_t i = 0; i < pass; ++i)
        most = std::max (most, std::abs (out[2 * pass + i] - out[3 * pass + i]));
    CHECK (most < 1.0e-3f);
}

TEST_CASE ("ORBIT does not depend on the buffer size")
{
    const auto in = tone (110, 4);
    for (bool sync : { false, true })
        for (bool together : { false, true })
            for (float texture : { 0.0f, 0.5f })
            {
                auto p = syncedOrbit (together);
                p.sync = sync;
                p.texture = texture;
                p.memory = 0.4f;
                p.lfos[0] = { .target = ModTarget::radius, .rateHz = 1.3f, .depth = 0.8f };
                p.lfos[1] = { .target = ModTarget::gap, .rateHz = 0.7f, .depth = 0.8f };
                const auto a = play (p, in, 512), b = play (p, in, 37);
                CHECK (a.left == b.left);
                CHECK (a.right == b.right);
            }
}

TEST_CASE ("the level stays within 3 dB for every RADIUS and GAP")
{
    const auto in = noise (12);
    for (float density : { 2.0f, 4.0f, 16.0f })
    {
        auto p = orbiting (0, 0);
        p.density = density;
        const double plain = power (play (p, in));
        for (float radius : { 0.0f, 0.5f, 1.0f })
            for (float gap : { 0.0f, 1.0f, 20.0f, 250.0f })
            {
                CAPTURE (density);
                CAPTURE (radius);
                CAPTURE (gap);
                p.orbit.radius = radius;
                p.orbit.gapMs = gap;
                CHECK (std::abs (decibels (power (play (p, in)) / plain)) < 3.0);
            }
    }
}

TEST_CASE ("a held low note does not fade when satellites meet")
{
    for (double hz : { 55.0, 82.4, 110.0, 220.0, 440.0 })
        for (float gap : { 120.0f, 250.0f, 350.0f })
        {
            CAPTURE (hz);
            CAPTURE (gap);
            const auto in = sine (hz, 10, rate, 0.3f);
            auto p = orbiting (1.0f, gap, 0.2f);
            p.sizeMs = 180;
            p.density = 6;
            const auto out = play (p, in);
            double low = 1.0e9;
            for (std::size_t from = 96000; from + 9600 <= in.size(); from += 9600)
            {
                double sum = 0;
                for (std::size_t i = from; i < from + 9600; ++i)
                    sum += static_cast<double> (out.left[i]) * out.left[i] + static_cast<double> (out.right[i]) * out.right[i];
                low = std::min (low, std::sqrt (sum / 9600));
            }
            CHECK (decibels (low / power (out)) > -6.0);
        }
}

TEST_CASE ("switching ORBIT, its settings and FREEZE does not click")
{
    const auto in = sine (110, 6, rate, 0.4f);
    const auto out = play (orbiting(), in, 480, [] (GrainEngine& e, std::size_t pos) {
        const auto step = pos / 9600;
        auto p = orbiting (step % 3 == 0 ? 0.0f : 1.0f, step % 4 < 2 ? 0.0f : 200.0f);
        p.algorithm = step % 5 == 4 ? Algorithm::off : Algorithm::orbit;
        p.orbit.resonance = static_cast<Resonance> (step % 3);
        p.freeze = step % 7 == 6;
        e.setParams (p);
    });
    CHECK (largestStep (out.left) < 0.05f);
    CHECK (largestStep (out.right) < 0.05f);
}

TEST_CASE ("MEMORY at 100 % does not grow louder with ORBIT than alone")
{
    const auto in = tone (110, 25);
    for (float density : { 4.0f, 16.0f })
    {
        auto p = orbiting (1.0f, 250);
        p.memory = 1;
        p.density = density;
        const auto with = play (p, in);
        p.algorithm = Algorithm::off;
        const auto alone = play (p, in);
        CAPTURE (density);
        CHECK (decibels (power (with, 48000 * 20) / power (alone, 48000 * 20)) < 3.0);
    }
}

TEST_CASE ("ORBIT falls silent when its input does, within the reported tail")
{
    for (float memory : { 0.0f, 0.6f, 0.8f })
    {
        auto p = orbiting (1.0f, 1500);
        p.memory = memory;
        const double tail = makeEngine (p).tailSeconds();
        auto in = tone (220, 5);
        in.resize (in.size() + static_cast<std::size_t> ((tail + 1.0) * rate));
        const auto out = play (p, in).left;
        CHECK (peak (Mono (out.end() - 48000, out.end())) < 0.001f);
    }
}
