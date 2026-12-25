#include "TestSupport.h"

#include "output/GlobalTranspose.h"

#include <doctest.h>

#include <complex>
#include <limits>

using namespace nebula;
using namespace test;

namespace
{
GrainEngine makeEngine (const EngineParams& p, EngineConfig c = {})
{
    GrainEngine e;
    e.prepare (c);
    e.setParams (p);
    e.reset();
    return e;
}
}

TEST_CASE ("neutral settings return the input, delayed by POSITION")
{
    // 4096-sample grains, one every 1024 samples, no pitch or texture: the windows sum to a constant.
    const float ms = 1000.0f / 48000.0f;
    auto e = makeEngine ({ .sizeMs = 4096 * ms, .density = 4, .positionMs = 9600 * ms });
    const auto l = tone (110, 2), r = tone (165, 2);
    const auto out = render (e, l, r, 512);
    float worst = 0.0f;
    for (std::size_t i = 20000; i < l.size(); ++i)
        worst = std::max ({ worst, std::abs (out.left[i] - l[i - 9600]), std::abs (out.right[i] - r[i - 9600]) });
    CHECK (worst < 0.001f);
}

TEST_CASE ("output is the same at every buffer size")
{
    // Few voices, so skipped grains must also be the same.
    for (int voices : { 128, 9 })
    {
        const EngineParams p { .sizeMs = 83, .density = 11.3f, .positionMs = 340, .pitchSemitones = voices == 9 ? 5.0f : 0.0f, .texture = 0.8f, .mix = 0.7f };
        const auto l = tone (110, 3), r = tone (165, 3);
        auto a = makeEngine (p, { .maxGrains = voices });
        const auto reference = render (a, l, r, 480);
        REQUIRE (rms (reference.left) > 0.01);
        for (int block : { 1, 7, 32, 64, 65, 333, 1024, 4096, 200000 })
        {
            CAPTURE (block);
            auto b = makeEngine (p, { .maxGrains = voices });
            const auto out = render (b, l, r, block);
            CHECK (out.left == reference.left);
            CHECK (out.right == reference.right);
        }
    }
}

TEST_CASE ("with PITCH, silences between notes do not make the output depend on the buffer size")
{
    auto in = tone (110, 3);
    for (std::size_t i = 0; i < in.size(); ++i)
        if (i % 40000 > 17000)
            in[i] = 0.0f;
    const EngineParams p { .sizeMs = 60, .density = 8, .pitchSemitones = 5, .mix = 1 };
    auto a = makeEngine (p);
    const auto reference = render (a, in, in, 480);
    REQUIRE (rms (reference.left) > 0.01);
    for (int block : { 1, 37, 64, 4096 })
    {
        CAPTURE (block);
        auto b = makeEngine (p);
        CHECK (render (b, in, in, block).left == reference.left);
    }
}

namespace
{
// Share of the energy within 20 Hz of a frequency, ignoring the first second.
double shareNear (const Mono& x, double hz)
{
    const double binHz = 48000.0 / static_cast<double> (x.size() - 48000);
    double near = 0.0;
    for (double f = hz - 20; f <= hz + 20; f += binHz) near += std::pow (levelAt (x, f), 2) / 2.0;
    return near / std::pow (rms (x, 48000), 2);
}
}

TEST_CASE ("PITCH transposes the whole sound by the requested interval")
{
    struct Row { float semitones; double ratio; };
    // Two notes at once, so each must move by the same ratio.
    const auto low = sine (300, 4, 48000, 0.3f), high = sine (450, 4, 48000, 0.3f);
    Mono in (low.size());
    for (std::size_t i = 0; i < in.size(); ++i) in[i] = low[i] + high[i];
    for (auto [semitones, ratio] : { Row { 12, 2.0 }, Row { -12, 0.5 }, Row { 3, 1.189207 }, Row { -5, 0.749154 } })
        for (float texture : { 0.0f, 0.7f })
        {
            CAPTURE (semitones);
            CAPTURE (texture);
            auto e = makeEngine ({ .positionMs = 400, .pitchSemitones = semitones, .texture = texture });
            const auto out = render (e, in, in, 512);
            const double lowShare = shareNear (out.left, 300 * ratio), highShare = shareNear (out.left, 450 * ratio);
            CHECK (lowShare + highShare > 0.9);
            // The timbre stays, so an octave up the higher note comes where there was little, and is quieter.
            CHECK (lowShare > 0.05);
            CHECK (highShare > 0.05);
        }
}

