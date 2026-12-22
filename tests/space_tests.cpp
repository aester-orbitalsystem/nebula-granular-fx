// RANGE and ROAM, the stereo image, IN and OUT, and what ADV receives.
#include "TestSupport.h"

#include <doctest.h>

#include <limits>

using namespace test;
using nebula::EngineParams;

namespace
{
EngineParams wet() { return { .sizeMs = 50, .density = 2, .positionMs = 200, .texture = 0, .mix = 1 }; }

Stereo play (const EngineParams& p, const Mono& left, const Mono& right, int block = 512, const BlockHook& hook = {})
{
    nebula::GrainEngine e;
    e.setParams (p);
    e.prepare ({ .sampleRate = 48000.0 });
    return render (e, left, right, block, hook);
}

std::vector<nebula::GrainEvent> grainsOf (const EngineParams& p, double seconds)
{
    nebula::VisualFeed feed;
    nebula::GrainEngine e;
    e.setVisualFeed (&feed);
    e.setParams (p);
    e.prepare ({ .sampleRate = 48000.0 });
    feed.openGrains();
    std::vector<nebula::GrainEvent> all;
    const auto in = tone (110, seconds);
    render (e, in, in, 512, [&] (auto&, std::size_t) {
        nebula::GrainEvent some[256];
        all.insert (all.end(), some, some + feed.readPlainGrains (some, 256));
    });
    return all;
}

std::pair<float, float> delays (const std::vector<nebula::GrainEvent>& grains)
{
    const auto [low, high] = std::minmax_element (grains.begin(), grains.end(), [] (auto& a, auto& b) { return a.delaySeconds < b.delaySeconds; });
    return { low->delaySeconds, high->delaySeconds };
}
}

TEST_CASE ("RANGE spreads the grains from POSITION further back")
{
    auto p = wet();
    p.density = 8;
    auto [near, far] = delays (grainsOf (p, 5));
    CHECK (near == doctest::Approx (0.2f).epsilon (0.001));
    CHECK (far == doctest::Approx (0.2f).epsilon (0.001));
    p.rangeMs = 500;
    std::tie (near, far) = delays (grainsOf (p, 5));
    CHECK (near == doctest::Approx (0.2f).epsilon (0.03));
    CHECK (far == doctest::Approx (0.7f).epsilon (0.03));
    CHECK (far <= 0.701f);
}

TEST_CASE ("in SYNC, RANGE reads whole steps further back")
{
    auto p = wet();
    p.sync = true;                             // 120 BPM
    p.sizeNote = p.densityNote = { .quarters = 0.25 };
    p.positionNote = { .quarters = 0.5 };      // 250 ms
    p.rangeNote = { .quarters = 1.0 };         // four steps of 125 ms
    const auto grains = grainsOf (p, 12);
    const auto [near, far] = delays (grains);
    CHECK (near == doctest::Approx (0.25f));
    CHECK (far == doctest::Approx (0.75f));
    for (const auto& g : grains)
    {
        const float steps = (g.delaySeconds - 0.25f) / 0.125f;
        CHECK (std::abs (steps - std::round (steps)) < 0.001f);
    }
}

TEST_CASE ("ROAM moves the place slowly, on the grid in SYNC, and the same each time")
{
    auto p = wet();
    p.density = 4;
    p.roam = 1;
    const auto grains = grainsOf (p, 16);
    const auto [near, far] = delays (grains);
    CHECK (near < 0.25f);
    CHECK (far > 1.5f);
    CHECK (far <= 2.21f);
    for (std::size_t i = 100; i < grains.size(); ++i)
        CHECK (std::abs (grains[i].delaySeconds - grains[i - 1].delaySeconds) < 0.05f);

    p.sync = true;
    p.densityNote = p.sizeNote = p.positionNote = { .quarters = 0.5 };
    const auto synced = grainsOf (p, 20);
    CHECK (delays (synced).second > 1.5f);
    for (const auto& g : synced)
    {
        const float steps = g.delaySeconds / 0.25f;
        CHECK (std::abs (steps - std::round (steps)) < 0.001f);
    }
}

TEST_CASE ("FREEZE holds the place that ROAM has reached")
{
    nebula::VisualFeed feed;
    nebula::GrainEngine e;
    e.setVisualFeed (&feed);
    auto p = wet();
    p.roam = 1;
    e.setParams (p);
    e.prepare ({ .sampleRate = 48000.0 });
    const auto in = tone (110, 4);
    render (e, in, in, 512);
    const float live = feed.zone().start;
    CHECK (live > 0.5f);
    p.freeze = true;
    e.setParams (p);
    render (e, in, in, 512);
    CHECK (feed.zone().start == doctest::Approx (live).epsilon (0.02));
}

