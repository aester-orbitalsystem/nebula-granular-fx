#include "GrainEngine.h"

#include <doctest.h>

#include <cmath>
#include <thread>
#include <vector>

using namespace nebula;

namespace
{
constexpr double rate = 48000.0;

struct Heard
{
    std::vector<float> audio;
    std::vector<GrainEvent> grains;
};

Heard drain (VisualFeed& feed)
{
    Heard heard;
    heard.audio.resize (VisualFeed::audioCapacity);
    heard.audio.resize (static_cast<std::size_t> (feed.readAudio (heard.audio.data(), VisualFeed::audioCapacity)));
    heard.grains.resize (VisualFeed::grainCapacity);
    heard.grains.resize (static_cast<std::size_t> (feed.readGrains (heard.grains.data(), VisualFeed::grainCapacity)));
    return heard;
}

// Returns the output, left then right.
std::vector<float> run (GrainEngine& engine, int samples)
{
    std::vector<float> left (static_cast<std::size_t> (samples)), right (left.size());
    for (std::size_t i = 0; i < left.size(); ++i)
    {
        left[i] = 0.5f * static_cast<float> (std::sin (0.05 * static_cast<double> (i)));
        right[i] = 0.25f;
    }
    float* channels[] { left.data(), right.data() };
    engine.process (channels, 2, channels, 2, samples);
    left.insert (left.end(), right.begin(), right.end());
    return left;
}
}

TEST_CASE ("with PITCH, the picture shows a grain when it is heard")
{
    VisualFeed feed;
    GrainEngine engine;
    engine.setVisualFeed (&feed);
    engine.setParams ({ .sizeMs = 50, .density = 4, .positionMs = 0, .pitchSemitones = 5.0f });
    engine.prepare ({ .sampleRate = rate });
    feed.open();
    const int wait = engine.mostLatency() - 144;
    int shown = 0;
    for (int at = 0; at < wait - 480; at += 480)
    {
        run (engine, 480);
        shown += static_cast<int> (drain (feed).grains.size());
    }
    CHECK (shown == 0);
    run (engine, 960);
    shown = static_cast<int> (drain (feed).grains.size());
    CHECK (shown > 0);
    run (engine, 48000 - 480 * ((wait - 480 + 479) / 480) - 960);
    shown += static_cast<int> (drain (feed).grains.size());
    CHECK (shown < static_cast<int> (engine.grainsStarted()));
    CHECK (shown > static_cast<int> (engine.grainsStarted()) / 2);
}

TEST_CASE ("the picture receives the finished sound and every grain")
{
    VisualFeed feed;
    GrainEngine engine;
    engine.setVisualFeed (&feed);
    engine.setParams ({ .sizeMs = 50, .density = 4, .positionMs = 300, .texture = 0.5f, .mix = 0.5f });
    engine.prepare ({ .sampleRate = rate });
    feed.open();
    const int samples = 9600;
    const auto out = run (engine, samples);
    const auto heard = drain (feed);
    REQUIRE (heard.audio.size() == samples);
    for (std::size_t i = 0; i < heard.audio.size(); ++i)
        REQUIRE (heard.audio[i] == doctest::Approx (0.5f * (out[i] + out[i + samples])));

    CHECK (heard.grains.size() == engine.grainsStarted());
    float leftmost = 0, rightmost = 0;
    for (const auto& grain : heard.grains)
    {
        CHECK (grain.delaySeconds >= 0.299f);
        CHECK (grain.delaySeconds <= 0.751f);   // 300 ms, plus up to 450 ms from TEXTURE at half
        leftmost = std::min (leftmost, grain.pan);
        rightmost = std::max (rightmost, grain.pan);
    }
    CHECK (leftmost < -0.1f);
    CHECK (rightmost > 0.1f);
    CHECK (rightmost <= 0.5f);
}

TEST_CASE ("the picture receives values after modulation, in ms and overlap even in SYNC")
{
    VisualFeed feed;
    GrainEngine engine;
    engine.setVisualFeed (&feed);
    feed.open();
    EngineParams params { .pitchSemitones = 3, .texture = 0.25f, .mix = 0.5f, .sync = true,
                          .sizeNote = { 1.0 }, .densityNote = { 0.25 } };
    params.lfos[0] = { .target = ModTarget::mix, .shape = LfoShape::square, .depth = 0.25f };
    engine.setParams (params);
    engine.prepare ({ .sampleRate = rate });
    engine.setTransport ({ .bpm = 120.0 });
    run (engine, 512);
    const auto values = feed.values();
    CHECK (values.sampleRate == rate);
    CHECK (values.sizeMs == doctest::Approx (500.0f));
    CHECK (values.overlap == doctest::Approx (4.0f));
    CHECK (values.texture == doctest::Approx (0.25f));
    CHECK (values.mix == doctest::Approx (0.75f));
    CHECK (values.pitchSemitones == 3.0f);
    CHECK_FALSE (values.freeze);
    CHECK (values.stretch == 0.0f);

    params.stretch = 0.4f;
    params.lfos[0].target = ModTarget::stretch;
    engine.setParams (params);
    run (engine, 512);
    CHECK (feed.values().stretch == doctest::Approx (0.65f));
}