TEST_CASE ("PITCH moves the highs by the same interval, so a bright note stays in tune")
{
    // The two are 2:1, and must still be after the change.
    const auto low = sine (5000, 4, 48000, 0.3f), high = sine (10000, 4, 48000, 0.3f);
    Mono in (low.size());
    for (std::size_t i = 0; i < in.size(); ++i) in[i] = low[i] + high[i];
    for (float semitones : { -12.0f, -5.0f, 3.0f, 7.0f })
    {
        CAPTURE (semitones);
        const double ratio = std::pow (2.0, semitones / 12.0);
        auto e = makeEngine ({ .positionMs = 400, .pitchSemitones = semitones });
        const auto out = render (e, in, in, 512);
        // The timbre stays, so what comes far from where the sound was is quieter.
        CHECK (shareNear (out.left, 5000 * ratio) > 0.01);
        CHECK (shareNear (out.left, 10000 * ratio) > 0.01);
        CHECK (shareNear (out.left, 5000 * ratio) + shareNear (out.left, 10000 * ratio) > 0.95);
    }
}

TEST_CASE ("PITCH keeps low notes in tune, alone and two at once")
{
    // How far the phase of a note turns in half a second tells how wrong its pitch is, in cents.
    const auto centsOff = [] (const Mono& x, double hz)
    {
        const auto noteFrom = [&] (std::size_t from)
        {
            std::complex<double> sum;
            for (std::size_t i = 0; i < 24000; ++i)
                sum += (0.5 - 0.5 * std::cos (2.0 * std::numbers::pi * static_cast<double> (i) / 24000.0)) * x[from + i]
                       * std::polar (1.0, -2.0 * std::numbers::pi * hz * static_cast<double> (from + i) / 48000.0);
            return sum;
        };
        const auto before = noteFrom (120000), after = noteFrom (144000);
        CHECK (std::abs (after) > 24000.0 * 0.5 * 0.1 * 0.5);   // half of the level it came in with
        return 1200.0 * std::log2 (1.0 + std::arg (after / before) / std::numbers::pi / hz);
    };
    struct Row { double low, high; };
    for (auto [low, high] : { Row { 41.2, 0.0 }, Row { 55.0, 0.0 }, Row { 73.4, 0.0 }, Row { 55.0, 82.4 }, Row { 82.4, 123.5 } })
        for (float semitones : { -12.0f, -5.0f, -1.0f, 3.0f, 7.0f })
        {
            CAPTURE (low);
            CAPTURE (high);
            CAPTURE (semitones);
            Mono in (4 * 48000);
            for (const double hz : { low, high })
                for (int h = 1; hz > 0.0 && h <= 8; ++h)
                {
                    const auto part = sine (hz * h, 4, 48000, 0.2f / static_cast<float> (h));
                    for (std::size_t i = 0; i < in.size(); ++i) in[i] += part[i];
                }
            GlobalTranspose transpose;
            transpose.prepare (48000, 512);
            transpose.setSemitones (semitones);
            auto right = in;
            float late[512];
            for (std::size_t i = 0; i + 512 <= in.size(); i += 512)
                transpose.process (in.data() + i, right.data() + i, late, 512);
            const double ratio = std::pow (2.0, semitones / 12.0);
            CHECK (std::abs (centsOff (in, low * ratio)) <= 4.0);
            if (high > 0.0)
                CHECK (std::abs (centsOff (in, high * ratio)) <= 4.0);
        }
}