TEST_CASE ("RANGE and ROAM keep the level, the buffer size does not matter, and bad values are harmless")
{
    const auto in = tone (110, 8);
    for (const bool sync : { false, true })
        for (const auto& [rangeMs, roam] : { std::pair { 500.0f, 0.0f }, std::pair { 20.0f, 0.0f }, std::pair { 0.0f, 0.5f }, std::pair { 1000.0f, 1.0f } })
        {
            auto p = wet();
            p.density = 8;
            p.sync = sync;
            p.densityNote = { .quarters = 0.0625 };
            p.rangeMs = rangeMs;
            p.rangeNote = { .quarters = rangeMs / 500.0 };
            p.roam = roam;
            const auto out = play (p, in, in);
            CAPTURE (sync);
            CAPTURE (rangeMs);
            CAPTURE (roam);
            CHECK (std::abs (20.0 * std::log10 (rms (out.left, 144000) / rms (in, 144000))) < 3.0);
            CHECK (play (p, in, in, 37).left == out.left);
        }
    auto p = wet();
    p.rangeMs = p.width = p.monoLowHz = p.inGain = std::numeric_limits<float>::quiet_NaN();
    p.roam = p.pan = p.outGain = 1.0e9f;
    for (float v : play (p, in, in).left)
        CHECK_UNARY (std::isfinite (v));
}

TEST_CASE ("WIDTH goes from mono to twice as wide, on the processed sound only")
{
    const auto left = tone (110, 3), right = tone (165, 3);
    const auto side = [] (const Stereo& s) {
        Mono d (s.left.size());
        for (std::size_t i = 0; i < d.size(); ++i) d[i] = 0.5f * (s.left[i] - s.right[i]);
        return rms (d, 48000);
    };
    auto p = wet();
    const double normal = side (play (p, left, right));
    p.width = 0;
    const auto mono = play (p, left, right);
    CHECK (mono.left == mono.right);
    p.width = 2;
    CHECK (side (play (p, left, right)) == doctest::Approx (2 * normal).epsilon (0.02));
    p.mix = 0;
    p.width = 0;
    p.pan = 1;
    p.monoLowHz = 300;
    CHECK (play (p, left, right).left == left);
}

TEST_CASE ("PAN moves the sound without losing a side")
{
    const auto left = tone (110, 3), right = tone (165, 3);
    auto p = wet();
    const auto centre = play (p, left, right);
    p.pan = 1;
    const auto out = play (p, left, right);
    CHECK (peak (out.left) < 0.001f);
    CHECK (levelAt (out.right, 110) > 0.7 * levelAt (centre.left, 110));
    CHECK (levelAt (out.right, 165) > 0.7 * levelAt (centre.right, 165));
    const auto power = [] (const Stereo& s) { return std::pow (rms (s.left, 48000), 2.0) + std::pow (rms (s.right, 48000), 2.0); };
    CHECK (std::abs (10.0 * std::log10 (power (out) / power (centre))) < 2.5);
    p.pan = -1;
    CHECK (peak (play (p, left, right).right) < 0.001f);
}

TEST_CASE ("MONO LOW centres the lows and leaves the highs wide")
{
    const auto level = [] (double hz, float cutoff) {
        const auto tone = sine (hz, 3);
        Mono opposite (tone.size());
        std::transform (tone.begin(), tone.end(), opposite.begin(), [] (float v) { return -v; });
        auto p = wet();
        p.monoLowHz = cutoff;
        return levelAt (play (p, tone, opposite).left, hz);
    };
    CHECK (level (40, 200) < 0.1 * level (40, 0));
    CHECK (level (2000, 200) == doctest::Approx (level (2000, 0)).epsilon (0.03));
    CHECK (level (40, 10) == level (40, 0));
}

TEST_CASE ("the stereo settings glide without clicks")
{
    const auto left = sine (220, 4), right = sine (330, 4);
    auto p = wet();
    const auto out = play (p, left, right, 480, [&] (auto& e, std::size_t at) {
        const auto step = at / 24000;
        p.width = step % 2 == 0 ? 0.0f : 2.0f;
        p.pan = step % 3 == 0 ? -1.0f : 0.7f;
        p.monoLowHz = step % 4 < 2 ? 0.0f : 400.0f;
        p.inGain = step % 5 == 0 ? 0.2f : 1.0f;
        p.outGain = step % 3 == 1 ? 0.3f : 1.0f;
        e.setParams (p);
    });
    CHECK (largestStep (out.left) < 0.08f);
    CHECK (largestStep (out.right) < 0.08f);
}

