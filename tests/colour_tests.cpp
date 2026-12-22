// SHAPE, REVERSE, MEMORY, STRETCH and the varied grains of TEXTURE.
#include "TestSupport.h"

#include <doctest.h>

#include <cmath>
#include <limits>
#include <utility>

using namespace test;

namespace
{
nebula::EngineParams wet()
{
    return { .sizeMs = 100, .density = 4, .positionMs = 100, .texture = 0, .mix = 1 };
}

Stereo play (const nebula::EngineParams& p, const Mono& in, int block = 512, double sampleRate = 48000.0, const BlockHook& hook = {})
{
    nebula::GrainEngine e;
    e.setParams (p);
    e.prepare ({ .sampleRate = sampleRate });
    return render (e, in, in, block, hook);
}

Mono clickAt (std::size_t at, std::size_t length)
{
    Mono in (length);
    in[at] = 1.0f;
    return in;
}

Mono withSilence (Mono x, double seconds)
{
    x.resize (x.size() + static_cast<std::size_t> (seconds * 48000.0));
    return x;
}
}

TEST_CASE ("SHAPE moves the loudest moment of a grain and keeps its energy")
{
    double energy[3] {};
    std::size_t loudest[3] {};
    const float shapes[] { -1.0f, 0.0f, 1.0f };
    for (int i = 0; i < 3; ++i)
    {
        auto p = wet();
        p.density = 0.1f;
        p.positionMs = 0;
        p.shape = shapes[i];
        const auto out = play (p, Mono (4800, 0.5f)).left;   // one grain on a steady input
        loudest[i] = static_cast<std::size_t> (std::max_element (out.begin(), out.end()) - out.begin());
        energy[i] = rms (out);
    }
    CHECK (loudest[2] < 200);
    CHECK (loudest[1] == doctest::Approx (2400).epsilon (0.02));
    CHECK (loudest[0] > 4600);
    CHECK (energy[0] == doctest::Approx (energy[1]).epsilon (0.01));
    CHECK (energy[2] == doctest::Approx (energy[1]).epsilon (0.01));
}

TEST_CASE ("REVERSE plays the excerpt from its end to its start")
{
    // Two clicks, the second quieter. Backwards, the quieter one comes first.
    auto in = clickAt (25500, 48000);
    in[26500] = 0.5f;
    auto p = wet();
    p.density = 1;
    p.positionMs = 0;
    p.reverse = 1;
    const auto out = play (p, in).left;
    const auto first = static_cast<std::ptrdiff_t> (std::find_if (out.begin(), out.end(), [] (float v) { return std::abs (v) > 0.01f; }) - out.begin());
    CHECK (std::count_if (out.begin(), out.end(), [] (float v) { return std::abs (v) > 0.01f; }) >= 2);
    const auto second = static_cast<std::ptrdiff_t> (std::find_if (out.begin() + first + 1, out.end(), [] (float v) { return std::abs (v) > 0.01f; }) - out.begin());
    CHECK (second - first == 1000);
    CHECK (first >= 26500);   // never before it was recorded
}

TEST_CASE ("REVERSE does not change the pitch")
{
    auto p = wet();
    p.reverse = 1;
    const auto out = play (p, sine (440, 3)).left;
    CHECK (levelAt (out, 440) > 10.0 * levelAt (out, 880));
    CHECK (levelAt (out, 440) > 10.0 * levelAt (out, 220));
}

TEST_CASE ("MEMORY keeps sounding after the input stops, and always dies away")
{
    const auto in = withSilence (tone (220, 2), 28);
    auto p = wet();
    p.positionMs = 300;
    const auto dryTail = play (p, in).left;
    p.memory = 0.8f;
    const auto tail = play (p, in).left;
    CHECK (rms (Mono (dryTail.begin() + 3 * 48000, dryTail.begin() + 4 * 48000)) < 1.0e-6);
    CHECK (rms (Mono (tail.begin() + 3 * 48000, tail.begin() + 4 * 48000)) > 0.01);

    for (float texture : { 0.0f, 0.5f, 1.0f })
        for (float density : { 1.0f, 8.0f, 64.0f })
        {
            p.memory = 1;
            p.texture = texture;
            p.density = density;
            const auto out = play (p, in).left;
            CHECK (peak (out) <= 1.0f);
            CHECK (rms (out, out.size() - 48000) < 0.3 * rms (Mono (out.begin() + 48000, out.begin() + 2 * 48000)));
        }
}

