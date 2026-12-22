#include "TestSupport.h"

#include "output/Limiter.h"

#include <doctest.h>

using namespace nebula;
using namespace test;

namespace
{
Mono limited (const Mono& in, double sampleRate = 48000.0)
{
    Limiter limiter;
    limiter.prepare (sampleRate);
    Mono out (in.size());
    for (std::size_t i = 0; i < in.size(); ++i)
    {
        float l = in[i], r = 0.5f * in[i];
        limiter.process (l, r);
        out[i] = l;
        CHECK_MESSAGE (std::abs (r - 0.5f * l) < 1.0e-6f, "both channels get the same gain");
    }
    out.erase (out.begin(), out.begin() + limiter.latency());
    return out;
}
}

TEST_CASE ("the limiter changes nothing below full scale")
{
    auto in = tone (110, 1);
    in.resize (in.size() + 200);
    const auto out = limited (in);
    CHECK (out == Mono (in.begin(), in.begin() + static_cast<std::ptrdiff_t> (out.size())));
}

TEST_CASE ("nothing leaves the limiter above full scale")
{
    for (double sampleRate : { 44100.0, 96000.0 })
    {
        Mono in = sine (90, 1, sampleRate, 3.0f);
        for (std::size_t i = 0; i < in.size(); i += 1777)
            in[i] = i % 2 == 0 ? 8.0f : -5.0f;
        CHECK (peak (limited (in, sampleRate)) <= 1.0f);
    }
}

TEST_CASE ("the limiter keeps loud notes clean")
{
    // The part of the sound that is not the note itself. The older limiter without lookahead left -38 dB at 110 Hz.
    for (auto [hz, most] : { std::pair { 60.0, -55.0 }, { 110.0, -65.0 }, { 1000.0, -90.0 } })
    {
        CAPTURE (hz);
        const auto out = limited (sine (hz, 3, 48000.0, 2.0f));
        const Mono steady (out.begin(), out.begin() + 2 * 48000 + 24000);
        const double note = levelAt (steady, hz) / std::numbers::sqrt2, all = rms (steady, 48000);
        CHECK (10.0 * std::log10 (std::max (1.0e-12, 1.0 - note * note / (all * all))) < most);
    }
}

TEST_CASE ("the limiter lets go, and is exactly transparent again")
{
    auto in = sine (440, 4);
    for (std::size_t i = 0; i < 4800; ++i)
        in[i] *= 4.0f;
    const auto out = limited (in);
    CHECK (std::equal (out.begin() + 3 * 48000, out.end(), in.begin() + 3 * 48000));
}

TEST_CASE ("the whole engine is late by the latency it reports, also the dry sound")
{
    const auto in = tone (110, 1);
    for (float mix : { 0.0f, 1.0f })
    {
        GrainEngine e;
        e.setParams ({ .positionMs = 0.0f, .mix = mix });
        e.prepare ({});
        const auto late = static_cast<std::size_t> (e.latency());
        const auto out = renderLate (e, in, in, 512).left;
        double most = 0.0;
        for (std::size_t i = 24000; i < out.size(); ++i)
            most = std::max (most, static_cast<double> (std::abs (out[i] - in[i - late])));
        CHECK (most < 1.0e-5);
    }
}

TEST_CASE ("the limiter still holds the boosted sound that is on its way when IN or OUT comes back to 0 dB")
{
    auto in = sine (440, 1, 48000.0, 0.9f);
    std::fill (in.begin(), in.begin() + 23990, 0.0f);
    for (bool boostsInput : { true, false })
    {
        GrainEngine e;
        EngineParams p { .mix = 0.0f };
        (boostsInput ? p.inGain : p.outGain) = 4.0f;
        e.setParams (p);
        e.prepare ({});
        const auto out = renderLate (e, in, in, 64, [&] (GrainEngine& engine, std::size_t pos)
        {
            if (pos == 24000)
                engine.setParams ({ .mix = 0.0f });
        }).left;
        CHECK (peak (out) <= 1.0f);
    }
}