TEST_CASE ("IN changes what is recorded and the dry sound, OUT changes everything, and boosts never go over full scale")
{
    const auto in = tone (110, 3);
    auto p = wet();
    const double normal = rms (play (p, in, in).left, 48000);
    p.inGain = 0.5f;
    CHECK (rms (play (p, in, in).left, 48000) == doctest::Approx (0.5 * normal).epsilon (0.001));
    p.mix = 0;
    CHECK (rms (play (p, in, in).left) == doctest::Approx (0.5 * rms (in)).epsilon (0.001));
    p.inGain = 1;
    p.outGain = 0.5f;
    CHECK (rms (play (p, in, in).left) == doctest::Approx (0.5 * rms (in)).epsilon (0.001));
    p.mix = 0.5f;
    p.outGain = 4;
    CHECK (peak (play (p, in, in).left) <= 1.0f);
    p.outGain = 1;
    p.inGain = 4;
    CHECK (peak (play (p, in, in).left) <= 1.0f);
    p.inGain = 0;
    CHECK (peak (play (p, in, in).left) == 0.0f);
}

TEST_CASE ("ADV receives each grain's length, level and direction, beside the nebula's own queue")
{
    auto p = wet();
    p.density = 6;
    for (const auto& g : grainsOf (p, 2))
    {
        CHECK (g.seconds == doctest::Approx (0.05f));
        CHECK (g.level == 1.0f);
        CHECK_FALSE (g.backwards);
    }
    p.jitter = 1;
    p.reverse = 0.5f;
    p.spread = 1;
    p.width = 0;
    p.pan = 0.5f;
    const auto grains = grainsOf (p, 4);
    float shortest = 1, longest = 0, quietest = 1;
    int backwards = 0;
    for (const auto& g : grains)
    {
        shortest = std::min (shortest, g.seconds);
        longest = std::max (longest, g.seconds);
        quietest = std::min (quietest, g.level);
        backwards += g.backwards;
        CHECK (g.pan == doctest::Approx (0.5f));
    }
    CHECK (shortest < 0.035f);
    CHECK (longest > 0.07f);
    CHECK (quietest < 0.5f);
    CHECK (quietest >= 0.29f);
    CHECK (backwards > static_cast<int> (grains.size()) / 3);
    CHECK (backwards < 2 * static_cast<int> (grains.size()) / 3);

    nebula::VisualFeed feed;
    nebula::GrainEngine e;
    e.setVisualFeed (&feed);
    e.setParams (p);
    e.prepare ({ .sampleRate = 48000.0 });
    const auto in = tone (110, 0.5);
    feed.openGrains();
    render (e, in, in, 512);
    nebula::GrainEvent some[256];
    CHECK (feed.readGrains (some, 256) == 0);
    CHECK (feed.readPlainGrains (some, 256) > 0);
    feed.closeGrains();
    feed.open();
    render (e, in, in, 512);
    CHECK (feed.readPlainGrains (some, 256) == 0);
    CHECK (feed.readGrains (some, 256) > 0);
}

TEST_CASE ("ADV receives the waveform, the level and the zone, and FREEZE stops the waveform")
{
    nebula::VisualFeed feed;
    nebula::GrainEngine e;
    e.setVisualFeed (&feed);
    auto p = wet();
    p.rangeMs = 300;
    p.texture = 0.5f;
    e.setParams (p);
    e.prepare ({ .sampleRate = 48000.0 });
    Mono in (96000);
    std::fill (in.begin() + 48000, in.begin() + 72000, 0.5f);   // from 1.0 to 0.5 seconds ago
    test::renderLate (e, in, in, 512);
    nebula::VisualFeed::Peaks peaks;
    CHECK (feed.readPeaks (peaks) == 200);
    CHECK (peaks[20] == 0.0f);
    CHECK (peaks[75] == 0.5f);
    CHECK (peaks[120] == 0.0f);
    CHECK (peaks[399] == 0.0f);
    CHECK (feed.zone().start == doctest::Approx (0.2f));
    CHECK (feed.zone().length == doctest::Approx (0.3f + 0.45f));
    CHECK (feed.level() > 0.01f);

    p.freeze = true;
    e.setParams (p);
    test::renderLate (e, in, in, 512);
    const auto held = feed.readPeaks (peaks);
    test::renderLate (e, in, in, 512);
    CHECK (feed.readPeaks (peaks) == held);
    CHECK (held < 210);

    p.freezeLoops = true;   // the bar plays on, so the picture moves again
    e.setParams (p);
    test::renderLate (e, in, in, 512);
    CHECK (feed.readPeaks (peaks) > held + 100);

    p.freeze = false;
    e.setParams (p);
    const Mono silence (4 * 96000);
    test::renderLate (e, silence, silence, 512);
    CHECK (feed.level() < 0.001f);
}
