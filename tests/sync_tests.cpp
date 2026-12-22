#include "TestSupport.h"

#include <doctest.h>

#include <limits>
#include <string>

using namespace nebula;
using namespace test;

namespace
{
constexpr double rate = 48000.0;

NoteLength note (const std::string& name)
{
    for (const auto& d : noteDivisions)
        if (name == d.name) return d.length;
    FAIL ("no such note: " << name);
    return {};
}

EngineParams synced (const char* size, const char* density, const char* position = nullptr)
{
    EngineParams p;
    p.sync = true;
    p.sizeNote = note (size);
    p.densityNote = note (density);
    p.positionNote = position != nullptr ? note (position) : NoteLength {};
    return p;
}

GrainEngine makeEngine (const EngineParams& p, EngineConfig c = {})
{
    GrainEngine e;
    e.prepare (c);
    e.setParams (p);
    e.reset();
    return e;
}

// Plays the song from a position at a constant tempo.
BlockHook play (double bpm, double from = 0.0, double quartersPerBar = 4.0)
{
    return [=] (GrainEngine& e, std::size_t pos) {
        const double now = from + static_cast<double> (pos) * bpm / 60.0 / rate;
        e.setTransport ({ .bpm = bpm, .quartersPerBar = quartersPerBar, .playing = true, .position = now,
                          .barStart = std::floor (now / quartersPerBar) * quartersPerBar });
    };
}

// Samples where sound starts after silence. The input must be constant and grains must not overlap.
std::vector<int> starts (const Mono& x)
{
    std::vector<int> found;
    for (std::size_t i = 1; i < x.size(); ++i)
        if (x[i] != 0.0f && x[i - 1] == 0.0f)
            found.push_back (static_cast<int> (i) - 1); // a window is zero on its first sample
    return found;
}

Mono constant (double seconds) { return Mono (static_cast<std::size_t> (seconds * rate), 0.5f); }

void checkNear (const std::vector<int>& actual, const std::vector<double>& expected, int tolerance = 1)
{
    REQUIRE (actual.size() == expected.size());
    for (std::size_t i = 0; i < actual.size(); ++i)
    {
        CAPTURE (i);
        CHECK (std::abs (actual[i] - expected[i]) <= tolerance);
    }
}

std::vector<double> every (double step, double first, double end)
{
    std::vector<double> v;
    for (int i = 0; first + i * step < end - 2; ++i) v.push_back (first + i * step);
    return v;
}
}

TEST_CASE ("SYNC starts grains on the song's grid")
{
    const auto in = constant (4);
    struct Row { const char* density; double quarters; };
    for (auto [density, quarters] : { Row { "1/8", 0.5 }, Row { "1/8T", 1.0 / 3 }, Row { "1/8D", 0.75 }, Row { "1/4", 1.0 }, Row { "1 BAR", 4.0 } })
        for (double bpm : { 97.3, 120.0, 174.0 })
        {
            CAPTURE (density);
            CAPTURE (bpm);
            auto e = makeEngine (synced ("1/64", density));
            const auto out = render (e, in, in, 512, play (bpm));
            checkNear (starts (out.left), every (quarters * 60 / bpm * rate, 0, static_cast<double> (in.size())));
        }
}

TEST_CASE ("SYNC waits for the next grid line when playback starts between two")
{
    const auto in = constant (2);
    auto e = makeEngine (synced ("1/64", "1/4"));
    const auto out = render (e, in, in, 512, play (120, 5.25));
    checkNear (starts (out.left), every (24000, 18000, 96000));
}

TEST_CASE ("TEXTURE does not move grains off the grid")
{
    const auto in = constant (6);
    auto p = synced ("1/64", "1/8");
    p.texture = 1.0f;
    auto e = makeEngine (p);
    // Grains can read up to four steps back, so the first second can be silent.
    const auto found = starts (render (e, in, in, 512, play (120)).left);
    REQUIRE (found.size() >= 10);
    for (int s : found)
        if (s > 48000) CHECK (std::abs (s - 12000 * std::lround (s / 12000.0)) <= 1);
}

