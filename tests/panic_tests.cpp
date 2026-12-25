#include "TestSupport.h"

#include <doctest.h>

#include <chrono>

using namespace test;
using nebula::Algorithm;
using nebula::EngineParams;

namespace
{
constexpr int rate = 48000;

EngineParams everythingOn (Algorithm algorithm)
{
    EngineParams p { .sizeMs = 400, .density = 12, .positionMs = 600, .pitchSemitones = 3, .texture = 0.5f, .mix = 1, .algorithm = algorithm, .memory = 1, .stretch = 0.5f };
    p.smear.on = p.comb.on = p.sink.on = p.aurora.on = p.sift.on = p.recast.on = true;
    p.halo.bloomMs = 10000;
    p.sink.tailMs = 8000;
    return p;
}

Stereo play (const EngineParams& p, const Mono& in, std::size_t panicAt, int block, const EngineParams* after = nullptr)
{
    nebula::GrainEngine e;
    e.setParams (p);
    e.prepare ({});
    return renderLate (e, in, in, block, [&] (nebula::GrainEngine& engine, std::size_t at)
    {
        if (at != panicAt)
            return;
        if (after != nullptr)
            engine.setParams (*after);
        engine.panic();
    });
}

float peakBetween (const Mono& x, double from, double to)
{
    return peak ({ x.begin() + static_cast<std::ptrdiff_t> (from * rate), x.begin() + static_cast<std::ptrdiff_t> (to * rate) });
}
}

TEST_CASE ("PANIC ends every tail at once, whatever is on")
{
    auto in = tone (110, 5);
    std::fill (in.begin() + 2 * rate, in.end(), 0.0f);
    for (auto algorithm : { Algorithm::off, Algorithm::drift, Algorithm::orbit, Algorithm::halo, Algorithm::tide, Algorithm::afterimage })
        for (float cleanLowHz : { 0.0f, 150.0f })
        {
            CAPTURE (static_cast<int> (algorithm));
            CAPTURE (cleanLowHz);
            auto p = everythingOn (algorithm);
            p.cleanLowHz = cleanLowHz;
            const auto without = play (p, in, in.size(), 480), with = play (p, in, 2 * rate + 4800, 480);
            CHECK (peakBetween (without.left, 2.2, 5.0) > 0.01f);
            // PITCH keeps the clean lows of the input back for a while.
            nebula::GrainEngine late;
            late.setParams (p);
            late.prepare ({});
            CHECK (peakBetween (with.left, 2.12 + (cleanLowHz > 0.0f ? static_cast<double> (late.latency()) / rate : 0.0), 5.0) < 1.0e-6f);
            CHECK (largestStep (with.left) < 1.2f * largestStep (without.left) + 0.01f);   // no click
        }
}

TEST_CASE ("after PANIC the sound comes back with what plays now, and nothing from before")
{
    // 220 Hz until PANIC, 330 Hz after it.
    auto in = sine (220, 2);
    const auto later = sine (330, 4);
    in.insert (in.end(), later.begin(), later.end());
    const EngineParams p { .sizeMs = 200, .density = 8, .positionMs = 1500, .texture = 0.3f, .mix = 1, .memory = 0.7f };
    const auto out = play (p, in, 2 * rate, 480).left;
    CHECK (peakBetween (out, 2.05, 2.15) < 1.0e-6f);
    const Mono end { out.begin() + 2 * rate, out.end() };
    CHECK (levelAt (end, 330) > 0.05);
    CHECK (levelAt (end, 220) < 0.002);
}

TEST_CASE ("PANIC leaves the dry sound alone")
{
    const auto in = tone (110, 2);
    for (float cleanLowHz : { 0.0f, 150.0f })
    {
        const EngineParams p { .mix = 0, .cleanLowHz = cleanLowHz };
        CHECK (play (p, in, rate, 480).left == play (p, in, in.size(), 480).left);
    }
}

TEST_CASE ("PANIC lets go of a FREEZE that waits for its line, and a FREEZE still asked for holds the new sound")
{
    auto in = sine (220, 2);
    const auto later = sine (330, 4);
    in.insert (in.end(), later.begin(), later.end());
    for (bool loops : { false, true })
    {
        CAPTURE (loops);
        EngineParams frozen { .sizeMs = 150, .density = 8, .positionMs = 200, .texture = 0, .mix = 1, .freeze = true, .freezeLoops = loops, .freezeStart = { .quarters = 4 }, .freezeLength = { .quarters = 1 } };
        auto released = frozen;
        released.freeze = false;
        for (const auto* after : { &released, &frozen })
        {
            const auto out = play (frozen, in, 2 * rate, 480, after).left;
            CHECK (peakBetween (out, 2.05, 2.15) < 1.0e-6f);
            const Mono end { out.begin() + 3 * rate, out.end() };
            CHECK (levelAt (end, 330) > 0.05);
            CHECK (levelAt (end, 220) < 0.002);
        }
    }
}

TEST_CASE ("PANIC is bit-identical at every buffer size")
{
    const auto in = tone (110, 4);
    for (auto algorithm : { Algorithm::off, Algorithm::tide, Algorithm::orbit })
        for (bool sync : { false, true })
        {
            auto p = everythingOn (algorithm);
            p.sync = sync;
            const auto reference = play (p, in, 48000, 480);
            for (int block : { 32, 96, 4800 })
            {
                CAPTURE (block);
                CHECK (play (p, in, 48000, block).left == reference.left);
            }
        }
}

TEST_CASE ("PANIC never holds the audio thread up")
{
    nebula::GrainEngine e;
    e.setParams (everythingOn (Algorithm::halo));
    e.prepare ({});
    auto l = tone (110, 0.5), r = l;
    float* io[] { l.data(), r.data() };
    e.process (io, 2, io, 2, static_cast<int> (l.size()));
    const auto longest = [&]
    {
        double most = 0.0;
        for (int i = 0; i < 100; ++i)
        {
            const auto from = std::chrono::steady_clock::now();
            e.process (io, 2, io, 2, 64);
            most = std::max (most, std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - from).count());
        }
        return most;
    };
    const double before = longest();
    e.panic();
    const double during = longest();
    MESSAGE ("longest 64 samples: " << before << " ms before, " << during << " ms during PANIC");
    CHECK (during < before + 8.0);   // clearing it all at once takes longer; the rest is room for a busy computer
}
