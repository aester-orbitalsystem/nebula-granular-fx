#include "TestSupport.h"

#include <doctest.h>

using namespace nebula;
using namespace test;

namespace
{
constexpr std::size_t second = 48000;

Mono play (const EngineParams& p, const Mono& in, int block = 480, double bpm = 120.0)
{
    GrainEngine e;
    e.setParams (p);
    e.prepare ({});
    return render (e, in, in, block, [&] (GrainEngine& g, std::size_t pos)
    {
        g.setTransport ({ .bpm = bpm, .playing = true, .position = static_cast<double> (pos) / second * bpm / 60.0 });
        g.setParams (p);
    }).left;
}

void connect (LfoParams& lfo, ModTarget target, float amount) { lfo.amounts[static_cast<std::size_t> (target)] = amount; }

const ModTarget newTargets[] { ModTarget::driftRate, ModTarget::orbitRate, ModTarget::tideRate, ModTarget::imageRate,
                               ModTarget::bloom, ModTarget::linger, ModTarget::returns, ModTarget::monoLow };

// Settings where each of the new targets can be heard.
EngineParams settingsFor (ModTarget target, bool sync)
{
    EngineParams p { .sizeMs = 90, .density = 6, .positionMs = 150, .sync = sync, .sizeNote = { .quarters = 0.25 }, .densityNote = { .quarters = 0.125 } };
    p.drift = { .reachMs = 400, .rateHz = 0.7f, .wander = 0.5f, .reachNote = { .quarters = 1.0 }, .rateNote = { .quarters = 2.0 } };
    p.orbit = { .radius = 0.8f, .rateHz = 0.5f, .gapMs = 120, .rateNote = { .quarters = 2.0 }, .gapNote = { .quarters = 0.25 } };
    p.tide = { .flowMs = 200, .rateHz = 0.6f, .flowNote = { .quarters = 0.5 }, .rateNote = { .quarters = 2.0 }, .swell = 0.6f, .waves = 1.5f };
    p.halo = { .glow = 0.7f, .bloomMs = 800, .bloomNote = { .quarters = 2.0 } };
    p.afterimage = { .expose = 0.8f, .rateHz = 1.5f, .lingerMs = 1500, .blur = 0.3f, .rateNote = { .quarters = 1.0 }, .lingerNote = { .quarters = 4.0 } };
    switch (target)
    {
        case ModTarget::driftRate: p.algorithm = Algorithm::drift; break;
        case ModTarget::orbitRate: p.algorithm = Algorithm::orbit; break;
        case ModTarget::tideRate:  p.algorithm = Algorithm::tide; break;
        case ModTarget::imageRate:
        case ModTarget::linger:    p.algorithm = Algorithm::afterimage; break;
        case ModTarget::bloom:     p.algorithm = Algorithm::halo; break;
        case ModTarget::returns:   p.stretch = 0.5f; p.stretchMs = 700; p.stretchNote = { .quarters = 2.0 }; break;
        case ModTarget::monoLow:   p.spread = 1.0f; p.monoLowHz = 100.0f; break;
        default: break;
    }
    p.lfos[0] = { .shape = LfoShape::sine, .rateHz = 0.9f, .rateNote = { .quarters = 6.0 }, .depth = 1.0f };
    return p;
}

double difference (const Mono& a, const Mono& b)
{
    double sum = 0.0;
    for (std::size_t i = 0; i < a.size(); ++i)
        sum += std::abs (static_cast<double> (a[i] - b[i]));
    return sum / static_cast<double> (a.size());
}
}

TEST_CASE ("a connection sounds like the one target an LFO used to have")
{
    const auto in = tone (150, 4);
    for (auto target : { ModTarget::size, ModTarget::position, ModTarget::texture, ModTarget::mix, ModTarget::pan })
    {
        EngineParams before { .positionMs = 300, .texture = 0.3f, .mix = 0.8f };
        before.lfos[1] = { .target = target, .rateHz = 1.7f, .depth = 0.6f };
        auto now = before;
        now.lfos[1].target = ModTarget::off;
        now.lfos[1].depth = 1.0f;
        connect (now.lfos[1], target, 0.6f);
        CHECK (play (now, in) == play (before, in));
    }
}

