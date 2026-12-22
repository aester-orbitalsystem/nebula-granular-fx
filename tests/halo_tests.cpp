#include "TestSupport.h"

#include <doctest.h>

#include <limits>

using namespace nebula;
using namespace test;

namespace
{
constexpr double rate = 48000.0;

EngineParams haloed (float glow = 1.0f, float diffuse = 0.0f, float bloomMs = 1000.0f, float tint = 0.0f)
{
    EngineParams p;
    p.algorithm = Algorithm::halo;
    p.halo = { .glow = glow, .diffuse = diffuse, .bloomMs = bloomMs, .tint = tint };
    return p;
}

Stereo play (const EngineParams& p, const Mono& in, int block = 512, const BlockHook& hook = {}, double sampleRate = rate)
{
    GrainEngine e;
    e.prepare ({ .sampleRate = sampleRate });
    e.setParams (p);
    e.reset();
    return render (e, in, in, block, hook);
}

double decibels (double level) { return 20.0 * std::log10 (level + 1.0e-12); }

Mono part (const Mono& x, double from, double seconds)
{
    const auto start = x.begin() + static_cast<std::ptrdiff_t> (from * rate);
    return { start, start + static_cast<std::ptrdiff_t> (seconds * rate) };
}

// Where the energy near one frequency lies, in cents from it: its middle and how much is further than 100.
struct Spread { double middle, far; };
Spread spreadAround (const Mono& x, double hz)
{
    double sum = 0.0, weighted = 0.0, far = 0.0;
    for (double cents = -400.0; cents <= 400.0; cents += 2.0)
    {
        const double level = levelAt (x, hz * std::exp2 (cents / 1200.0));
        sum += level * level;
        weighted += level * level * cents;
        if (std::abs (cents) > 100.0)
            far += level * level;
    }
    return { weighted / sum, far / sum };
}
}

TEST_CASE ("at GLOW 0, HALO changes nothing")
{
    const auto in = tone (220, 3);
    auto p = haloed (0.0f, 0.5f);
    const auto with = play (p, in);
    p.algorithm = Algorithm::off;
    const auto without = play (p, in);
    CHECK (with.left == without.left);
    CHECK (with.right == without.right);
}

TEST_CASE ("without DIFFUSE the halo holds a note steadily at its own pitch")
{
    for (double hz : { 110.0, 445.0, 1760.0 })
    {
        auto p = haloed();
        p.density = 8;
        const auto out = part (play (p, sine (hz, 9)).left, 3, 5);
        double low = 1.0e9, high = -1.0e9;
        for (double at = 0; at < 4.9; at += 0.1)
        {
            const double level = decibels (rms (part (out, at, 0.1)));
            low = std::min (low, level);
            high = std::max (high, level);
        }
        int crossings = 0;
        for (std::size_t i = 1; i < out.size(); ++i)
            crossings += out[i - 1] < 0.0f && out[i] >= 0.0f;
        CAPTURE (hz);
        CHECK (high - low < 1.0);
        CHECK (std::abs (1200.0 * std::log2 (crossings / 5.0 / hz)) < 5.0);
    }
}

TEST_CASE ("DIFFUSE spreads a note evenly to both sides, further than a semitone at most")
{
    const auto in = sine (440, 40);
    const auto third = spreadAround (play (haloed (1, 0.3f), in).left, 440);
    const auto wide = play (haloed (1, 1), in);
    const auto most = spreadAround (wide.left, 440), other = spreadAround (wide.right, 440);
    CHECK (std::abs (third.middle) < 5.0);
    CHECK (std::abs (0.5 * (most.middle + other.middle)) < 15.0);
    CHECK (third.far < 0.01);
    CHECK (most.far > 0.1);
}

TEST_CASE ("the halo dies away in about BLOOM and then stays silent")
{
    auto in = tone (220, 4);
    in.resize (in.size() + 12 * 48000);
    const auto out = play (haloed (1, 0.4f, 2000), in).left;
    const double before = decibels (rms (part (out, 3, 1)));
    CHECK (decibels (rms (part (out, 5, 0.2))) - before > -45.0);
    CHECK (decibels (rms (part (out, 7, 0.2))) - before < -55.0);
    CHECK (peak (part (out, 15, 1)) == 0.0f);
}

TEST_CASE ("in SYNC, BLOOM is a length in notes")
{
    auto in = tone (220, 3);
    in.resize (in.size() + 5 * 48000);
    auto p = haloed (1, 0.2f, 20);
    p.sync = true;
    const auto level = [&] (NoteLength note)
    {
        p.halo.bloomNote = note;
        return decibels (rms (part (play (p, in, 512, [] (GrainEngine& e, std::size_t at) {
            e.setTransport ({ .bpm = 120, .playing = true, .position = static_cast<double> (at) * 2.0 / rate });
        }).left, 5, 0.3)));
    };
    CHECK (level ({ .bars = 2 }) > level ({ .quarters = 1 }) + 20.0);
}

TEST_CASE ("the halo turns a click into a soft swell")
{
    Mono in (3 * 48000);
    for (int i = 0; i < 48; ++i) in[48000 + i] = i % 2 ? -0.9f : 0.9f;
    auto p = haloed (0);
    p.density = 8;
    const auto plain = play (p, in).left;
    p.halo.glow = 1;
    const auto soft = play (p, in).left;
    CHECK (peak (soft) > 0.0f);
    CHECK (peak (soft) < 0.35f * peak (plain));
    CHECK (largestStep (soft) < 0.35f * largestStep (plain));
}

