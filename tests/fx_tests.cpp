#include "TestSupport.h"

#include <doctest.h>

#include <limits>

using namespace nebula;

namespace
{
constexpr double rate = 48000.0;

// Every effect off, with knobs and LFOs where they would be heard.
EngineParams withSilentFx (EngineParams p)
{
    p.sift = { .amount = 1.0f, .tilt = -1.0f, .size = 4096 };
    p.smear = { .amount = 1.0f, .lengthMs = 4000.0f };
    p.comb = { .hz = 440.0f, .ringMs = 8000.0f, .amount = 1.0f };
    p.sink = { .semitones = 12.0f, .tailMs = 20000.0f };
    p.recast = { .matter = Matter::organ, .notes = 8, .bright = 1.0f };
    p.aurora = { .width = 1.0f, .rate = 1.0f };
    for (std::size_t t = static_cast<std::size_t> (ModTarget::siftAmount); t < numModTargets; ++t)
        p.lfos[1].amounts[t] = 1.0f;
    p.lfos[1].rateHz = 3.0f;
    p.lfos[1].depth = 1.0f;
    return p;
}

struct Watched
{
    VisualFeed feed;
    GrainEngine engine;

    explicit Watched (const EngineParams& params, const Transport& transport = {})
    {
        engine.setVisualFeed (&feed);
        engine.setParams (params);
        engine.prepare ({ .sampleRate = rate });
        engine.setTransport (transport);
        feed.openFx();
    }
    FxNow after (const test::Mono& x)
    {
        test::renderLate (engine, x, x, 256);
        return feed.fx();
    }
};
}

TEST_CASE ("effects that are off leave the sound bit-identical, whatever their knobs and LFOs do")
{
    const auto x = test::tone (196.0, 1.5);
    for (const bool sync : { false, true })
        for (const float pitch : { 0.0f, 3.0f })
        {
            const EngineParams plain { .sizeMs = 90, .positionMs = 250, .pitchSemitones = pitch, .texture = 0.4f, .mix = 0.8f, .sync = sync, .memory = 0.5f };
            GrainEngine without, with;
            without.setParams (plain);
            with.setParams (withSilentFx (plain));
            without.prepare ({ .sampleRate = rate });
            with.prepare ({ .sampleRate = rate });
            const auto a = test::renderLate (without, x, x, 256), b = test::renderLate (with, x, x, 256);
            CHECK (a.left == b.left);
            CHECK (a.right == b.right);
            CHECK (without.tailSeconds() == with.tailSeconds());
        }
}

TEST_CASE ("LFOs move the knobs of the effects, lengths and FREQ in octaves and the others by their share")
{
    EngineParams p;
    p.sift = { .on = true, .amount = 0.5f, .tilt = 0.0f };
    p.smear = { .on = true, .amount = 0.2f, .lengthMs = 500.0f };
    p.comb = { .on = true, .hz = 100.0f, .ringMs = 1000.0f, .amount = 0.9f };
    p.sink = { .on = true, .semitones = 3.0f, .tailMs = 1000.0f };
    p.lfos[0] = { .shape = LfoShape::square, .rateHz = 0.01f, .depth = 1.0f };   // stays at the top
    const auto move = [&] (ModTarget t, float amount) { p.lfos[0].amounts[static_cast<std::size_t> (t)] = amount; };
    move (ModTarget::siftAmount, 0.25f);
    move (ModTarget::siftTilt, -0.5f);
    move (ModTarget::smearAmount, 0.3f);
    move (ModTarget::smearLength, 0.5f);
    move (ModTarget::combFreq, 1.0f);
    move (ModTarget::combRing, -0.5f);
    move (ModTarget::combAmount, 0.5f);
    move (ModTarget::sinkDepth, 0.25f);
    move (ModTarget::sinkTail, 0.5f);
    p.recast = { .on = true, .amount = 0.2f, .notes = 3, .bright = 0.5f };
    p.aurora = { .on = true, .width = 0.5f, .rate = 0.5f };
    move (ModTarget::recastAmount, 0.5f);
    move (ModTarget::recastNotes, 0.4f);   // 2.8 notes
    move (ModTarget::recastBright, -0.25f);
    move (ModTarget::auroraWidth, 0.25f);
    move (ModTarget::auroraRate, -0.25f);
    const auto now = Watched { p }.after (test::tone (220.0, 0.2));
    CHECK (now.recastAmount == doctest::Approx (0.7f));
    CHECK (now.recastNotes == 6.0f);
    CHECK (now.recastBright == doctest::Approx (0.25f));
    CHECK (now.auroraWidth == doctest::Approx (0.75f));
    CHECK (now.auroraRate == doctest::Approx (0.25f));
    CHECK (now.siftAmount == doctest::Approx (0.75f));
    CHECK (now.siftTilt == doctest::Approx (-0.5f));
    CHECK (now.smearAmount == doctest::Approx (0.5f));
    CHECK (now.smearSeconds == doctest::Approx (1.0f));
    CHECK (now.combHz == doctest::Approx (400.0f));
    CHECK (now.combSeconds == doctest::Approx (0.5f));
    CHECK (now.combAmount == doctest::Approx (1.0f));   // no further
    CHECK (now.sinkSemitones == doctest::Approx (6.0f));
    CHECK (now.sinkSeconds == doctest::Approx (2.0f));
}