TEST_CASE ("PITCH does not move the sound in time")
{
    // A burst starting at 1 s must start one POSITION later, whether transposed or not.
    Mono in = tone (220, 3);
    std::fill (in.begin(), in.begin() + 48000, 0.0f);
    for (float semitones : { 0.0f, 3.0f, -7.0f })
    {
        CAPTURE (semitones);
        auto e = makeEngine ({ .sizeMs = 40, .positionMs = 400, .pitchSemitones = semitones });
        CHECK (e.effectivePositionMs() == doctest::Approx (400));
        const auto out = render (e, in, in, 512);
        std::size_t first = 0;
        while (first < out.left.size() && std::abs (out.left[first]) < 0.1f) ++first;
        CHECK (static_cast<double> (first) / 48000.0 == doctest::Approx (1.4).epsilon (0.03));
    }
}

TEST_CASE ("PITCH is as late as it reports, at any POSITION, and at 0 nothing is added")
{
    Mono in = tone (220, 3);
    std::fill (in.begin(), in.begin() + 48000, 0.0f);
    for (float semitones : { 0.0f, 3.0f, -12.0f, 12.0f })
    {
        CAPTURE (semitones);
        auto e = makeEngine ({ .sizeMs = 40, .positionMs = 0, .pitchSemitones = semitones });
        CHECK (e.effectivePositionMs() == 0.0f);
        CHECK (e.latency() == (semitones == 0.0f ? 144 : e.mostLatency()));
        const auto out = render (e, in, in, 512);
        std::size_t first = 0;
        while (first < out.left.size() && std::abs (out.left[first]) < 0.1f) ++first;
        CHECK (std::abs (static_cast<double> (first) / 48000.0 - 1.0) < 0.03);
    }
}

TEST_CASE ("PITCH leaves a single pure note as loud as it was")
{
    for (float semitones : { -12.0f, -5.0f, 7.0f, 12.0f })
        for (double hz : { 110.0, 1000.0, 4000.0 })
        {
            CAPTURE (semitones);
            CAPTURE (hz);
            auto x = sine (hz, 3, 48000, 0.3f), y = x;
            std::vector<float> late (x.size());
            GlobalTranspose transpose;
            transpose.prepare (48000, static_cast<int> (x.size()));
            transpose.setSemitones (semitones);
            transpose.reset();
            transpose.process (x.data(), y.data(), late.data(), static_cast<int> (x.size()));
            const Mono end { x.begin() + 48000, x.begin() + 96000 };
            CHECK (std::abs (20.0 * std::log10 (rms (end) / (0.3 / std::numbers::sqrt2))) < 2.0);
        }
}

TEST_CASE ("PITCH keeps the timbre in place, and the level")
{
    // A noise that is loud in the lows and quiet in the highs, as most sounds are.
    const auto noise = [] {
        Mono x (6 * 48000);
        std::uint32_t seed = 1;
        float low = 0.0f;
        for (auto& v : x)
        {
            seed = seed * 1664525u + 1013904223u;
            low += 0.05f * (static_cast<float> (seed >> 8) / 8388608.0f - 1.0f - low);
            v = low;
        }
        return x;
    }();
    // The level between two frequencies, by a chain of simple filters, in dB.
    const auto level = [] (const Mono& x, double from, double to)
    {
        double low[2] {}, high[2] {}, sum = 0.0;
        const double a = 1.0 - std::exp (-2.0 * std::numbers::pi * to / 48000.0), b = 1.0 - std::exp (-2.0 * std::numbers::pi * from / 48000.0);
        for (std::size_t i = 0; i < x.size(); ++i)
        {
            low[0] += a * (x[i] - low[0]);
            low[1] += a * (low[0] - low[1]);
            high[0] += b * (low[1] - high[0]);
            const double first = low[1] - high[0];
            high[1] += b * (first - high[1]);
            if (i > 96000)
                sum += (first - high[1]) * (first - high[1]);
        }
        return 10.0 * std::log10 (sum);
    };
    for (float semitones : { -12.0f, -5.0f, 7.0f, 12.0f })
    {
        CAPTURE (semitones);
        auto x = noise, y = noise;
        std::vector<float> late (x.size());
        GlobalTranspose transpose;
        transpose.prepare (48000, static_cast<int> (x.size()));
        transpose.setSemitones (semitones);
        transpose.reset();
        transpose.process (x.data(), y.data(), late.data(), static_cast<int> (x.size()));
        for (auto [from, to] : { std::pair { 200.0, 400.0 }, std::pair { 800.0, 1600.0 }, std::pair { 3000.0, 6000.0 } })
        {
            CAPTURE (from);
            CHECK (std::abs (level (x, from, to) - level (noise, from, to)) < 3.0);
        }
    }
}