TEST_CASE ("the picture has sensible values before the first sound, and current ones when it opens")
{
    VisualFeed feed;
    CHECK (feed.values().sizeMs > 0.0f);
    CHECK (feed.values().overlap > 0.0f);

    GrainEngine engine;
    engine.setVisualFeed (&feed);
    EngineParams params { .sizeMs = 400, .density = 20, .texture = 0.5f, .mix = 0.7f };
    engine.setParams (params);
    engine.prepare ({ .sampleRate = 44100.0 });
    CHECK (feed.values().sampleRate == 44100.0);
    CHECK (feed.values().sizeMs == doctest::Approx (400.0f));
    CHECK (feed.values().overlap == doctest::Approx (20.0f));
    CHECK (feed.values().mix == doctest::Approx (0.7f));
    CHECK (feed.timesProcessed() == 0);

    params.sizeMs = 50;
    engine.setParams (params);
    run (engine, 48000);   // nobody watches
    CHECK (feed.values().sizeMs == doctest::Approx (50.0f));
}

TEST_CASE ("a transposed grain reports the whole delay, and a frozen one counts from the freeze point")
{
    VisualFeed feed;
    GrainEngine engine;
    engine.setVisualFeed (&feed);
    EngineParams params { .sizeMs = 50, .positionMs = 600, .pitchSemitones = 5 };
    engine.setParams (params);
    engine.prepare ({ .sampleRate = rate });
    feed.open();
    run (engine, 48000);
    auto heard = drain (feed);
    REQUIRE (! heard.grains.empty());
    for (const auto& grain : heard.grains)
        CHECK (grain.delaySeconds == doctest::Approx (0.6f).epsilon (0.001));

    params.pitchSemitones = 0;
    params.freeze = true;
    engine.setParams (params);
    run (engine, 48000);
    drain (feed);
    run (engine, 48000);
    heard = drain (feed);
    REQUIRE (! heard.grains.empty());
    CHECK (feed.values().freeze);
    for (const auto& grain : heard.grains)
    {
        CHECK (grain.delaySeconds >= 0.599f);
        CHECK (grain.delaySeconds <= 0.681f);   // plus FREEZE's 80 ms variation
    }
}

TEST_CASE ("a closed picture costs nothing, and opening it again starts from the present")
{
    VisualFeed feed;
    GrainEngine engine;
    engine.setVisualFeed (&feed);
    engine.prepare ({ .sampleRate = rate });
    run (engine, 4800);
    CHECK (drain (feed).audio.empty());

    feed.open();
    run (engine, 4800);
    feed.close();
    run (engine, 4800);
    feed.open();
    CHECK (drain (feed).audio.empty());
    CHECK (drain (feed).grains.empty());
    run (engine, 480);
    CHECK (drain (feed).audio.size() == 480);
}

TEST_CASE ("a stalled picture loses data without disturbing the sound")
{
    VisualFeed feed;
    GrainEngine watched, plain;
    watched.setVisualFeed (&feed);
    watched.prepare ({ .sampleRate = rate });
    plain.prepare ({ .sampleRate = rate });
    feed.open();
    CHECK (run (watched, 192000) == run (plain, 192000));
    CHECK (drain (feed).audio.size() <= VisualFeed::audioCapacity);
    run (watched, 480);
    CHECK (drain (feed).audio.size() == 480);
}

TEST_CASE ("the queue keeps its order between two threads")
{
    SpscQueue<int, 1024> queue;
    constexpr int count = 300000;
    std::thread writer ([&] { for (int i = 0; i < count;) i += queue.push (&i, 1); });
    int expected = 0;
    bool ordered = true;
    while (expected < count)
    {
        int values[100];
        const int n = queue.pop (values, 100);
        for (int i = 0; i < n; ++i)
            ordered = ordered && values[i] == expected++;
    }
    writer.join();
    CHECK (ordered);
}