TEST_CASE ("in SYNC the lengths of the effects are notes, and an LFO moves them by whole octaves")
{
    EngineParams p { .sync = true };
    p.smear = { .on = true, .lengthNote = { .quarters = 2.0 } };
    p.comb = { .on = true, .ringNote = { .quarters = 1.0 } };
    p.sink = { .on = true, .tailNote = { .bars = 2.0 } };
    p.lfos[0] = { .shape = LfoShape::square, .rateNote = { .bars = 4.0 }, .depth = 1.0f };
    p.lfos[0].amounts[static_cast<std::size_t> (ModTarget::combRing)] = 0.4f;   // 0.8 of an octave
    const auto now = Watched { p, { .bpm = 120.0 } }.after (test::tone (220.0, 0.2));
    CHECK (now.smearSeconds == doctest::Approx (1.0f));
    CHECK (now.combSeconds == doctest::Approx (1.0f));
    CHECK (now.sinkSeconds == doctest::Approx (4.0f));
}

TEST_CASE ("CYCLE follows the song in bars, in FREE too")
{
    for (const bool sync : { false, true })
    {
        EngineParams p { .sync = sync };
        p.sink = { .on = true, .cycle = { .bars = 4.0 } };
        Watched w { p, { .bpm = 120.0, .quartersPerBar = 3.0, .playing = true, .position = 15.0, .barStart = 15.0 } };
        const auto now = w.after (test::Mono (24000, 0.0f));   // 0.5 s is one quarter note
        CHECK (now.sinkCycle == doctest::Approx (4.0f / 12.0f).epsilon (0.002));
    }
}

TEST_CASE ("bad values of the effects are harmless")
{
    const float bad = std::numeric_limits<float>::quiet_NaN();
    EngineParams p;
    p.sift = { .on = true, .amount = bad, .tilt = 50.0f, .size = 777 };
    p.smear = { .on = true, .amount = -3.0f, .lengthMs = bad };
    p.comb = { .on = true, .hz = 1.0e9f, .ringMs = -1.0f, .amount = bad };
    p.sink = { .on = true, .cycle = { .bars = 0.0 }, .semitones = bad, .tailMs = 1.0e12f };
    GrainEngine engine;
    engine.setParams (p);
    engine.prepare ({ .sampleRate = rate });
    const auto x = test::tone (220.0, 0.5);
    for (const float v : test::renderLate (engine, x, x, 256).left)
        REQUIRE (std::isfinite (v));
}