TEST_CASE ("grains stay on the grid when the song loops")
{
    // Buffers do not line up with the loop, so the song jumps in the middle of a buffer.
    const auto in = constant (6);
    auto e = makeEngine (synced ("1/64", "1/2"));
    double length = 0.0;
    bool reported = true;
    const auto hook = [&] (GrainEngine& engine, std::size_t pos) {
        engine.setTransport ({ .bpm = 120, .playing = true, .position = std::fmod (static_cast<double> (pos) / 24000.0, length),
                               .looping = reported, .loopStart = 0.0, .loopEnd = length });
    };
    SUBCASE ("three beats, with a grain every two")
    {
        length = 3.0;
        checkNear (starts (render (e, in, in, 700, hook).left), { 0, 48000, 72000, 120000, 144000, 192000, 216000, 264000 });
    }
    SUBCASE ("four beats")
    {
        length = 4.0;
        checkNear (starts (render (e, in, in, 700, hook).left), every (48000, 0, 288000));
    }
    SUBCASE ("four beats, from a host that does not report its loop")
    {
        length = 4.0;
        reported = false;
        checkNear (starts (render (e, in, in, 700, hook).left), every (48000, 0, 288000));
    }
}

TEST_CASE ("grains follow a tempo change and never repeat or skip a line")
{
    // The host reports a rising tempo and rounds its position to 1/960 of a quarter note.
    for (int block : { 64, 441, 2048 })
    {
        CAPTURE (block);
        const auto in = constant (9.9);
        double beat = 0.0;
        std::vector<double> truth (in.size());
        const auto tempoAt = [] (double seconds) { return 90.0 + 9.0 * seconds; };
        for (std::size_t i = 0; i < truth.size(); ++i)
        {
            truth[i] = beat;
            beat += tempoAt (static_cast<double> (i) / rate) / 60.0 / rate;
        }
        auto e = makeEngine (synced ("1/64", "1/8"));
        const auto out = render (e, in, in, block, [&] (GrainEngine& engine, std::size_t pos) {
            engine.setTransport ({ .bpm = tempoAt (static_cast<double> (pos) / rate), .playing = true,
                                   .position = std::round (truth[pos] * 960.0) / 960.0 });
        });
        const auto found = starts (out.left);
        REQUIRE (found.size() == static_cast<std::size_t> (std::floor (beat / 0.5)) + 1);
        for (std::size_t i = 0; i < found.size(); ++i)
        {
            const double errorMs = (truth[static_cast<std::size_t> (found[i])] - 0.5 * static_cast<double> (i)) * 60000.0 / 135.0;
            CHECK (std::abs (errorMs) < 3.0);
        }
    }
}

TEST_CASE ("SYNC keeps going at the last tempo when the song is stopped")
{
    const auto in = constant (4);
    auto e = makeEngine (synced ("1/64", "1/4"));
    const auto out = render (e, in, in, 480, [] (GrainEngine& engine, std::size_t pos) {
        const bool playing = pos < 48000;
        engine.setTransport ({ .bpm = 150, .playing = playing, .position = playing ? static_cast<double> (pos) * 150 / 60 / rate : 2.5 });
    });
    checkNear (starts (out.left), every (19200, 0, static_cast<double> (in.size())));
}

TEST_CASE ("SYNC works before the host has sent any tempo")
{
    const auto in = constant (2);
    auto e = makeEngine (synced ("1/64", "1/4"));
    checkNear (starts (render (e, in, in, 512).left), every (24000, 0, 96000)); // 120 BPM
}