TEST_CASE ("turning PITCH on and back to 0 makes no click, and the dry sound stays with the processed one")
{
    // Dry and processed are the same constant here, so any gap between them or a click shows.
    for (const bool plays : { false, true })
    {
        CAPTURE (plays);
        auto e = makeEngine ({ .sizeMs = 100, .density = 8, .positionMs = 0, .mix = 0.0f });
        const auto in = sine (110, 8);
        const auto out = renderLate (e, in, in, 512, [&] (GrainEngine& g, std::size_t at)
        {
            g.setTransport ({ .bpm = 120, .playing = plays, .position = static_cast<double> (at) / 24000.0 });
            g.setParams ({ .sizeMs = 100, .density = 8, .positionMs = 0, .pitchSemitones = at >= 48000 && at < 96000 ? 7.0f : 0.0f, .mix = 0.0f });
        });
        float step = 0.0f, inStep = 0.0f;
        for (std::size_t i = 1; i < in.size(); ++i)
        {
            step = std::max (step, std::abs (out.left[i] - out.left[i - 1]));
            inStep = std::max (inStep, std::abs (in[i] - in[i - 1]));
        }
        CHECK (step < 1.5f * inStep);
        // Once PITCH is back at 0 the sound is late only while the song plays.
        CHECK (e.latency() == (plays ? e.mostLatency() : 144));
        const auto late = static_cast<std::size_t> (e.latency());
        for (std::size_t i = 7 * 48000; i < in.size(); ++i)
            if (out.left[i] != in[i - late])
            {
                CHECK (i == 0);
                break;
            }
    }
}

TEST_CASE ("with PITCH, CLEAN LOW leaves no gap in the bass when it is switched on or off")
{
    const Mono in = sine (60, 6, 48000.0, 0.3f);
    EngineParams p { .sizeMs = 200, .density = 8, .positionMs = 0, .pitchSemitones = 5.0f };
    auto e = makeEngine (p);
    const auto out = render (e, in, in, 512, [&p] (GrainEngine& engine, std::size_t at)
    {
        p.cleanLowHz = at >= 96000 && at < 192000 ? 200.0f : 0.0f;
        engine.setParams (p);
    });
    for (double from = 1.5; from < 5.5; from += 0.05)
    {
        CAPTURE (from);
        double sum = 0.0;
        for (int i = 0; i < 4800; ++i)
            sum += std::pow (out.left[static_cast<std::size_t> (from * 48000.0) + static_cast<std::size_t> (i)], 2.0);
        CHECK (10.0 * std::log10 (sum / 4800.0 / 0.045) > -9.0);
    }
}

TEST_CASE ("PITCH does not transpose the dry signal")
{
    const auto in = sine (300, 4);
    auto e = makeEngine ({ .pitchSemitones = 5, .mix = 0 });
    CHECK (render (e, in, in, 512).left == in);
}

TEST_CASE ("DENSITY sets how many grains overlap")
{
    for (float density : { 1.0f, 8.0f, 32.0f })
        for (float texture : { 0.0f, 1.0f })
        {
            CAPTURE (density);
            CAPTURE (texture);
            auto e = makeEngine ({ .sizeMs = 100, .density = density, .texture = texture });
            const auto in = tone (110, 40);
            render (e, in, in, 512);
            // 40 seconds of 100 ms grains. Random spacing alone varies the count by about 3%.
            CHECK (static_cast<double> (e.grainsStarted()) == doctest::Approx (density * 400).epsilon (0.08));
        }
}