TEST_CASE ("MEMORY turned off leaves nothing behind")
{
    const auto in = withSilence (tone (220, 2), 8);
    auto on = wet();
    on.memory = 1;
    auto off = on;
    off.memory = 0;
    const auto out = play (on, in, 480, 48000.0, [&] (nebula::GrainEngine& e, std::size_t at) { if (at >= 96000) e.setParams (off); }).left;
    CHECK (peak (Mono (out.end() - 48000, out.end())) == 0.0f);
}

TEST_CASE ("STRETCH reads at the chosen speed, then returns to the present")
{
    // Clicks every 100 ms come out every 200 ms at half speed.
    Mono in (4 * 48000);
    for (std::size_t i = 0; i < in.size(); i += 4800)
        in[i] = 1.0f;
    auto p = wet();
    p.sizeMs = 20;
    p.density = 2;
    p.positionMs = 0;
    p.stretch = 0.5f;
    p.stretchMs = 1000;
    const auto out = play (p, in).left;
    int groups = 0;
    std::size_t last = 0;
    for (std::size_t i = 48000 + 4800; i < 2 * 48000 - 4800; ++i)
        if (std::abs (out[i]) > 0.2f)
        {
            if (groups == 0 || i - last > 3000)
                ++groups;
            last = i;
        }
    CHECK (groups >= 4);
    CHECK (groups <= 5);
}

TEST_CASE ("STRETCH keeps the pitch and the level of a held note")
{
    const auto in = sine (440, 4);
    auto p = wet();
    p.sizeMs = 70;
    p.stretch = 0.5f;
    const auto out = play (p, in).left;
    CHECK (rms (out, 48000) == doctest::Approx (rms (in)).epsilon (0.15));
    CHECK (levelAt (out, 440) > 10.0 * levelAt (out, 220));
}

TEST_CASE ("TEXTURE keeps the level steady from the first percent")
{
    const auto in = tone (110, 6);
    for (float texture : { 0.0f, 0.03f, 0.06f, 0.12f, 0.25f, 0.5f, 1.0f })
    {
        auto p = wet();
        p.sizeMs = 120;
        p.density = 8;
        p.texture = texture;
        const double decibels = 20.0 * std::log10 (rms (play (p, in).left, 2 * 48000) / rms (in, 2 * 48000));
        CAPTURE (texture);
        CHECK (std::abs (decibels) < 3.0);
    }
}

TEST_CASE ("in SYNC, TEXTURE goes back by whole steps")
{
    auto p = wet();
    p.sync = true;
    p.sizeNote = { .quarters = 0.25 };
    p.densityNote = { .quarters = 0.25 };   // 6000 samples at 120 BPM
    p.positionNote = {};
    p.texture = 1;
    const auto in = clickAt (24000 + 3000, 4 * 48000);
    const auto out = play (p, in);
    int heard = 0;
    for (std::size_t i = 0; i < in.size(); ++i)
        if (std::abs (out.left[i]) + std::abs (out.right[i]) > 1.0e-3f)
        {
            ++heard;
            const auto offset = (i - 27000) % 6000;
            CHECK (std::min (offset, 6000 - offset) <= 1);
        }
    CHECK (heard > 0);
}