TEST_CASE ("bars follow the time signature")
{
    const auto in = constant (8);
    SUBCASE ("7/8 throughout")
    {
        auto e = makeEngine (synced ("1/64", "1 BAR"));
        checkNear (starts (render (e, in, in, 512, play (120, 0, 3.5)).left), every (84000, 0, static_cast<double> (in.size())));
    }
    SUBCASE ("4/4 after one bar of 7/8")
    {
        auto e = makeEngine (synced ("1/64", "1 BAR"));
        const auto out = render (e, in, in, 480, [] (GrainEngine& engine, std::size_t pos) {
            const double now = static_cast<double> (pos) / 24000.0;
            const bool odd = now < 3.5;
            engine.setTransport ({ .bpm = 120, .quartersPerBar = odd ? 3.5 : 4.0, .playing = true, .position = now,
                                   .barStart = odd ? 0.0 : 3.5 + 4.0 * std::floor ((now - 3.5) / 4.0) });
        });
        checkNear (starts (out.left), { 0, 84000, 180000, 276000, 372000 });
    }
}

TEST_CASE ("SIZE and POSITION follow the tempo")
{
    // Half-overlapping windows sum to a constant, so the output is the input delayed by POSITION.
    for (double bpm : { 80.0, 125.0 })
    {
        CAPTURE (bpm);
        const auto l = tone (110, 5), r = tone (165, 5);
        auto e = makeEngine (synced ("1/8", "1/16", "1/4"));
        const auto out = render (e, l, r, 512, play (bpm));
        const auto delay = static_cast<std::size_t> (std::lround (60 / bpm * rate));
        float worst = 0.0f;
        for (std::size_t i = delay + 48000; i < l.size(); ++i)
            worst = std::max ({ worst, std::abs (out.left[i] - l[i - delay]), std::abs (out.right[i] - r[i - delay]) });
        CHECK (worst < 0.001f);
        CHECK (e.effectivePositionMs() == doctest::Approx (60000 / bpm).epsilon (0.001));
    }
}

TEST_CASE ("PITCH does not make synced grains late")
{
    const auto in = sine (400, 6);
    auto p = synced ("1/16", "1/4", "1/2");
    p.pitchSemitones = 3.0f;
    auto e = makeEngine (p);
    const auto out = render (e, in, in, 512, play (120)).left;
    // The middle of each pulse, from its energy, against the middle of the grain that made it.
    for (int beat = 3; beat < 11; ++beat)
    {
        CAPTURE (beat);
        double energy = 0.0, moment = 0.0;
        for (int i = -6000; i < 12000; ++i)
        {
            const double v = out[static_cast<std::size_t> (beat * 24000 + i)];
            energy += v * v;
            moment += v * v * i;
        }
        REQUIRE (energy > 1.0);
        CHECK (std::abs (moment / energy - 3000) < 0.008 * rate);
    }
}

TEST_CASE ("SYNC is bit-identical at every buffer size")
{
    auto p = synced ("1/8", "1/16T", "1/4");
    p.texture = 0.6f;
    p.mix = 0.8f;
    const auto l = tone (110, 3), r = tone (165, 3);
    auto a = makeEngine (p);
    const auto reference = render (a, l, r, 480, play (133.7, 7.1));
    REQUIRE (rms (reference.left) > 0.01);
    for (int block : { 1, 32, 65, 333, 4096 })
    {
        CAPTURE (block);
        auto b = makeEngine (p);
        const auto out = render (b, l, r, block, play (133.7, 7.1));
        CHECK (out.left == reference.left);
        CHECK (out.right == reference.right);
    }
}

TEST_CASE ("the song position changes nothing in FREE")
{
    const EngineParams p { .sizeMs = 90, .density = 6, .texture = 0.5f };
    const auto in = tone (110, 2);
    auto a = makeEngine (p), b = makeEngine (p);
    CHECK (render (a, in, in, 512).left == render (b, in, in, 512, play (91, 3.3)).left);
}