TEST_CASE ("the picture receives what each algorithm does, after modulation and in seconds")
{
    VisualFeed feed;
    GrainEngine engine;
    engine.setVisualFeed (&feed);
    feed.open();
    EngineParams p { .positionMs = 200, .texture = 0.0f, .sync = true, .positionNote = { 0.5 } };
    p.lfos[0] = { .shape = LfoShape::square, .rateNote = { .bars = 4.0 }, .depth = 1.0f };
    p.lfos[0].amounts[static_cast<std::size_t> (ModTarget::radius)] = 0.25f;
    p.lfos[0].amounts[static_cast<std::size_t> (ModTarget::bloom)] = 0.5f;
    p.orbit = { .radius = 0.5f, .rateNote = { 4.0 }, .gapNote = { 0.5 }, .resonance = Resonance::twoThreeFour };
    p.halo = { .glow = 0.4f, .bloomNote = { 2.0 } };
    p.drift = { .wander = 0.0f, .reachNote = { 1.0 }, .rateNote = { 16.0 } };
    engine.setParams (p);
    engine.prepare ({ .sampleRate = rate });
    engine.setTransport ({ .bpm = 120.0 });
    run (engine, 512);
    CHECK (feed.algorithm().algorithm == 0.0f);

    p.algorithm = Algorithm::orbit;
    engine.setParams (p);
    run (engine, 512);
    auto now = feed.algorithm();
    CHECK (now.algorithm == static_cast<float> (Algorithm::orbit));
    CHECK (now.orbitRadius == doctest::Approx (0.75f));
    CHECK (now.orbitGapSeconds == doctest::Approx (0.25f));
    CHECK (now.resonance == 2.0f);
    CHECK (now.orbitCycle > 0.0f);
    CHECK (now.lfoCycles[0] == doctest::Approx (1024.0 / rate * 2.0 / 16.0).epsilon (0.01));
    CHECK (now.lfoValues[0] == doctest::Approx (1.0f));   // a square starts at the top
    CHECK (now.lfoValues[1] == 0.0f);

    p.algorithm = Algorithm::halo;
    engine.setParams (p);
    run (engine, 512);
    now = feed.algorithm();
    CHECK (now.glow == doctest::Approx (0.4f));
    CHECK (now.bloomSeconds == doctest::Approx (2.0f));   // twice a half note

    p.algorithm = Algorithm::drift;
    engine.setParams (p);
    float furthest = 0.0f, before = -1.0f;
    for (int i = 0; i < 750; ++i)   // eight seconds, one turn
    {
        run (engine, 512);
        now = feed.algorithm();
        furthest = std::max (furthest, now.delays[0]);
        // The speed says how fast the delay grows.
        if (before >= 0.0f)
            CHECK ((now.delays[0] - before) * rate / 512.0 == doctest::Approx (now.speeds[0]).epsilon (0.1).scale (2.0));
        before = now.delays[0];
    }
    CHECK (furthest == doctest::Approx (0.625f).epsilon (0.01));   // POSITION and three quarters of REACH, where the shared path turns back
}

TEST_CASE ("while ADV is open it receives the levels of the grains and of each satellite")
{
    VisualFeed feed;
    GrainEngine engine;
    engine.setVisualFeed (&feed);
    EngineParams p { .sizeMs = 90, .positionMs = 100, .algorithm = Algorithm::orbit };
    engine.setParams (p);
    engine.prepare ({ .sampleRate = rate });
    const auto loudest = [] (const fx::Bands& bands) { return *std::max_element (bands.begin(), bands.end()); };
    run (engine, 48000);
    CHECK (loudest (feed.heard().grains) <= fx::silence);   // closed

    feed.openGrains();
    run (engine, 48000);
    CHECK (loudest (feed.heard().grains) > -30.0f);
    for (const auto& satellite : feed.heard().satellites)
        CHECK (loudest (satellite) > -40.0f);

    p.algorithm = Algorithm::off;
    engine.setParams (p);
    run (engine, 9600);
    CHECK (loudest (feed.heard().grains) > -30.0f);
    CHECK (loudest (feed.heard().satellites[0]) <= fx::silence);
}

TEST_CASE ("each image of AFTERIMAGE comes with the levels of its own sound, also if ADV opens later")
{
    VisualFeed feed;
    GrainEngine engine;
    engine.setVisualFeed (&feed);
    EngineParams p { .algorithm = Algorithm::afterimage };
    p.afterimage = { .expose = 0.8f, .rateHz = 2.0f, .lingerMs = 20000.0f };
    engine.setParams (p);
    engine.prepare ({ .sampleRate = rate });
    // First a low note, then a high one.
    double phase = 0.0;
    const auto play = [&] (double hz, double seconds)
    {
        for (int done = 0; done < static_cast<int> (seconds * rate); done += 256)
        {
            std::array<float, 256> left, right;
            for (std::size_t i = 0; i < left.size(); ++i)
                left[i] = right[i] = 0.5f * static_cast<float> (std::sin (phase += 2.0 * std::numbers::pi * hz / rate));
            float* channels[] { left.data(), right.data() };
            engine.process (channels, 2, channels, 2, 256);
        }
    };
    play (150.0, 1.7);
    play (2000.0, 1.5);
    feed.openGrains();
    play (2000.0, 0.1);

    const auto images = feed.images();
    const auto forms = feed.heard().images;
    int low = 0, high = 0;
    for (std::size_t i = 0; i < images.size(); ++i)
    {
        if (images[i].level <= 0.0f)
            continue;
        CHECK (images[i].number > 0.0f);
        for (std::size_t k = 0; k < i; ++k)
            CHECK (images[k].number != images[i].number);
        const auto most = std::max_element (forms[i].begin(), forms[i].end());
        CHECK (*most > -30.0f);
        const auto band = static_cast<double> (most - forms[i].begin());
        low += std::abs (band - fx::bandOf (150.0)) < 1.5 ? 1 : 0;
        high += std::abs (band - fx::bandOf (2000.0)) < 1.5 ? 1 : 0;
    }
    CHECK (low >= 1);
    CHECK (high >= 1);
}
