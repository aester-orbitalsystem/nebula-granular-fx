#include "TestSupport.h"
#include "modulation/LfoShapes.h"

#include <doctest.h>

using namespace nebula;
using namespace test;

namespace
{
constexpr double rate = 48000.0;
LfoParams with (int shape) { return { .shape = static_cast<LfoShape> (shape) }; }

// The song plays from a place, in quarter notes.
BlockHook playFrom (double from, double bpm = 120.0)
{
    return [=] (GrainEngine& e, std::size_t pos) {
        e.setTransport ({ .bpm = bpm, .playing = true, .position = from + static_cast<double> (pos) * bpm / 60.0 / rate });
    };
}

// The LFO alone on MIX, over silent grains, so that the output shows its value.
Mono valuesOnMix (LfoParams lfo, int block, const BlockHook& hook, bool sync = false, double seconds = 3.0)
{
    EngineParams p;
    p.mix = 0.5f;
    p.positionMs = 20000;
    p.positionNote = { .bars = 4 };
    p.sync = sync;
    lfo.target = ModTarget::mix;
    lfo.depth = 0.5f;
    p.lfos[0] = lfo;
    GrainEngine e;
    e.prepare ({});
    e.setParams (p);
    e.reset();
    const Mono in (static_cast<std::size_t> (seconds * rate), 0.5f);
    return render (e, in, in, block, hook).left;
}
}

TEST_CASE ("the five first shapes are the same to the last bit, until LEAN or SMOOTH moves")
{
    for (int shape = 0; shape < 5; ++shape)
        for (float phase : { 0.0f, 0.37f })
        {
            auto lfo = with (shape);
            lfo.phase = phase;
            for (int i = -500; i < 3000; ++i)
            {
                const double cycles = 0.0123 * i;
                REQUIRE (lfoValue (lfo, 1, cycles) == lfoValue (lfo.shape, cycles + phase));
            }
        }
}

TEST_CASE ("every shape stays between -1 and 1, and uses that room until SMOOTH takes it")
{
    for (int shape = 0; shape < numLfoShapes; ++shape)
        for (float bend : { -1.0f, -0.4f, 0.0f, 1.0f })
            for (float smooth : { 0.0f, 0.01f, 0.5f, 1.0f })
            {
                CAPTURE (shape);
                auto lfo = with (shape);
                lfo.lean = bend;
                lfo.wild = 0.5f + 0.5f * bend;
                lfo.smooth = smooth;
                lfo.phase = 0.21f;
                float least = 2.0f, most = -2.0f;
                for (int i = 0; i < 4000; ++i)
                {
                    const float v = lfoValue (lfo, 0, 0.00731 * i - 3.0);
                    least = std::min (least, v);
                    most = std::max (most, v);
                }
                REQUIRE (least >= -1.0f);
                REQUIRE (most <= 1.0f);
                if (smooth == 0.0f && ! isLiving (lfo.shape))
                    CHECK (most - least > 1.7f);
            }
}

TEST_CASE ("SMOOTH is an average around each place, taken twice")
{
    for (int shape = 0; shape < firstLivingShape; ++shape)
        for (float lean : { 0.0f, -0.7f, 0.9f })
        {
            CAPTURE (shape);
            CAPTURE (lean);
            auto sharp = with (shape), smooth = sharp;
            sharp.lean = smooth.lean = lean;
            smooth.smooth = 0.3f;
            constexpr int size = 6000;
            std::vector<double> v (size);
            for (int i = 0; i < size; ++i)
                v[static_cast<std::size_t> (i)] = lfoValue (sharp, 0, (i + 0.5) / size);
            for (int twice = 0; twice < 2; ++twice)
            {
                constexpr int reach = 450;   // 0.3 of a quarter of a cycle
                const auto from = v;
                const auto at = [&] (int i) { return from[static_cast<std::size_t> ((i + size) % size)]; };
                double sum = 0.0;
                for (int i = -reach; i < reach; ++i)
                    sum += at (i);
                for (int i = 0; i < size; ++i)
                {
                    v[static_cast<std::size_t> (i)] = sum / (2 * reach);
                    sum += at (i + reach) - at (i - reach);
                }
            }
            // Each average is of the values between two places, so the pair of them lands one place earlier.
            for (int i = 0; i < size; i += 97)
                REQUIRE (lfoValue (smooth, 0, (i - 0.5) / size) == doctest::Approx (v[static_cast<std::size_t> (i)]).epsilon (0.004));
        }
}

TEST_CASE ("LEAN moves the middle of the cycle, and START where it begins")
{
    auto lfo = with (0);
    lfo.lean = 0.5f;   // the middle is at 0.72
    CHECK (lfoValue (lfo, 0, 0.36) == doctest::Approx (1.0));
    CHECK (lfoValue (lfo, 0, 0.72) == doctest::Approx (0.0));
    CHECK (lfoValue (lfo, 0, 0.86) == doctest::Approx (-1.0));
    lfo.phase = 0.36f;
    CHECK (lfoValue (lfo, 0, 4.0) == doctest::Approx (1.0));
}