TEST_CASE ("the new controls give the same sound at every buffer size")
{
    const auto in = tone (150, 3);
    for (bool sync : { false, true })
        for (float pitch : { 0.0f, 3.0f })
            for (float texture : { 0.0f, 0.7f })
            {
                auto p = wet();
                p.sync = sync;
                p.pitchSemitones = pitch;
                p.texture = texture;
                p.shape = 0.6f;
                p.reverse = 0.4f;
                p.memory = 0.7f;
                p.stretch = 0.5f;
                p.stretchMs = 700;
                const auto a = play (p, in, 512).left, b = play (p, in, 37).left;
                float difference = 0.0f;
                for (std::size_t i = 0; i < a.size(); ++i)
                    difference = std::max (difference, std::abs (a[i] - b[i]));
                if (pitch == 0.0f)
                    CHECK (difference == 0.0f);
                else
                    CHECK (levelDifference (a, b) < 1.0);   // see "output is the same at every buffer size"
            }
}

TEST_CASE ("the new controls work while frozen, near the end of the buffer, and with bad values")
{
    const auto in = tone (150, 5);
    nebula::EngineParams p { .sizeMs = 900, .density = 12, .positionMs = 60000, .texture = 1, .mix = 1 };
    p.reverse = 0.5f;
    p.memory = 1;
    p.shape = -1;
    p.stretch = 0.9f;
    p.stretchMs = 8000;
    nebula::GrainEngine e;
    e.setParams (p);
    e.prepare ({ .bufferSeconds = 3.0 });
    const auto out = render (e, in, in, 480, [&] (nebula::GrainEngine& engine, std::size_t at)
    {
        p.freeze = at > 96000 && at < 168000;
        engine.setParams (p);
    });
    CHECK (peak (out.left) <= 1.0f);
    CHECK (rms (out.left, 120000) > 0.01);

    const float bad = std::numeric_limits<float>::quiet_NaN();
    auto broken = wet();
    broken.shape = broken.reverse = broken.memory = broken.stretch = broken.stretchMs = bad;
    CHECK (std::isfinite (rms (play (broken, in).left)));
}

TEST_CASE ("REVERSE keeps the level steady")
{
    for (double hz : { 82.0, 110.0, 440.0, 1000.0 })
    for (float density : { 2.0f, 5.0f, 8.0f, 32.0f })
        for (float reverse : { 0.0f, 0.3f, 1.0f })
        {
            const auto in = tone (hz, 6);
            auto p = wet();
            p.sizeMs = 200;
            p.density = density;
            p.reverse = reverse;
            const double decibels = 20.0 * std::log10 (rms (play (p, in).left, 2 * 48000) / rms (in, 2 * 48000));
            CAPTURE (hz);
            CAPTURE (density);
            CAPTURE (reverse);
            CHECK (std::abs (decibels) < 4.0);
        }
}

TEST_CASE ("DRIFT works together with the base controls")
{
    const auto in = withSilence (tone (150, 3), 20);
    for (bool sync : { false, true })
        for (bool driftReverse : { false, true })
        {
            auto p = wet();
            p.sync = sync;
            p.algorithm = nebula::Algorithm::drift;
            p.drift.reverse = driftReverse;
            p.shape = -0.5f;
            p.reverse = 0.5f;
            p.memory = 0.8f;
            p.stretch = 0.5f;
            p.texture = 0.05f;
            const auto a = play (p, in, 512).left, b = play (p, in, 37).left;
            CHECK (a == b);
            CHECK (peak (a) <= 1.0f);
            CHECK (rms (a) > 0.01);
            CHECK (rms (a, a.size() - 48000) < 0.01);
        }
}