TEST_CASE ("SIZE sets how long each grain sounds")
{
    for (float size : { 50.0f, 400.0f })
    {
        // Half a grain of overlap on average, so each grain is followed by an equal silence.
        auto e = makeEngine ({ .sizeMs = size, .density = 0.5f });
        const Mono in (96000, 0.5f);
        const auto out = render (e, in, in, 512);
        std::size_t longest = 0, run = 0;
        for (std::size_t i = 48000; i < out.left.size(); ++i)
        {
            run = std::abs (out.left[i]) > 1.0e-7f ? run + 1 : 0;
            longest = std::max (longest, run);
        }
        CHECK (static_cast<double> (longest) / 48.0 == doctest::Approx (size).epsilon (0.02));
    }
}

TEST_CASE ("TEXTURE widens the stereo image and is mono-focused at zero")
{
    const auto in = tone (110, 4);
    auto sideLevel = [&] (float texture)
    {
        auto e = makeEngine ({ .density = 6, .texture = texture });
        const auto out = render (e, in, in, 512);
        Mono side (in.size());
        for (std::size_t i = 0; i < in.size(); ++i) side[i] = out.left[i] - out.right[i];
        return rms (side);
    };
    CHECK (sideLevel (0.0f) == 0.0);
    CHECK (sideLevel (0.3f) > 0.001);
    CHECK (sideLevel (1.0f) > 2.0 * sideLevel (0.3f));
}

TEST_CASE ("MIX at zero is the untouched input")
{
    auto e = makeEngine ({ .texture = 1, .mix = 0 });
    const auto l = tone (110, 1), r = tone (165, 1);
    const auto out = render (e, l, r, 512);
    CHECK (out.left == l);
    CHECK (out.right == r);
}

TEST_CASE ("no clicks when every control jumps while playing")
{
    // A 100 Hz sine moves at most 0.0065 per sample, or 0.013 an octave up. A click is far larger.
    const auto in = sine (100, 12);
    auto e = makeEngine ({});
    const auto out = render (e, in, in, 480, [] (GrainEngine& g, std::size_t pos)
    {
        const auto step = pos / 4800;
        g.setParams ({ .sizeMs = step % 2 ? 40.0f : 600.0f,
                       .density = step % 3 ? 3.0f : 24.0f,
                       .positionMs = step % 5 ? 0.0f : 3000.0f,
                       .pitchSemitones = static_cast<float> (static_cast<int> (step % 25) - 12),
                       .texture = step % 4 ? 0.2f : 1.0f,
                       .mix = step % 2 ? 1.0f : 0.3f });
    });
    CHECK (rms (out.left) > 0.05);
    CHECK (largestStep (out.left) < 0.06f);
    CHECK (largestStep (out.right) < 0.06f);
}

TEST_CASE ("a grain stays inside a short buffer")
{
    const auto in = sine (100, 6);
    auto e = makeEngine ({ .sizeMs = 400, .density = 2, .positionMs = 60000, .texture = 1 }, { .bufferSeconds = 1.0 });
    // The buffer holds 1365 ms.
    CHECK (e.effectivePositionMs() < 1365.0f);
    CHECK (e.effectivePositionMs() > 1300.0f);
    const auto out = render (e, in, in, 512);
    CHECK (rms (out.left) > 0.02);
    CHECK (largestStep (out.left) < 0.03f);
}

TEST_CASE ("level stays close to the input across settings")
{
    const auto in = tone (110, 6);
    for (float density : { 2.0f, 8.0f, 64.0f })
        for (float pitch : { -12.0f, 0.0f, 0.3f, 7.0f })
            for (float texture : { 0.0f, 0.3f, 1.0f })
            {
                CAPTURE (density);
                CAPTURE (pitch);
                CAPTURE (texture);
                auto e = makeEngine ({ .sizeMs = 150, .density = density, .positionMs = 500, .pitchSemitones = pitch, .texture = texture });
                const auto out = render (e, in, in, 512);
                const double both = std::sqrt (0.5 * (std::pow (rms (out.left, 48000), 2) + std::pow (rms (out.right, 48000), 2)));
                const double db = 20.0 * std::log10 (both / rms (in, 48000));
                CHECK (db > -7.0);
                CHECK (db < 4.0);
            }
}