TEST_CASE ("a living LFO never repeats, and the place in the song decides its value")
{
    for (int shape = firstLivingShape; shape < numLfoShapes; ++shape)
    {
        CAPTURE (shape);
        const auto lfo = with (shape);
        auto other = lfo;
        other.phase = 0.25f;
        double cycles = 0.0, passages = 0.0, numbers = 0.0, step = 0.0;
        for (int i = 0; i < 2000; ++i)
        {
            const double x = 0.05 * i;
            const float v = lfoValue (lfo, 0, x);
            REQUIRE (v == lfoValue (lfo, 0, x));
            cycles += std::abs (v - lfoValue (lfo, 0, x + 1.0));
            passages += std::abs (v - lfoValue (other, 0, x));
            numbers += std::abs (v - lfoValue (lfo, 1, x));
            if (lfo.shape != LfoShape::leaps)
                step = std::max (step, static_cast<double> (std::abs (v - lfoValue (lfo, 0, x + 0.001))));
        }
        CHECK (cycles > 200);
        CHECK (passages > 200);
        CHECK (numbers > 200);
        CHECK (step < 0.05);   // no jump, except in LEAPS
    }
    // The path of CHAOS is read in a loop, without a jump where it closes.
    auto chaos = with (22);
    for (double x = 510.5; x < 514.0; x += 0.001)
        REQUIRE (std::abs (lfoValue (chaos, 0, x) - lfoValue (chaos, 0, x + 0.001)) < 0.05f);
}

TEST_CASE ("a living LFO is the same on every computer")
{
    // A rounding that differs anywhere along the path of CHAOS would change all that follows.
    const float expected[3][3] { { -0.00292348f, 0.0241626f, -0.0700059f }, { 0.00471932f, 0.0154298f, 0.27487f }, { -0.521407f, 0.472188f, -0.303618f } };
    for (int shape = 0; shape < 3; ++shape)
        for (int i = 0; i < 3; ++i)
        {
            const float v = lfoValue (with (firstLivingShape + shape), 0, 3.3 + 250.0 * i);
            CHECK_MESSAGE (v == doctest::Approx (expected[shape][i]).epsilon (0.00001), shape << " " << i << " " << v);
        }
}

TEST_CASE ("FLARE goes from calm to restless on every living LFO")
{
    for (int shape : { 21, 22, 23 })
    {
        CAPTURE (shape);
        double before = 0.0;
        for (const float wild : { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f })
        {
            CAPTURE (wild);
            auto lfo = with (shape);
            lfo.wild = wild;
            double way = 0.0;
            for (double x = 0.0; x < 400.0; x += 0.01)
                way += std::abs (lfoValue (lfo, 0, x + 0.01) - lfoValue (lfo, 0, x));
            CHECK (way > 1.1 * before);
            before = way;
        }
    }
}

TEST_CASE ("in FREE, a living LFO starts from the place in the song, and the others go on")
{
    for (int shape : { 21, 22, 23 })
    {
        CAPTURE (shape);
        auto lfo = with (shape);
        lfo.rateHz = 1.7f;
        const auto whole = valuesOnMix (lfo, 480, playFrom (0.0), false, 6.0);
        const auto later = valuesOnMix (lfo, 480, playFrom (4.0), false, 3.0);   // 2 s into the song
        const auto small = valuesOnMix (lfo, 64, playFrom (4.0), false, 3.0);
        CHECK (small == later);
        float most = 0.0f;
        for (std::size_t i = 4800; i < later.size() - 4800; ++i)   // MIX first glides to its place
            most = std::max (most, std::abs (later[i] - whole[i + 96000]));
        CHECK (most < 0.004f);

        // A jump of the song goes there, and does the same.
        const auto jumped = valuesOnMix (lfo, 480, [] (GrainEngine& e, std::size_t pos) {
            const double seconds = static_cast<double> (pos) / rate;
            e.setTransport ({ .playing = true, .position = 2.0 * (seconds < 1.0 ? seconds + 30.0 : seconds - 1.0 + 2.0) });
        }, false, 4.0);
        most = 0.0f;
        for (std::size_t i = 4800; i < 120000; ++i)
            most = std::max (most, std::abs (jumped[i + 48000] - later[i]));
        CHECK (most < 0.004f);
    }
    // A sine keeps its own time.
    auto sine = with (0);
    CHECK (valuesOnMix (sine, 480, playFrom (0.0)) == valuesOnMix (sine, 480, playFrom (4.1)));
}

TEST_CASE ("the buffer size does not change what an LFO does")
{
    for (int shape : { 5, 11, 21, 22, 23 })
        for (bool sync : { false, true })
        {
            CAPTURE (shape);
            CAPTURE (sync);
            auto lfo = with (shape);
            lfo.rateNote = { .quarters = 1.0 };
            lfo.rateHz = 2.3f;
            lfo.smooth = 0.2f;
            lfo.lean = 0.3f;
            CHECK (valuesOnMix (lfo, 64, playFrom (16.0), sync) == valuesOnMix (lfo, 1024, playFrom (16.0), sync));
        }
}
