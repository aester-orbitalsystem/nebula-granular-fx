#include "TestSupport.h"

#include <doctest.h>

using namespace nebula;
using namespace test;

namespace
{
constexpr double rate = 48000.0;

EngineParams images (float expose = 0.68f, float rateHz = 1.1f, float lingerMs = 10000.0f, float blur = 0.6f)
{
    EngineParams p;
    p.algorithm = Algorithm::afterimage;
    p.afterimage = { .expose = expose, .rateHz = rateHz, .lingerMs = lingerMs, .blur = blur };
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

BlockHook songAt (double bpm, double loopQuarters = 0.0)
{
    return [=] (GrainEngine& e, std::size_t at)
    {
        const double quarters = static_cast<double> (at) * bpm / 60.0 / rate;
        e.setTransport ({ .bpm = bpm, .playing = true, .position = loopQuarters > 0.0 ? std::fmod (quarters, loopQuarters) : quarters });
    };
}

double decibels (double ratio) { return 20.0 * std::log10 (ratio + 1.0e-12); }

Mono part (const Mono& x, double from, double seconds)
{
    const auto start = x.begin() + static_cast<std::ptrdiff_t> (from * rate);
    return { start, start + static_cast<std::ptrdiff_t> (seconds * rate) };
}

double levelOf (const Stereo& x, double from, double seconds) { return std::hypot (rms (part (x.left, from, seconds)), rms (part (x.right, from, seconds))); }

// Sound for a while, then silence.
Mono endingAt (Mono x, double seconds)
{
    std::fill (x.begin() + static_cast<std::ptrdiff_t> (seconds * rate), x.end(), 0.0f);
    return x;
}

float largestStep (const Mono& x, double from, double to)
{
    float most = 0.0f;
    for (auto i = static_cast<std::size_t> (from * rate) + 1; i < static_cast<std::size_t> (to * rate); ++i)
        most = std::max (most, std::abs (x[i] - x[i - 1]));
    return most;
}
}

TEST_CASE ("with EXPOSE at 0, AFTERIMAGE changes nothing")
{
    const auto in = tone (220, 3);
    auto p = images (0);
    const auto with = play (p, in);
    p.algorithm = Algorithm::off;
    const auto without = play (p, in);
    CHECK (with.left == without.left);
    CHECK (with.right == without.right);
}

TEST_CASE ("images stay after the sound, and LINGER sets for how long")
{
    const auto in = endingAt (tone (220, 14), 4);
    const auto brief = play (images (0.68f, 1.1f, 2000), in);
    const auto lasting = play (images (0.68f, 1.1f, 20000), in);
    CHECK (levelOf (lasting, 6, 1) > 0.02);
    CHECK (decibels (levelOf (lasting, 9, 1) / levelOf (lasting, 5, 1)) > -20.0);
    CHECK (decibels (levelOf (brief, 9, 1) / levelOf (brief, 5, 1)) < -25.0);
}

TEST_CASE ("an image keeps the notes of its own moment")
{
    // Two notes one after the other: later both are heard together.
    Mono in (static_cast<std::size_t> (6 * rate));
    const auto low = sine (300, 1.5), high = sine (1100, 1.5);
    std::copy (low.begin(), low.end(), in.begin());
    std::copy (high.begin(), high.end(), in.begin() + static_cast<std::ptrdiff_t> (1.5 * rate));
    const auto out = play (images (0.8f, 1.5f, 15000, 0.0f), in);
    const auto after = part (out.left, 4, 1);
    const auto strength = [&] (double hz)
    {
        double c = 0.0, s = 0.0;
        for (std::size_t i = 0; i < after.size(); ++i)
        {
            const double w = 0.5 - 0.5 * std::cos (2.0 * std::numbers::pi * static_cast<double> (i) / static_cast<double> (after.size()));
            c += w * static_cast<double> (after[i]) * std::cos (2.0 * std::numbers::pi * hz * static_cast<double> (i) / rate);
            s += w * static_cast<double> (after[i]) * std::sin (2.0 * std::numbers::pi * hz * static_cast<double> (i) / rate);
        }
        return std::hypot (c, s);
    };
    CHECK (strength (300) > 10.0 * strength (700));
    CHECK (strength (1100) > 10.0 * strength (700));
}

TEST_CASE ("images step back while there is playing")
{
    // The last image is of the first note. Then a quieter note of another pitch plays again and again.
    const auto silent = endingAt (tone (220, 6), 2);
    auto played = silent;
    const auto more = sine (3000, 6, rate, 0.2f);
    for (std::size_t i = static_cast<std::size_t> (3 * rate); i < played.size(); ++i)
        played[i] += more[i];
    auto p = images (0.8f, 0.8f, 30000, 0.0f);
    GrainEngine a, b;
    const auto lowsOf = [] (Mono x) { float low = 0.0f; for (int pass = 0; pass < 3; ++pass, low = 0.0f) for (auto& v : x) v = low += 0.06f * (v - low); return x; };
    const auto alone = play (p, silent), together = play (p, played);
    const double change = decibels (rms (lowsOf (part (together.left, 3.6, 0.5))) / rms (lowsOf (part (alone.left, 3.6, 0.5))));
    CHECK (change < -2.0);
    CHECK (change > -12.0);
}

TEST_CASE ("BLUR darkens old images")
{
    const auto in = endingAt (tone (400, 12), 2);
    const auto roughness = [] (const Mono& x)
    {
        Mono d (x.size() - 1);
        for (std::size_t i = 0; i < d.size(); ++i)
            d[i] = x[i + 1] - x[i];
        return rms (d) / rms (x);
    };
    const auto clear = play (images (0.68f, 1.1f, 10000, 0.0f), in), blurred = play (images (0.68f, 1.1f, 10000, 1.0f), in);
    CHECK (roughness (part (blurred.left, 9, 1)) < 0.9 * roughness (part (clear.left, 9, 1)));
}

TEST_CASE ("in SYNC a loop in the song repeats the same images")
{
    // Two bars at 120 bpm take 4 s. The images of earlier passes are nearly gone after one.
    const auto once = tone (220, 4);
    Mono in;
    for (int i = 0; i < 4; ++i)
        in.insert (in.end(), once.begin(), once.end());
    auto p = images (0.8f);
    p.sync = true;
    p.afterimage.lingerNote = { .quarters = 2.0 };
    const auto out = play (p, in, 480, songAt (120, 8));
    CHECK (levelDifference (part (out.left, 8, 4), part (out.left, 12, 4)) < 0.5);
    CHECK (levelDifference (part (out.right, 8, 4), part (out.right, 12, 4)) < 0.5);
}

TEST_CASE ("in SYNC images are taken on the song's grid")
{
    GrainEngine e;
    VisualFeed feed;
    e.setVisualFeed (&feed);
    e.prepare ({});
    auto p = images();
    p.sync = true;
    p.afterimage.rateNote = { .quarters = 2.0 };
    e.setParams (p);
    e.reset();
    int seen = 0;
    std::vector<double> times;
    const auto in = tone (220, 4.5);
    render (e, in, in, 64, [&] (GrainEngine& engine, std::size_t at)
    {
        songAt (120) (engine, at);
        const auto images = feed.images();
        const auto now = static_cast<int> (std::count_if (images.begin(), images.end(), [] (const auto& i) { return i.level > 0.0f; }));
        if (now > seen)
            times.push_back (static_cast<double> (at) / rate);
        seen = now;
    });
    REQUIRE (times.size() == 4);
    for (std::size_t i = 0; i < times.size(); ++i)
        CHECK (times[i] == doctest::Approx (static_cast<double> (i + 1)).epsilon (0.03));
}

TEST_CASE ("FREEZE holds the images as they are, and in LOOP BAR they go on")
{
    const auto in = tone (220, 24);
    auto p = images (0.8f, 1.1f, 3000);
    const auto frozenLevels = [&] (bool loops)
    {
        GrainEngine e;
        VisualFeed feed;
        e.setVisualFeed (&feed);
        e.prepare ({});
        p.freezeLoops = loops;
        p.freeze = false;
        e.setParams (p);
        e.reset();
        render (e, part (in, 0, 5), part (in, 0, 5), 512);
        p.freeze = true;
        e.setParams (p);
        render (e, part (in, 5, 1), part (in, 5, 1), 512);
        const auto before = feed.images();
        render (e, part (in, 6, 3), part (in, 6, 3), 512);
        const auto after = feed.images();
        double moved = 0.0;
        for (std::size_t i = 0; i < before.size(); ++i)
            moved += std::abs (static_cast<double> (before[i].level - after[i].level)) + std::abs (static_cast<double> (before[i].pan - after[i].pan));
        return moved;
    };
    CHECK (frozenLevels (false) == 0.0);
    CHECK (frozenLevels (true) > 0.1);
}

TEST_CASE ("silence leaves no image")
{
    const auto out = play (images (1, 4), Mono (static_cast<std::size_t> (4 * rate)));
    CHECK (rms (out.left) == 0.0);
}

TEST_CASE ("AFTERIMAGE keeps the level of a steady sound")
{
    const auto in = tone (220, 14);
    auto off = images();
    off.algorithm = Algorithm::off;
    const double usual = levelOf (play (off, in), 4, 10);
    for (const float expose : { 0.3f, 0.68f, 1.0f })
        for (const float each : { 0.4f, 1.1f, 4.0f })
        {
            CAPTURE (expose);
            CAPTURE (each);
            const double change = decibels (levelOf (play (images (expose, each), in), 4, 10) / usual);
            CHECK (change < 3.0);
            CHECK (change > -2.0);
        }
}

TEST_CASE ("AFTERIMAGE does not click when it turns on or off or its settings jump")
{
    const auto in = sine (220, 12, rate, 0.3f);
    auto p = images (0.8f, 2.0f);
    const auto out = play (p, in, 480, [&] (GrainEngine& e, std::size_t at)
    {
        const auto second = at / 48000;
        auto q = p;
        q.algorithm = second % 4 == 3 ? Algorithm::off : Algorithm::afterimage;
        q.afterimage.expose = second % 2 == 0 ? 1.0f : 0.2f;
        q.afterimage.blur = second % 3 == 0 ? 1.0f : 0.0f;
        q.sizeMs = second % 5 == 0 ? 400.0f : 60.0f;
        e.setParams (q);
    });
    CHECK (largestStep (out.left, 1, 12) < 0.05f);
    CHECK (largestStep (out.right, 1, 12) < 0.05f);
}

TEST_CASE ("AFTERIMAGE gives the same result for every buffer size")
{
    const auto in = tone (220, 5);
    for (const bool sync : { false, true })
    {
        auto p = images (0.8f, 3.0f);
        p.sync = sync;
        p.lfos[0] = { .target = ModTarget::expose, .rateHz = 1.3f, .depth = 0.5f };
        p.lfos[1] = { .target = ModTarget::blur, .rateHz = 0.7f, .depth = 0.5f };
        const auto run = [&] (int block) { return play (p, in, block, [&] (GrainEngine& e, std::size_t at) { if (at == 0) e.setTransport ({ .bpm = 120, .playing = false }); }); };
        const auto expected = run (512);
        for (const int block : { 1, 37, 64, 4096 })
            CHECK (run (block).left == expected.left);
    }
}

TEST_CASE ("AFTERIMAGE works at other sample rates and with long gaps between images")
{
    for (const double sampleRate : { 44100.0, 96000.0, 192000.0 })
    {
        const auto out = play (images (1, 0.1f, 30000, 1), tone (220, 12, sampleRate), 512, {}, sampleRate);
        CHECK (std::all_of (out.left.begin(), out.left.end(), [] (float v) { return std::isfinite (v) && std::abs (v) <= 1.0f; }));
        CHECK (rms (out.left) > 0.02);
    }
}

TEST_CASE ("AFTERIMAGE adds no hiss above the sound it repeats")
{
    // A step in the window of the grains would reach far above this note.
    EngineParams p;
    p.algorithm = Algorithm::afterimage;
    p.afterimage = { .expose = 1.0f, .rateHz = 3.0f, .lingerMs = 4000.0f, .blur = 0.0f };
    p.mix = 1.0f;
    GrainEngine e;
    e.setParams (p);
    e.prepare ({});
    auto x = test::render (e, test::sine (300, 6), test::sine (300, 6), 512).left;
    const double all = test::rms (x, 48000);
    for (int pass = 0; pass < 4; ++pass)   // a steep high-pass
        for (std::size_t i = x.size() - 1; i > 0; --i)
            x[i] = 0.5f * (x[i] - x[i - 1]);
    CHECK (20.0 * std::log10 (test::rms (x, 48000) / all) < -100.0);
}
