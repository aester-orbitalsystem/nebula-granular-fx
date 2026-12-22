#include "TestSupport.h"

#include <doctest.h>

#include <limits>

using namespace nebula;
using namespace test;

namespace
{
constexpr double rate = 48000.0;

EngineParams tidal (float flowMs = 250.0f, float swell = 0.0f, float rateHz = 0.15f, float waves = 1.0f)
{
    EngineParams p;
    p.density = 8;
    p.algorithm = Algorithm::tide;
    p.tide = { .flowMs = flowMs, .rateHz = rateHz, .swell = swell, .waves = waves };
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

BlockHook songAt (double bpm)
{
    return [bpm] (GrainEngine& e, std::size_t at) { e.setTransport ({ .bpm = bpm, .playing = true, .position = static_cast<double> (at) * bpm / 60.0 / rate }); };
}

double decibels (double level) { return 20.0 * std::log10 (level + 1.0e-12); }

Mono part (const Mono& x, double from, double seconds)
{
    const auto start = x.begin() + static_cast<std::ptrdiff_t> (from * rate);
    return { start, start + static_cast<std::ptrdiff_t> (seconds * rate) };
}

// A short soft note of one frequency.
void addNote (Mono& x, double hz, double at, double seconds = 0.1)
{
    const auto n = static_cast<std::size_t> (seconds * rate), from = static_cast<std::size_t> (at * rate);
    for (std::size_t i = 0; i < n && from + i < x.size(); ++i)
    {
        const double t = static_cast<double> (i) / rate;
        x[from + i] += static_cast<float> (0.3 * std::sin (2.0 * std::numbers::pi * hz * t) * std::pow (std::sin (std::numbers::pi * t / seconds), 2.0));
    }
}

// The middle of a sound in time, in seconds.
double middle (const Mono& x)
{
    double sum = 0.0, weighted = 0.0;
    for (std::size_t i = 0; i < x.size(); ++i)
    {
        const double e = static_cast<double> (x[i]) * x[i];
        sum += e;
        weighted += e * static_cast<double> (i) / rate;
    }
    return weighted / sum;
}
}

TEST_CASE ("with FLOW and SWELL at 0, TIDE changes nothing")
{
    const auto in = tone (220, 3);
    auto p = tidal (0, 0);
    p.memory = 0.4f;
    const auto with = play (p, in);
    p.algorithm = Algorithm::off;
    CHECK (with.left == play (p, in).left);
}

TEST_CASE ("a held note keeps its pitch and its level while the waves move it")
{
    for (double hz : { 110.0, 445.0, 1760.0 })
        for (float flowMs : { 250.0f, 1500.0f })
        {
            const auto out = part (play (tidal (flowMs, 0, 0.4f, 2), sine (hz, 9)).left, 3, 5);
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
            CAPTURE (hz); CAPTURE (flowMs);
            CHECK (high - low < 1.0);
            CHECK (std::abs (1200.0 * std::log2 (crossings / 5.0 / hz)) < 2.0);
        }
}

TEST_CASE ("without FLOW the grains come out at the same moment as without TIDE")
{
    Mono in (3 * 48000);
    addNote (in, 440, 1.0);
    auto p = tidal (0, 0.001f);
    p.sizeMs = 40;
    const double with = middle (play (p, in).left);
    p.algorithm = Algorithm::off;
    CHECK (with == doctest::Approx (middle (play (p, in).left)).epsilon (0.003));
}

TEST_CASE ("every region falls behind by what the wave asks for, from the lows to the highs")
{
    // The wave stands almost still. In SYNC the song's position sets where it is.
    auto p = tidal (0, 0);
    p.sync = true;
    p.sizeNote = p.densityNote = { .quarters = 1.0 / 16 };
    p.tide.flowNote = { .quarters = 1.0 };     // half a second
    p.tide.rateNote = { .quarters = 1.0e4 };
    p.tide.waves = 0.5f;
    const auto lateness = [&] (double hz, double cycles)
    {
        Mono in (4 * 48000);
        addNote (in, hz, 1.0);
        const auto at = [&] (GrainEngine& e, std::size_t n) { e.setTransport ({ .bpm = 120, .playing = true, .position = 1.0e4 * cycles + static_cast<double> (n) * 2.0 / rate }); };
        auto q = p;
        const double with = middle (play (q, in, 512, at).left);
        q.algorithm = Algorithm::off;
        return with - middle (play (q, in, 512, at).left);
    };
    // With half a wave, the lows are between two waves when the highs are at the crest.
    CHECK (lateness (60, 0.0) == doctest::Approx (0.0).epsilon (0.03).scale (1));
    CHECK (lateness (849, 0.0) == doctest::Approx (0.25).epsilon (0.03).scale (1));
    CHECK (lateness (11000, 0.0) == doctest::Approx (0.5).epsilon (0.03).scale (1));
    // A quarter of a cycle later the crest has not reached the highs of a full wave, but the lows have risen.
    CHECK (lateness (60, 0.25) == doctest::Approx (0.25).epsilon (0.03).scale (1));
    CHECK (lateness (849, 0.25) == doctest::Approx (0.0).epsilon (0.03).scale (1));
}

TEST_CASE ("SWELL raises the region at the crest, and the whole keeps its level")
{
    auto chord = sine (120, 12, rate, 0.15f);
    const auto high = sine (3000, 12, rate, 0.15f);
    for (std::size_t i = 0; i < chord.size(); ++i) chord[i] += high[i];
    const auto out = play (tidal (0, 1, 0.25f, 0.5f), chord).left;
    double most = -1.0e9, least = 1.0e9, loudest = -1.0e9, softest = 1.0e9;
    for (double at = 3; at < 11; at += 0.25)
    {
        const auto x = part (out, at, 0.25);
        const auto level = [&] (double hz) {
            double re = 0, im = 0;
            for (std::size_t i = 0; i < x.size(); ++i) { const double a = 2 * std::numbers::pi * hz * static_cast<double> (i) / rate; re += x[i] * std::cos (a); im += x[i] * std::sin (a); }
            return decibels (std::hypot (re, im));
        };
        const double tilt = level (3000) - level (120);
        most = std::max (most, tilt);
        least = std::min (least, tilt);
        loudest = std::max (loudest, decibels (rms (x)));
        softest = std::min (softest, decibels (rms (x)));
    }
    CHECK (most > 10.0);
    CHECK (least < -10.0);
    CHECK (loudest - softest < 1.5);
}

TEST_CASE ("in SYNC the waves are at the same place at the same moment of the song")
{
    auto p = tidal (0, 1);
    p.sync = true;
    p.tide.flowNote = { .quarters = 0.5 };
    p.tide.rateNote = { .bars = 1 };
    auto in = sine (120, 13, rate, 0.15f);
    const auto high = sine (3000, 13, rate, 0.15f);
    for (std::size_t i = 0; i < in.size(); ++i) in[i] += high[i];
    const auto out = play (p, in, 512, songAt (120)).left;   // a bar takes two seconds
    const auto brightness = [&] (double at) { const auto x = part (out, at, 0.2); return decibels (largestStep (x) / rms (x)); };
    CHECK (std::abs (brightness (4.0) - brightness (5.0)) > 2.5);
    for (double at : { 4.0, 4.5, 5.0, 5.5 })
    {
        CAPTURE (at);
        CHECK (std::abs (brightness (at) - brightness (at + 4)) < 1.5);
    }
}

TEST_CASE ("in SYNC the grains stay on the grid, also what MEMORY returns")
{
    Mono in (4 * 48000);
    addNote (in, 440, 1.0, 0.05);
    auto p = tidal (0, 0.001f);
    p.sync = true;
    p.sizeNote = { .quarters = 0.0625 };   // no overlap, so a late grain is heard
    p.densityNote = { .quarters = 1.0 };
    p.positionNote = { .quarters = 1.0 };
    p.memory = 1;
    p.tide.flowNote = {};
    const auto echo = [&] (double from) { return middle (part (play (p, in, 512, songAt (120)).left, from, 0.3)); };
    const double first = echo (1.45), second = echo (1.95);
    p.algorithm = Algorithm::off;
    CHECK (first == doctest::Approx (echo (1.45)).epsilon (0.005).scale (1));
    CHECK (second == doctest::Approx (echo (1.95)).epsilon (0.01).scale (1));
}

TEST_CASE ("TIDE does not depend on the host's buffer size")
{
    const auto in = tone (150, 4);
    auto p = tidal (600, 0.7f, 0.5f, 2);
    p.texture = 0.5f;
    p.memory = 0.5f;
    p.lfos = { { { .target = ModTarget::flow, .rateHz = 1, .depth = 0.8f }, { .target = ModTarget::waves, .rateHz = 0.7f, .depth = 0.5f } } };
    const auto reference = play (p, in, 512);
    for (int block : { 1, 37, 4096 })
        CHECK (play (p, in, block).left == reference.left);
}

TEST_CASE ("in SYNC, TIDE can start at any moment and the buffer size does not matter")
{
    const auto in = tone (150, 0.7);
    auto p = tidal (100, 0.7f, 0.5f, 2);
    p.sync = true;
    p.sizeNote = { .quarters = 0.0625 };   // no overlap, so a late grain is heard
    p.densityNote = { .quarters = 0.0625 };
    p.positionNote = { .quarters = 0.5 };
    for (std::size_t start = 9600; start < 9600 + 1536; start += 256)
    {
        CAPTURE (start);
        const auto played = [&] (int block)
        {
            const auto song = songAt (120);
            auto off = p;
            off.algorithm = Algorithm::off;
            return play (off, in, block, [&, now = p] (GrainEngine& e, std::size_t at) mutable
            {
                song (e, at);
                now.algorithm = at < start ? Algorithm::off : Algorithm::tide;
                e.setParams (now);
            }).left;
        };
        CHECK (played (64) == played (16));
    }
}

TEST_CASE ("ORBIT can turn into TIDE while MEMORY records, and the buffer size does not matter")
{
    const auto in = tone (150, 2);
    auto p = tidal (250, 0.7f, 0.5f, 2);
    p.memory = 0.8f;
    p.algorithm = Algorithm::orbit;
    const auto played = [&] (int block)
    {
        return play (p, in, block, [now = p] (GrainEngine& e, std::size_t at) mutable
        {
            now.algorithm = at < 48000 ? Algorithm::orbit : Algorithm::tide;
            e.setParams (now);
        }).left;
    };
    const auto reference = played (1000);
    CHECK (played (8) == reference);
    CHECK (played (40) == reference);
}

TEST_CASE ("the level stays within 3 dB over FLOW, SWELL and WAVES")
{
    const auto in = tone (220, 10);
    const double plain = decibels (rms (play (tidal (0, 0), in).left, 48000 * 3));
    for (float flowMs : { 0.0f, 250.0f, 2000.0f })
        for (float swell : { 0.0f, 0.5f, 1.0f })
            for (float waves : { 0.5f, 4.0f })
            {
                CAPTURE (flowMs); CAPTURE (swell); CAPTURE (waves);
                CHECK (std::abs (decibels (rms (play (tidal (flowMs, swell, 0.3f, waves), in).left, 48000 * 3)) - plain) < 3.0);
            }
}

TEST_CASE ("TIDE keeps the sides apart")
{
    GrainEngine e;
    e.prepare ({});
    e.setParams (tidal (500, 1, 0.5f));
    const auto left = tone (220, 5);
    const auto out = render (e, left, Mono (left.size()), 512);
    CHECK (rms (out.left) > 0.05);
    CHECK (peak (out.right) < 1.0e-4f);
}

TEST_CASE ("TIDE keeps pitch and level at other sample rates")
{
    for (double sampleRate : { 44100.0, 96000.0, 192000.0 })
    {
        const auto out = play (tidal(), sine (440, 5, sampleRate), 512, {}, sampleRate).left;
        CAPTURE (sampleRate);
        CHECK (levelAt (out, 440, sampleRate) == doctest::Approx (0.5).epsilon (0.1));
    }
}

TEST_CASE ("turning TIDE on and off does not click")
{
    const auto in = sine (220, 6);
    auto p = tidal (400, 0.5f);
    const auto out = play (p, in, 512, [&] (GrainEngine& e, std::size_t at) {
        p.algorithm = (at / 48000) % 2 ? Algorithm::tide : Algorithm::off;
        e.setParams (p);
    });
    CHECK (largestStep (out.left) < 0.05f);
}

TEST_CASE ("TIDE recovers from invalid input, ends in silence, and its tail is reported")
{
    auto p = tidal (2000, 1);
    p.memory = 0.3f;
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

TEST_CASE ("TIDE also starts when it is switched on in the middle of a buffer grid")
{
    const auto in = sine (220, 5);
    for (int block : { 100, 441 })
    {
        auto p = tidal (400, 0.5f);
        p.density = 8;
        const auto out = play (p, in, block, [&] (GrainEngine& e, std::size_t at) {
            p.algorithm = at >= static_cast<std::size_t> (3 * block) ? Algorithm::tide : Algorithm::off;
            e.setParams (p);
        });
        CAPTURE (block);
        CHECK (rms (out.left, 48000 * 3) > 0.2);
    }
}