TEST_CASE ("one LFO moves several controls, each as far as its own amount, and DEPTH scales them all")
{
    const auto in = tone (150, 4);
    EngineParams two { .texture = 0.2f };
    two.lfos[0] = { .target = ModTarget::size, .rateHz = 1.3f, .depth = 0.7f };
    two.lfos[1] = { .target = ModTarget::position, .rateHz = 1.3f, .depth = -0.35f };
    EngineParams one { .texture = 0.2f };
    one.lfos[0] = { .rateHz = 1.3f, .depth = 0.7f };
    connect (one.lfos[0], ModTarget::size, 1.0f);
    connect (one.lfos[0], ModTarget::position, -0.5f);
    CHECK (play (one, in) == play (two, in));
}

TEST_CASE ("an LFO reaches RATE, BLOOM, LINGER, RETURN and MONO LOW")
{
    const auto in = tone (150, 6);
    for (bool sync : { false, true })
        for (auto target : newTargets)
        {
            CAPTURE (sync);
            CAPTURE (static_cast<int> (target));
            auto p = settingsFor (target, sync);
            GrainEngine e;
            e.setParams (p);
            e.prepare ({});
            Mono right;   // a sound that differs between the sides, for MONO LOW
            for (std::size_t i = 0; i < in.size(); ++i)
                right.push_back (0.3f * static_cast<float> (std::sin (0.013 * static_cast<double> (i))));
            const auto still = render (e, in, right, 480, [&] (GrainEngine& g, std::size_t) { g.setParams (p); }).left;
            connect (p.lfos[0], target, 1.0f);
            e.reset();
            const auto moved = render (e, in, right, 480, [&] (GrainEngine& g, std::size_t) { g.setParams (p); }).left;
            CHECK (difference (still, moved) > 1.0e-3);
        }
}

TEST_CASE ("moving a new target makes no clicks")
{
    // Steps in the output are compared with the same settings at rest.
    const auto in = sine (100, 8, 48000, 0.4f);
    for (bool sync : { false, true })
        for (auto target : newTargets)
        {
            CAPTURE (sync);
            CAPTURE (static_cast<int> (target));
            auto p = settingsFor (target, sync);
            const float still = largestStep (play (p, in));
            connect (p.lfos[0], target, 1.0f);
            for (auto shape : { LfoShape::sine, LfoShape::square })
            {
                p.lfos[0].shape = shape;
                CHECK (largestStep (play (p, in)) < 1.6f * still + 0.003f);
            }
        }
}

TEST_CASE ("in SYNC a moved RATE still turns in time with the song")
{
    // One turn takes a half, one or two bars, and a turn always begins on a line of its own length.
    SyncedRate rate;
    double last = 0.0;
    int changes = 0;
    for (int i = 0; i < 40000; ++i)
    {
        const double position = 0.01 * i;
        const int wanted = (i / 370) % 5 - 2;
        const int before = rate.octave();
        rate.follow (true, wanted, 4.0, position);
        const double cycles = rate.cycles (position, 4.0);
        if (rate.octave() != before)
            ++changes;
        CHECK (cycles >= last - 1.0e-6);
        CHECK (cycles - last < 0.03);
        const double length = 4.0 * std::exp2 (-rate.octave());
        const double inTurn = position / length;
        CHECK (std::abs ((cycles - inTurn) - std::round (cycles - inTurn)) < 1.0e-9);
        last = cycles;
    }
    CHECK (changes > 10);
    rate.follow (false, 0, 4.0, 410.0);
    CHECK (rate.cycles (410.0, 4.0) == 410.0 / 4.0);
}

TEST_CASE ("moved RATE, BLOOM, LINGER, RETURN and MONO LOW are bit-identical at every buffer size")
{
    const auto in = tone (150, 4);
    for (bool sync : { false, true })
        for (auto target : newTargets)
        {
            CAPTURE (sync);
            CAPTURE (static_cast<int> (target));
            auto p = settingsFor (target, sync);
            p.lfos[0].rateHz = 3.1f;
            connect (p.lfos[0], target, 0.8f);
            GrainEngine a, b;
            a.setParams (p);
            b.setParams (p);
            a.prepare ({});
            b.prepare ({});
            CHECK (render (a, in, in, 4096).left == render (b, in, in, 77).left);
        }
}

TEST_CASE ("bad amounts are harmless")
{
    EngineParams p;
    p.lfos[0] = { .rateHz = 3, .depth = 1 };
    for (auto& amount : p.lfos[0].amounts)
        amount = std::numeric_limits<float>::quiet_NaN();
    for (float x : play (p, tone (150, 1)))
        CHECK (std::isfinite (x));
}