TEST_CASE ("wet output never exceeds full scale")
{
    const auto in = sine (100, 3, 48000, 4.0f);
    auto e = makeEngine ({ .density = 40, .texture = 0.5f });
    const auto out = render (e, in, in, 512);
    CHECK (peak (out.left) <= 1.0f);
    CHECK (peak (out.left) > 0.5f);
}

TEST_CASE ("a full voice pool skips grains instead of failing")
{
    auto e = makeEngine ({ .sizeMs = 500, .density = 100 }, { .maxGrains = 16 });
    const auto in = sine (100, 2);
    int most = 0;
    const auto out = render (e, in, in, 64, [&] (GrainEngine& g, std::size_t) { most = std::max (most, g.activeGrains()); });
    CHECK (most == 16);
    CHECK (largestStep (out.left) < 0.06f);
}

TEST_CASE ("bad samples from another plugin do not persist")
{
    auto e = makeEngine ({});
    auto in = tone (110, 1);
    in[1000] = std::numeric_limits<float>::quiet_NaN();
    in[2000] = std::numeric_limits<float>::infinity();
    const auto out = render (e, in, in, 512);
    CHECK (std::all_of (out.left.begin(), out.left.end(), [] (float v) { return std::isfinite (v); }));
}

TEST_CASE ("bad parameter values are limited to a safe range")
{
    const float nan = std::numeric_limits<float>::quiet_NaN();
    for (float bad : { nan, -1.0e9f, 1.0e9f })
    {
        auto e = makeEngine ({ bad, bad, bad, bad, bad, bad });
        const auto in = tone (110, 1);
        const auto out = render (e, in, in, 512);
        CHECK (std::all_of (out.left.begin(), out.left.end(), [] (float v) { return std::isfinite (v) && std::abs (v) <= 1.5f; }));
    }
}

TEST_CASE ("a render can be repeated, and the seed changes it")
{
    const EngineParams p { .texture = 1 };
    const auto in = tone (110, 2);
    auto e = makeEngine (p);
    const auto first = render (e, in, in, 512);
    e.reset();
    CHECK (render (e, in, in, 512).left == first.left);
    auto other = makeEngine (p, { .seed = 2 });
    CHECK (render (other, in, in, 512).left != first.left);
}

TEST_CASE ("timing is the same at other sample rates")
{
    for (double rate : { 44100.0, 96000.0, 192000.0 })
    {
        CAPTURE (rate);
        auto e = makeEngine ({ .sizeMs = 100, .density = 4, .positionMs = 250 }, { .sampleRate = rate });
        Mono in = tone (110, 2, rate);
        std::fill (in.begin(), in.begin() + static_cast<std::ptrdiff_t> (rate), 0.0f);
        const auto out = render (e, in, in, 512);
        std::size_t first = 0;
        while (first < out.left.size() && std::abs (out.left[first]) < 1.0e-4f) ++first;
        CHECK (static_cast<double> (first) / rate == doctest::Approx (1.25).epsilon (0.005));
    }
}

TEST_CASE ("mono input, mono output and in-place processing")
{
    const EngineParams p { .texture = 1 };
    const auto in = tone (110, 1);
    auto a = makeEngine (p);
    const auto stereo = test::renderLate (a, in, in, 512);

    auto b = makeEngine (p);
    Mono l (in.size()), r (in.size());
    const float* src[] { in.data() };
    float* dst[] { l.data(), r.data() };
    b.process (src, 1, dst, 2, static_cast<int> (in.size()));
    CHECK (l == stereo.left);
    CHECK (r == stereo.right);

    auto c = makeEngine (p);
    Mono il = in, ir = in;
    float* both[] { il.data(), ir.data() };
    c.process (both, 2, both, 2, static_cast<int> (in.size()));
    CHECK (il == stereo.left);
    CHECK (ir == stereo.right);

    auto d = makeEngine (p);
    Mono m (in.size());
    float* one[] { m.data() };
    d.process (src, 1, one, 1, static_cast<int> (in.size()));
    CHECK (rms (m) > 0.05);
}

