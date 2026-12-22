#include "TestSupport.h"

#include <doctest.h>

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

EngineParams drifting (float reachMs = 500, float rateHz = 0.5f, float wander = 0.5f)
{
    EngineParams p;
    p.algorithm = Algorithm::drift;
    p.drift.reachMs = reachMs;
    p.drift.rateHz = rateHz;
    p.drift.wander = wander;
    return p;
}

EngineParams syncedDrift()
{
    auto p = drifting();
    p.sync = true;
    p.sizeNote = { .quarters = 0.5 };
    p.densityNote = { .quarters = 0.25 };
    p.positionNote = { .quarters = 0.5 };
    p.drift.reachNote = { .quarters = 1.0 };
    p.drift.rateNote = { .bars = 2.0 };
    return p;
}

BlockHook play (double bpm, double from = 0.0)
{
    return [=] (GrainEngine& e, std::size_t pos) {
        const double now = from + static_cast<double> (pos) * bpm / 60.0 / rate;
        e.setTransport ({ .bpm = bpm, .playing = true, .position = now, .barStart = std::floor (now / 4) * 4 });
    };
}

// The delay of every grain, in ms.
std::vector<float> delays (const EngineParams& p, double seconds, const BlockHook& hook = {})
{
    auto e = makeEngine (p);
    auto feed = std::make_unique<VisualFeed>();
    e.setVisualFeed (feed.get());
    feed->open();
    std::vector<float> found;
    const auto collect = [&] {
        GrainEvent events[256];
        const int n = feed->readGrains (events, 256);
        for (int i = 0; i < n; ++i) found.push_back (1000.0f * events[i].delaySeconds);
    };
    const auto in = tone (220, seconds);
    render (e, in, in, 512, [&] (GrainEngine& engine, std::size_t pos) { collect(); if (hook) hook (engine, pos); });
    collect();
    return found;
}

float lowest (const std::vector<float>& x) { return *std::min_element (x.begin(), x.end()); }
float highest (const std::vector<float>& x) { return *std::max_element (x.begin(), x.end()); }

Mono noise (double seconds)
{
    Random random;
    random.seed (7);
    Mono out (static_cast<std::size_t> (seconds * rate));
    for (auto& s : out) s = 0.5f * random.next() - 0.25f;
    return out;
}

double decibels (double ratio) { return 20.0 * std::log10 (ratio); }
}

TEST_CASE ("DRIFT with REACH 0 is identical to no algorithm")
{
    const auto in = tone (220, 3);
    for (bool sync : { false, true })
        for (float texture : { 0.0f, 0.4f })
        {
            auto p = syncedDrift();
            p.sync = sync;
            p.texture = texture;
            p.drift.reachMs = 0;
            p.drift.reachNote = {};
            p.drift.reverse = true;
            auto with = makeEngine (p);
            p.algorithm = Algorithm::off;
            auto without = makeEngine (p);
            CHECK (render (with, in, in, 512).left == render (without, in, in, 512).left);
        }
}

TEST_CASE ("DRIFT keeps every delay between POSITION and POSITION + REACH, and uses that range")
{
    for (float wander : { 0.0f, 0.5f, 1.0f })
    {
        CAPTURE (wander);
        const auto found = delays (drifting (400, 0.3f, wander), 20);
        CHECK (lowest (found) >= 199.9f);
        CHECK (highest (found) <= 600.1f);
        CHECK (highest (found) - lowest (found) > 280.0f);
    }
}

TEST_CASE ("WANDER 0 moves the four currents as one, and WANDER 1 separates them")
{
    const auto spread = [] (float wander) {
        const auto found = delays (drifting (400, 0.2f, wander), 10);
        double sum = 0.0;
        for (std::size_t i = 4; i < found.size(); ++i)
            sum += std::abs (found[i] - found[i - 1]);
        return sum / static_cast<double> (found.size() - 4);
    };
    CHECK (spread (0.0f) < 15.0);
    CHECK (spread (1.0f) > 60.0);
}

TEST_CASE ("a current never reads faster into the past than 90 % of real time")
{
    auto p = drifting (4000, 2.0f, 1.0f);
    p.density = 16;
    const auto found = delays (p, 5);
    const double interval = 120.0 / 16.0;   // ms between grains
    double fastest = 0.0;
    for (std::size_t i = 4; i < found.size(); ++i)
        fastest = std::max (fastest, (found[i] - found[i - 4]) / (4.0 * interval));
    CHECK (fastest <= 0.91);
    CHECK (fastest > 0.5);
}

TEST_CASE ("DRIFT keeps the pitch of a held note")
{
    const auto in = sine (440, 12);
    auto e = makeEngine (drifting (1000, 0.2f, 0.7f));
    const auto out = render (e, in, in, 512).left;
    // The average frequency of everything between 400 and 480 Hz, in cents from 440.
    double energy = 0.0, moment = 0.0;
    for (double hz = 400; hz <= 480; hz += 0.25)
    {
        const double e2 = std::pow (levelAt (out, hz), 2);
        energy += e2;
        moment += e2 * hz;
    }
    CHECK (std::abs (1200.0 * std::log2 (moment / energy / 440.0)) < 5.0);
}