TEST_CASE ("LFOs move SHAPE, REVERSE, MEMORY and STRETCH like the controls do")
{
    // A square LFO that stays in its first half for the whole render is the same as turning the control.
    const auto in = tone (220, 4);
    struct Row { nebula::ModTarget target; float nebula::EngineParams::* control; };
    for (auto [target, control] : { Row { nebula::ModTarget::shape, &nebula::EngineParams::shape }, Row { nebula::ModTarget::reverse, &nebula::EngineParams::reverse },
                                    Row { nebula::ModTarget::memory, &nebula::EngineParams::memory }, Row { nebula::ModTarget::stretch, &nebula::EngineParams::stretch } })
    {
        CAPTURE (static_cast<int> (target));
        nebula::EngineParams turned;
        turned.*control = 0.5f;
        nebula::EngineParams moved;
        moved.lfos[0] = { .target = target, .shape = nebula::LfoShape::square, .rateHz = 0.01f, .depth = 0.5f };
        const auto a = play (turned, in).left, b = play (moved, in).left;
        // MEMORY starts with a ramp, so only the levels are compared.
        CHECK (levelDifference (a, b) < 0.5);
        CHECK (b != play ({}, in).left);
    }
}

TEST_CASE ("LFOs on SHAPE, REVERSE, MEMORY and STRETCH do not depend on the buffer size")
{
    const auto in = tone (220, 3);
    for (auto [one, two] : { std::pair { nebula::ModTarget::shape, nebula::ModTarget::memory },
                             std::pair { nebula::ModTarget::reverse, nebula::ModTarget::stretch } })
        for (bool sync : { false, true })
        {
            CAPTURE (static_cast<int> (one));
            CAPTURE (sync);
            auto p = wet();
            p.sync = sync;
            p.lfos[0] = { .target = one, .rateHz = 1.3f, .depth = 1.0f };
            p.lfos[1] = { .target = two, .rateHz = 0.7f, .depth = 1.0f };
            CHECK (play (p, in, 512).left == play (p, in, 37).left);
        }
}

TEST_CASE ("the reported tail lasts as long as the sound")
{
    for (float memory : { 0.0f, 0.5f, 0.8f })
        for (float texture : { 0.0f, 1.0f })
        {
            CAPTURE (memory);
            CAPTURE (texture);
            nebula::EngineParams p;
            p.memory = memory;
            p.texture = texture;
            p.stretch = 0.5f;
            nebula::GrainEngine e;
            e.prepare ({});
            e.setParams (p);
            e.reset();
            const double tail = e.tailSeconds();
            auto in = tone (220, 3);
            const double before = peak (in);
            in.resize (in.size() + static_cast<std::size_t> ((tail + 1.0) * 48000.0));
            const auto out = render (e, in, in, 512).left;
            CHECK (peak (Mono (out.end() - 48000, out.end())) < 0.002 * before);
        }
}

TEST_CASE ("SPREAD places the grains in stereo and leaves the rest alone")
{
    const auto in = tone (110, 6);
    const auto side = [&] (float spread, float texture)
    {
        auto p = wet();
        p.spread = spread;
        p.texture = texture;
        const auto out = play (p, in);
        Mono difference (in.size());
        for (std::size_t i = 0; i < in.size(); ++i)
            difference[i] = out.left[i] - out.right[i];
        return rms (difference);
    };
    CHECK (side (0, 0) == 0.0);
    CHECK (side (1, 0) > 0.03);
    CHECK (side (0.3f, 0) > 0.005);
    CHECK (side (0.5f, 0.5f) > side (0, 0.5f));

    // A click comes back when it would without SPREAD, and only its place changes.
    auto p = wet();
    p.density = 1;
    const auto click = clickAt (30000, 60000);
    const auto centred = play (p, click);
    p.spread = 1;
    const auto apart = play (p, click);
    for (std::size_t i = 0; i < click.size(); ++i)
        CHECK_UNARY ((centred.left[i] == 0.0f) == (apart.left[i] + apart.right[i] == 0.0f));
}