TEST_CASE ("the picture shows the level of each frequency, also with every effect off")
{
    for (const double hz : { 110.0, 987.0, 7040.0 })
    {
        const auto now = Watched { { .sizeMs = 200, .density = 4, .positionMs = 200, .mix = 1.0f } }.after (test::sine (hz, 1.5));
        const auto loudest = std::max_element (now.levels.begin(), now.levels.end());
        const auto place = static_cast<double> (loudest - now.levels.begin());
        CHECK (std::abs (place - fx::bandOf (hz)) <= 1.0);
        CHECK (*loudest > -12.0f);
        CHECK (*loudest < 3.0f);
        if (hz < 1000.0)
            CHECK (now.levels[static_cast<std::size_t> (fx::bandOf (hz * 2.5))] < *loudest - 30.0f);
    }
    const auto silent = Watched { {} }.after (test::Mono (48000, 0.0f));
    CHECK (*std::max_element (silent.levels.begin(), silent.levels.end()) <= fx::silence);
}

TEST_CASE ("nothing is measured while the picture is closed, and the sound is the same either way")
{
    const auto x = test::tone (196.0, 1.0);
    Watched open { {} }, closed { {} };
    closed.feed.closeFx();
    const auto a = test::renderLate (open.engine, x, x, 256), b = test::renderLate (closed.engine, x, x, 256);
    CHECK (a.left == b.left);
    CHECK (closed.feed.fx().levels == fx::noBands);
}

TEST_CASE ("MEMORY follows the delay of the effects the same way at every buffer size, also when it changes twice in a row")
{
    const auto x = test::tone (196.0, 0.5);
    const auto late = [&x] (std::size_t block)
    {
        LateGrains grains;
        grains.prepare (rate, 24000);
        test::Mono out (x.size()), right (x.size());
        for (std::size_t at = 0; at < x.size();)
        {
            const int wanted = at < 4800 ? 0 : at < 6400 ? 4608 : 5888;   // the second change comes while the first one still fades
            const auto until = at < 4800 ? std::size_t { 4800 } : at < 6400 ? std::size_t { 6400 } : x.size();
            const auto n = std::min (block, until - at);
            if (! grains.process (x.data() + at, x.data() + at, out.data() + at, right.data() + at, wanted, static_cast<int> (n)))
                std::copy_n (x.data() + at, n, out.data() + at);
            at += n;
        }
        return out;
    };
    const auto whole = late (64);
    for (const std::size_t block : { 1u, 37u, 50u })
        CHECK (late (block) == whole);
    CHECK (whole.back() == x[x.size() - 1 - 5888]);
}

TEST_CASE ("after a change to a lower sample rate, every algorithm and effect plays as in a new engine")
{
    for (const auto algorithm : { Algorithm::off, Algorithm::drift, Algorithm::orbit, Algorithm::halo, Algorithm::tide, Algorithm::afterimage })
    {
        CAPTURE (static_cast<int> (algorithm));
        EngineParams p { .sizeMs = 90, .positionMs = 250, .pitchSemitones = 3.0f, .texture = 0.4f, .mix = 1.0f, .algorithm = algorithm, .memory = 0.5f, .stretch = 0.5f };
        p.recast.on = p.sift.on = p.smear.on = p.aurora.on = p.comb.on = p.sink.on = true;
        p.monoLowHz = 80.0f;
        p.cleanLowHz = 60.0f;
        GrainEngine used, fresh;
        for (auto* engine : { &used, &fresh })
            engine->setParams (p);
        used.prepare ({ .sampleRate = 192000.0 });
        test::renderLate (used, test::tone (196.0, 1.7), test::tone (247.0, 1.7), 256);
        for (auto* engine : { &used, &fresh })
            engine->prepare ({ .sampleRate = 44100.0 });
        const auto left = test::tone (196.0, 2.0), right = test::tone (247.0, 2.0);
        const auto a = test::renderLate (used, left, right, 256), b = test::renderLate (fresh, left, right, 256);
        CHECK ((a.left == b.left && a.right == b.right));
    }
}