TEST_CASE ("DRIFT does not depend on the host's buffer size")
{
    const auto in = tone (220, 6);
    for (bool sync : { false, true })
        for (bool reverse : { false, true })
        {
            auto p = syncedDrift();
            p.sync = sync;
            p.texture = 0.3f;
            p.drift.reverse = reverse;
            p.lfos[0] = { .target = ModTarget::reach, .rateHz = 0.7f, .depth = 0.5f };
            p.lfos[1] = { .target = ModTarget::wander, .rateHz = 0.3f, .depth = 0.5f };
            auto reference = makeEngine (p);
            const auto expected = render (reference, in, in, 512).left;
            for (int block : { 1, 37, 2048 })
            {
                auto e = makeEngine (p);
                CHECK (render (e, in, in, block).left == expected);
            }
        }
}

TEST_CASE ("in SYNC, DRIFT moves by steps of DENSITY and repeats every RATE")
{
    // At 120 BPM a quarter is 500 ms, so the steps are 125 ms.
    const auto found = delays (syncedDrift(), 24, play (120));
    int moved = 0;
    for (float d : found)
    {
        const float steps = (d - 250.0f) / 125.0f;
        CHECK (steps == doctest::Approx (std::round (steps)).epsilon (0.01));
        CHECK (d >= 249.9f);
        CHECK (d <= 750.1f);
        moved += d > 300.0f;
    }
    CHECK (moved > 20);
    const std::size_t cycle = 32;   // sixteenths in 2 bars
    REQUIRE (found.size() > 4 * cycle);
    for (std::size_t i = 0; i + cycle < found.size(); ++i)
        CHECK (found[i] == found[i + cycle]);

    // Starting later in the song gives what the song has there.
    const auto later = delays (syncedDrift(), 4, play (120, 6));
    for (std::size_t i = 0; i < later.size(); ++i)
        CHECK (later[i] == found[i + 24]);
}

TEST_CASE ("in SYNC, steps stay on the grid when REACH is shorter than DENSITY")
{
    auto p = syncedDrift();
    p.densityNote = { .quarters = 1.0 };
    p.drift.reachNote = { .quarters = 0.5 };
    const auto found = delays (p, 24, play (120));
    CHECK (highest (found) == doctest::Approx (500).epsilon (0.001));
    for (float d : found)
        CHECK ((std::abs (d - 250) < 0.1f || std::abs (d - 500) < 0.1f));
}

TEST_CASE ("the level stays within 3 dB of the engine alone over REACH and WANDER")
{
    for (const auto& in : { noise (10), tone (220, 10) })
        for (float density : { 4.0f, 8.0f })
        {
            const auto level = [&] (float reach, float wander) {
                auto p = drifting (reach, 0.2f, wander);
                p.density = density;
                auto e = makeEngine (p);
                return rms (render (e, in, in, 512).left, static_cast<std::size_t> (3 * rate));
            };
            const double alone = level (0, 0);
            for (float reach : { 100.0f, 500.0f, 2000.0f })
                for (float wander : { 0.0f, 0.3f, 1.0f })
                {
                    CAPTURE (density);
                    CAPTURE (reach);
                    CAPTURE (wander);
                    CHECK (std::abs (decibels (level (reach, wander) / alone)) < 3.0);
                }
        }
}

TEST_CASE ("REVERSE reads backwards while a current moves into the past")
{
    // A rising ramp played backwards falls. Two seconds in, the only current is moving away.
    Mono in (static_cast<std::size_t> (4 * rate));
    for (std::size_t i = 0; i < in.size(); ++i)
        in[i] = static_cast<float> (static_cast<double> (i) / (4 * rate));
    auto p = drifting (400, 0.1f, 0.0f);
    p.density = 0.5f;   // separate grains
    p.sizeMs = 100;
    p.positionMs = 300;
    const auto sides = [&] {
        auto e = makeEngine (p);
        const auto out = render (e, in, in, 512).left;
        const auto from = static_cast<std::size_t> (2 * rate);
        std::size_t start = from;
        while (out[start] != 0.0f) ++start;
        while (out[start] == 0.0f) ++start;
        double first = 0.0, second = 0.0;
        for (std::size_t i = 0; i < 2400; ++i)
            (first += out[start + i], second += out[start + 4798 - i]);
        return second - first;
    };
    CHECK (sides() > 0.0);
    p.drift.reverse = true;
    CHECK (sides() < 0.0);
}

TEST_CASE ("DRIFT moves through a frozen sound, and stays silent and stable at its limits")
{
    auto p = drifting (4000, 0.1f, 1.0f);
    p.positionMs = 4000;
    p.sizeMs = 2000;
    p.density = 64;
    p.texture = 1;
    p.pitchSemitones = 7;
    p.drift.reverse = true;
    const auto in = tone (220, 14);
    auto e = makeEngine (p, { .bufferSeconds = 8 });
    const auto out = render (e, in, in, 512, [&] (GrainEngine& engine, std::size_t pos) {
        p.freeze = pos > 6 * 48000 && pos < 10 * 48000;
        engine.setParams (p);
    });
    CHECK (peak (out.left) <= 1.0f);
    CHECK (std::all_of (out.left.begin(), out.left.end(), [] (float v) { return std::isfinite (v); }));
    CHECK (rms (out.left, static_cast<std::size_t> (8 * rate)) > 0.01);
}