TEST_CASE ("JITTER makes the grains uneven, and in SYNC they still start on the grid")
{
    // The levels of single grains, one after the other, without overlap.
    const auto loudest = [] (const nebula::EngineParams& p, double seconds)
    {
        const auto out = play (p, Mono (static_cast<std::size_t> (seconds * 48000.0), 0.3f)).left;
        std::vector<std::pair<std::size_t, float>> starts;   // when each sound begins, and its peak
        for (std::size_t i = 24001; i < out.size(); ++i)
        {
            if (out[i] != 0.0f && out[i - 1] == 0.0f)
                starts.emplace_back (i, 0.0f);
            if (! starts.empty())
                starts.back().second = std::max (starts.back().second, out[i]);
        }
        return starts;
    };
    auto p = wet();
    p.sync = true;
    p.sizeNote = { .quarters = 0.25 };
    p.densityNote = { .quarters = 1.0 };   // 24000 samples at 120 BPM
    p.jitter = 1;
    const auto synced = loudest (p, 10);
    REQUIRE (synced.size() > 10);
    float low = 1.0f, high = 0.0f;
    for (const auto& [start, peak] : synced)
    {
        const auto offset = start % 24000;
        CHECK (std::min (offset, 24000 - offset) <= 2);
        low = std::min (low, peak);
        high = std::max (high, peak);
    }
    CHECK (high > 1.5f * low);

    auto free = wet();
    free.density = 0.25f;
    free.jitter = 0;
    const auto even = loudest (free, 10);
    free.jitter = 1;
    const auto uneven = loudest (free, 10);
    const auto variety = [] (const auto& starts)
    {
        std::size_t shortest = 1u << 30, longest = 0;
        for (std::size_t i = 1; i < starts.size(); ++i)
        {
            shortest = std::min (shortest, starts[i].first - starts[i - 1].first);
            longest = std::max (longest, starts[i].first - starts[i - 1].first);
        }
        return static_cast<double> (longest) / static_cast<double> (shortest);
    };
    CHECK (variety (even) < 1.01);
    CHECK (variety (uneven) > 1.5);
}

TEST_CASE ("SPREAD and JITTER keep the level, at every buffer size and with bad values")
{
    const auto in = tone (110, 6);
    for (const bool sync : { false, true })
        for (const auto& [spread, jitter] : { std::pair { 1.0f, 0.0f }, std::pair { 0.0f, 0.3f }, std::pair { 0.0f, 1.0f }, std::pair { 1.0f, 1.0f } })
        {
            auto p = wet();
            p.density = 8;
            p.sync = sync;
            p.densityNote = { .quarters = 0.0625 };
            p.spread = spread;
            p.jitter = jitter;
            const auto out = play (p, in);
            CAPTURE (sync);
            CAPTURE (spread);
            CAPTURE (jitter);
            const double level = std::sqrt (0.5 * (std::pow (rms (out.left, 96000), 2.0) + std::pow (rms (out.right, 96000), 2.0)));
            CHECK (std::abs (20.0 * std::log10 (level / rms (in, 96000))) < 3.0);
            CHECK (play (p, in, 37).left == out.left);
        }
    auto p = wet();
    p.spread = std::numeric_limits<float>::quiet_NaN();
    p.jitter = 1.0e9f;
    for (float v : play (p, in).left)
        CHECK_UNARY (std::isfinite (v));
}

TEST_CASE ("STRETCH keeps the level of a chord with long, overlapping grains")
{
    Mono in (8 * 48000);
    for (std::size_t i = 0; i < in.size(); ++i)
        for (double hz : { 110.0, 164.8, 220.0, 277.2, 329.6, 440.0, 554.4, 659.3 })
            in[i] += static_cast<float> (0.06 * std::sin (2.0 * std::numbers::pi * hz * static_cast<double> (i) / 48000.0 + hz));
    for (float amount : { 0.5f, 0.7f, 0.9f })
        for (float sizeMs : { 60.0f, 200.0f, 400.0f })
        {
            CAPTURE (amount);
            CAPTURE (sizeMs);
            nebula::GrainEngine e;
            e.prepare ({});
            e.setParams ({ .sizeMs = sizeMs, .density = 6, .stretch = amount });
            const auto out = render (e, in, in, 512).left;
            CHECK (std::abs (20.0 * std::log10 (rms (out, 2 * 48000) / rms (in, 2 * 48000))) < 1.0);
        }
}
