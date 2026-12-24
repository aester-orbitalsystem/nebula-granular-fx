#include "TestSupport.h"

#include <doctest.h>

using namespace nebula;
using namespace test;

// The engine at its wildest: both LFOs on CHAOS, as restless and as fast as they go, pull at everything they can reach.
namespace
{
EngineParams storm (Algorithm algorithm, bool sync, float second = 1.0f)
{
    EngineParams p { .sizeMs = 200, .density = 16, .positionMs = 400, .texture = 0.4f, .sync = sync, .algorithm = algorithm };
    p.shape = p.reverse = 0.3f;
    p.memory = p.spread = p.jitter = p.roam = 0.5f;
    p.stretch = 0.4f;
    p.rangeMs = 500;
    p.width = 1.3f;
    p.monoLowHz = 80;
    for (std::size_t i = 0; i < p.lfos.size(); ++i)
    {
        p.lfos[i] = { .shape = LfoShape::chaos, .rateHz = 20, .rateNote = { .quarters = 1.0 / 16 }, .depth = 1, .wild = 1 };
        for (std::size_t t = 1; t < numModTargets; ++t)
            p.lfos[i].amounts[t] = i == 0 ? 1.0f : second;
    }
    return p;
}

void switchOnEffects (EngineParams& p)
{
    p.recast.on = p.sift.on = p.smear.on = p.aurora.on = p.comb.on = p.sink.on = true;
    p.pitchSemitones = 7;
}

Stereo play (const EngineParams& p, const Mono& in, int block)
{
    GrainEngine e;
    e.prepare ({});
    e.setParams (p);
    e.reset();
    return render (e, in, in, block, [&] (GrainEngine& engine, std::size_t at) {
        engine.setTransport ({ .bpm = 120, .playing = true, .position = static_cast<double> (at) / 24000.0 });
    });
}

// How sharply a sound bends from one sample to the next. A click bends far more than a low note.
float sharpest (const Mono& x)
{
    float most = 0.0f;
    for (std::size_t i = 2; i < x.size(); ++i)
        most = std::max (most, std::abs (x[i] - 2.0f * x[i - 1] + x[i - 2]));
    return most;
}

constexpr std::array algorithms { Algorithm::off, Algorithm::drift, Algorithm::orbit, Algorithm::halo, Algorithm::tide, Algorithm::afterimage };
}

TEST_CASE ("two chaotic LFOs on everything, with every effect, stay below full scale and do not depend on the buffer size")
{
    const auto in = tone (110, 2.5);
    for (const auto algorithm : algorithms)
        for (const bool sync : { false, true })
        {
            CAPTURE (static_cast<int> (algorithm));
            CAPTURE (sync);
            auto p = storm (algorithm, sync);
            switchOnEffects (p);
            p.outGain = 4;
            const auto out = play (p, in, 512);
            CHECK (std::all_of (out.left.begin(), out.left.end(), [] (float v) { return std::isfinite (v); }));
            CHECK (peak (out.left) <= 1.0f);
            CHECK (peak (out.right) <= 1.0f);
            CHECK (rms (out.left) > 0.01);
            const auto small = play (p, in, 37);
            CHECK (small.left == out.left);
            CHECK (small.right == out.right);
        }
}

TEST_CASE ("two chaotic LFOs on everything the grains have make no click")
{
    const auto in = sine (110, 4);
    for (const auto algorithm : algorithms)
        for (const bool sync : { false, true })
            for (const float second : { 1.0f, -1.0f })
            {
                CAPTURE (static_cast<int> (algorithm));
                CAPTURE (sync);
                CAPTURE (second);
                const auto out = play (storm (algorithm, sync, second), in, 512);
                CHECK (sharpest (out.left) < 0.05f);
                CHECK (sharpest (out.right) < 0.05f);
            }
}

TEST_CASE ("an LFO that closes MEMORY again and again records no click")
{
    EngineParams p { .sizeMs = 120, .density = 8, .positionMs = 200, .memory = 0.5f };
    p.lfos[0] = { .target = ModTarget::memory, .shape = LfoShape::square, .rateHz = 3, .depth = 1 };
    CHECK (sharpest (play (p, sine (110, 6), 512).left) < 0.01f);
}

TEST_CASE ("the first grains after the images of AFTERIMAGE make no click")
{
    CaptureBuffer recording;
    recording.prepare (1 << 17);
    const auto in = sine (110, 2);
    for (std::size_t i = 0; i < in.size(); ++i)
        recording.write (static_cast<std::int64_t> (i), in[i], in[i]);
    AfterimageMixer mixer;
    mixer.set ({ .on = true, .expose = 1.0f, .secondsBetween = 0.5 });
    mixer.prepare (48000);
    Mono out;
    for (std::int64_t now = 0; now < 90000; now += AfterimageMixer::interval)
    {
        mixer.advance (recording, now, now, now / 24000, false);
        float left[AfterimageMixer::interval] {}, right[AfterimageMixer::interval] {};
        if (now > 80000)   // so faint that only the images are heard
            std::fill (std::begin (left), std::end (left), 1.0e-3f);
        mixer.process (left, right, AfterimageMixer::interval);
        out.insert (out.end(), std::begin (left), std::end (left));
    }
    CHECK (peak (out) > 0.1f);
    CHECK (sharpest (out) < 0.01f);
}