TEST_CASE ("lengths too long for the buffer are halved until they fit")
{
    // At 20 BPM four bars last 48 s, longer than the buffer. Two bars fit.
    const auto in = tone (110, 40);
    auto e = makeEngine (synced ("4 BARS", "1 BAR", "4 BARS"));
    const auto out = render (e, in, in, 512, play (20));
    CHECK (e.effectivePositionMs() == doctest::Approx (24000));
    CHECK (e.effectiveSizeMs() == doctest::Approx (12000));
    CHECK (rms (out.left, 36 * 48000) > 0.01);
}

TEST_CASE ("long grains at a fast rate leave no gaps")
{
    // 4 BARS at 1/64 would need 256 grains at once.
    const auto in = tone (110, 24);
    auto e = makeEngine (synced ("4 BARS", "1/64"));
    int most = 0;
    const auto out = render (e, in, in, 512, [&, hook = play (120)] (GrainEngine& engine, std::size_t pos) {
        hook (engine, pos);
        most = std::max (most, engine.activeGrains());
    });
    CHECK (most <= 65);
    CHECK (most >= 32);
    for (std::size_t from = 10 * 48000; from + 24000 < in.size(); from += 24000)
    {
        const auto at = static_cast<std::ptrdiff_t> (from);
        CHECK (rms (Mono (out.left.begin() + at, out.left.begin() + at + 24000)) > 0.3 * rms (in));
    }
}

TEST_CASE ("a frozen sound repeats exactly on the grid")
{
    auto p = synced ("1/16", "1/8");
    const auto in = tone (110, 6);
    auto e = makeEngine (p);
    const auto out = render (e, in, in, 480, [&, hook = play (120)] (GrainEngine& engine, std::size_t pos) {
        p.freeze = pos >= 96000;
        engine.setParams (p);
        hook (engine, pos);
    }).left;
    REQUIRE (rms (out, 120000) > 0.01);
    float worst = 0.0f;
    for (std::size_t i = 120000; i + 12000 < out.size(); ++i)
        worst = std::max (worst, std::abs (out[i] - out[i + 12000]));
    CHECK (worst < 1.0e-6f);
}

TEST_CASE ("no clicks when SYNC, the notes and the song position change")
{
    const auto in = sine (110, 8);
    auto p = synced ("1/8", "1/16", "1/8");
    auto e = makeEngine (p);
    const char* names[] { "1/32", "1/4", "1/8T", "1 BAR", "1/16D" };
    const auto out = render (e, in, in, 512, [&] (GrainEngine& engine, std::size_t pos) {
        const auto step = pos / 9000;
        p.sync = step % 3 != 0;
        p.sizeNote = note (names[step % 5]);
        p.densityNote = note (names[(step + 2) % 5]);
        p.positionNote = note (names[(step + 3) % 5]);
        engine.setParams (p);
        engine.setTransport ({ .bpm = 100.0 + 13.0 * static_cast<double> (step % 4), .playing = step % 5 != 0,
                               .position = static_cast<double> ((pos * 7) % 100000) / 24000.0 });
    });
    CHECK (rms (out.left) > 0.01);
    CHECK (largestStep (out.left) < 0.05f);
}

TEST_CASE ("bad values from the host are ignored")
{
    const double nan = std::numeric_limits<double>::quiet_NaN(), inf = std::numeric_limits<double>::infinity();
    const auto in = tone (110, 1);
    for (double bad : { nan, inf, -inf, 0.0, -5.0, 1.0e300 })
    {
        CAPTURE (bad);
        auto e = makeEngine (synced ("1/8", "1/16", "1/8"));
        const auto out = render (e, in, in, 512, [&] (GrainEngine& engine, std::size_t) {
            engine.setTransport ({ .bpm = bad, .quartersPerBar = bad, .playing = true, .position = bad, .barStart = bad });
        });
        for (float v : out.left) REQUIRE (std::isfinite (v));
    }
}