TEST_CASE ("HALO does not depend on the host's buffer size")
{
    const auto in = tone (150, 4);
    auto p = haloed (0.6f, 0.5f);
    p.texture = 0.5f;
    p.lfos[0] = { .target = ModTarget::diffuse, .rateHz = 1, .depth = 0.5f };
    const auto reference = play (p, in, 512);
    for (int block : { 1, 37, 4096 })
        CHECK (play (p, in, block).left == reference.left);
}

TEST_CASE ("the level stays within 3 dB over GLOW, DIFFUSE and TINT")
{
    const auto in = tone (220, 8);
    const double plain = decibels (rms (play (haloed (0), in).left, 48000 * 3));
    for (float glow : { 0.45f, 1.0f })
        for (float diffuse : { 0.0f, 0.5f, 1.0f })
            for (float tint : { -1.0f, 0.0f, 1.0f })
            {
                CAPTURE (glow); CAPTURE (diffuse); CAPTURE (tint);
                CHECK (std::abs (decibels (rms (play (haloed (glow, diffuse, 2000, tint), in).left, 48000 * 3)) - plain) < 3.0);
            }
}

TEST_CASE ("TINT makes the halo darker or brighter")
{
    const auto in = tone (220, 6);
    const auto balance = [&] (float tint) {
        const auto out = play (haloed (1, 0, 1000, tint), in).left;
        return decibels (levelAt (out, 1320)) - decibels (levelAt (out, 220));
    };
    CHECK (balance (1) > balance (0) + 6.0);
    CHECK (balance (-1) < balance (0) - 6.0);
}

TEST_CASE ("the halo is wide, but low notes stay in the middle and mono loses little")
{
    const auto low = play (haloed (1, 0.5f), sine (80, 6));
    const auto high = play (haloed (1, 0.5f), tone (600, 6));
    const auto side = [] (const Stereo& s) {
        Mono d (s.left.size()), m (s.left.size());
        for (std::size_t i = 0; i < d.size(); ++i) { d[i] = 0.5f * (s.left[i] - s.right[i]); m[i] = 0.5f * (s.left[i] + s.right[i]); }
        return decibels (rms (d, 96000)) - decibels (rms (m, 96000));
    };
    CHECK (side (low) < -30.0);
    CHECK (side (high) > -12.0);
    CHECK (side (high) < -3.0);
}

TEST_CASE ("HALO keeps its pitch, level and time at other sample rates")
{
    for (double sampleRate : { 44100.0, 96000.0, 192000.0 })
    {
        const auto in = sine (440, 5, sampleRate);
        const auto out = play (haloed(), in, 512, {}, sampleRate).left;
        CAPTURE (sampleRate);
        CHECK (levelAt (out, 440, sampleRate) == doctest::Approx (0.5).epsilon (0.25));
    }
}

TEST_CASE ("turning HALO on and off does not click")
{
    const auto in = sine (220, 6);
    auto p = haloed (1, 0.3f);
    const auto out = play (p, in, 512, [&] (GrainEngine& e, std::size_t at) {
        p.algorithm = (at / 48000) % 2 ? Algorithm::halo : Algorithm::off;
        e.setParams (p);
    });
    CHECK (largestStep (out.left) < 0.05f);
}

TEST_CASE ("HALO recovers from invalid input, and its tail is reported")
{
    auto p = haloed (1, 0.5f, 3000);
    p.memory = 0.5f;
    GrainEngine e;
    e.prepare ({});
    e.setParams (p);
    const double tail = e.tailSeconds();
    auto in = tone (220, 4);
    in[48000] = std::numeric_limits<float>::quiet_NaN();
    in[48001] = std::numeric_limits<float>::infinity();
    in.resize (in.size() + static_cast<std::size_t> ((tail + 1.0) * rate));
    const auto out = play (p, in).left;
    CHECK (std::all_of (out.begin(), out.end(), [] (float v) { return std::isfinite (v); }));
    CHECK (peak (Mono (out.end() - 48000, out.end())) < 0.001f);
}

TEST_CASE ("HALO also starts when it is switched on in the middle of a buffer grid")
{
    const auto in = sine (220, 5);
    for (int block : { 100, 441 })
    {
        auto p = haloed (1, 0.2f);
        p.density = 8;
        const auto out = play (p, in, block, [&] (GrainEngine& e, std::size_t at) {
            p.algorithm = at >= static_cast<std::size_t> (3 * block) ? Algorithm::halo : Algorithm::off;
            e.setParams (p);
        });
        CAPTURE (block);
        CHECK (rms (out.left, 48000 * 3) > 0.2);
    }
}

TEST_CASE ("no held note is lost or swells up where the halo meets the grains")
{
    // With the phases left to chance, some of these notes lost 6 dB.
    for (int semitone = 0; semitone < 12; ++semitone)
    {
        const auto in = tone (110.0 * std::exp2 (semitone / 12.0), 5);
        const double plain = decibels (rms (in, 48000 * 3));
        CAPTURE (semitone);
        CHECK (std::abs (decibels (rms (play (haloed (0.45f), in).left, 48000 * 3)) - plain) < 1.5);
    }
}