TEST_CASE ("a little TEXTURE does not make the sound drop")
{
    const auto in = tone (110, 10);
    const auto level = [&] (float texture) {
        auto e = makeEngine ({ .density = 8, .texture = texture });
        return rms (render (e, in, in, 512).left, 96000);
    };
    const double regular = level (0);
    for (float texture : { 0.01f, 0.03f, 0.06f, 0.12f, 0.25f })
    {
        CAPTURE (texture);
        CHECK (std::abs (20.0 * std::log10 (level (texture) / regular)) < 3.0);
    }
}

TEST_CASE ("MIX keeps the level halfway between the dry and the processed sound")
{
    Random random;
    random.seed (3);
    Mono in (6 * 48000);
    for (auto& x : in)
        x = 0.2f * (2.0f * random.next() - 1.0f);
    const auto levelAt = [&] (float mix)
    {
        auto e = makeEngine ({ .sizeMs = 100, .density = 4, .positionMs = 700, .mix = mix });
        const auto out = render (e, in, in, 512).left;
        return 20.0 * std::log10 (rms ({ out.begin() + 3 * 48000, out.end() }));
    };
    const double dry = levelAt (0.0f), wet = levelAt (1.0f);
    for (float mix : { 0.25f, 0.5f, 0.75f })
    {
        CAPTURE (mix);
        CHECK (levelAt (mix) > std::min (dry, wet) - 0.5);
        CHECK (levelAt (mix) < std::max (dry, wet) + 0.5);
    }
}

TEST_CASE ("two loud sounds meeting halfway through MIX stay below full scale")
{
    const auto in = sine (200, 4, 48000, 0.95f);
    auto e = makeEngine ({ .sizeMs = 100, .density = 4, .positionMs = 0, .mix = 0.5f });
    const auto out = render (e, in, in, 512).left;
    float loudest = 0.0f;
    for (float x : out)
        loudest = std::max (loudest, std::abs (x));
    CHECK (loudest > 0.8f);
    CHECK (loudest <= 1.0f);
}

TEST_CASE ("a grain sounds the same in one piece as sample by sample")
{
    CaptureBuffer recording;
    recording.prepare (1024);
    Random random;
    for (int i = 0; i < 1024; ++i)
        recording.write (i, random.next() - 0.5f, random.next() - 0.5f);
    for (const bool backwards : { false, true })
        for (const float peak : { 0.02f, 0.5f, 0.9f })
            for (const int stopsAt : { -1, 200, 600 })
            {
                CAPTURE (backwards);
                CAPTURE (peak);
                CAPTURE (stopsAt);
                // Goes around the end of the recording.
                Grain whole { .startTime = 700, .length = 700, .gainLeft = 0.5f, .gainRight = 0.8f, .backwards = backwards, .peak = peak };
                auto single = whole;
                std::vector<float> left (1000), right (1000), oneLeft (1000), oneRight (1000);
                const auto play = [&] (int from, int to)
                {
                    whole.render (recording, left.data() + from, right.data() + from, to - from);
                    for (int i = from; i < to; ++i)
                        if (single.active())
                            single.render (recording, oneLeft.data() + i, oneRight.data() + i, 1);
                };
                play (0, std::max (0, stopsAt));
                if (stopsAt >= 0)
                {
                    whole.stopEarly();
                    single.stopEarly();
                }
                play (std::max (0, stopsAt), 1000);
                CHECK (left == oneLeft);
                CHECK (right == oneRight);
                CHECK_FALSE (whole.active());
                const int end = stopsAt < 0 ? 700 : std::min (700, stopsAt + Grain::fadeLength);
                CHECK (std::all_of (left.begin() + end, left.end(), [] (float x) { return x == 0.0f; }));
                CHECK (std::any_of (left.begin() + end - 20, left.begin() + end, [] (float x) { return x != 0.0f; }));
            }
}
