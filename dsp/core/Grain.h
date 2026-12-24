#pragma once

#include "CaptureBuffer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>

namespace nebula
{

// Hann window, read by position from 0 to 1. Overlapping copies sum to a constant level.
class WindowTable
{
public:
    static constexpr int size = 4096;

    WindowTable()
    {
        for (int i = 0; i <= size + 1; ++i)
            values[static_cast<std::size_t> (i)] =
                static_cast<float> (0.5 - 0.5 * std::cos (2.0 * std::numbers::pi * i / size));
    }

    float at (double phase) const
    {
        const double x = phase * size;
        const auto i = static_cast<std::size_t> (x);
        const float t = static_cast<float> (x - static_cast<double> (i));
        return values[i] + t * (values[i + 1] - values[i]);
    }

private:
    std::array<float, size + 2> values {};
};

inline const WindowTable hannWindow;

// Where the window of a grain is loudest. shape is from -1, a swell, to 1, an attack of at least 3 ms.
inline float windowPeak (float shape, double lengthMs)
{
    const double sharpest = std::min (0.5, 3.0 / lengthMs);
    const auto edge = static_cast<float> (0.5 * std::pow (sharpest / 0.5, std::abs (static_cast<double> (shape))));
    return shape < 0.0f ? 1.0f - edge : edge;
}

// One short, windowed excerpt of the recording, always at its original speed.
// Its settings are fixed when it starts.
struct Grain
{
    static constexpr int fadeLength = 256;

    std::int64_t startTime = 0;
    int length = 0;
    int age = 0;
    int fadeRemaining = 0;   // above zero while the grain is being stopped early
    float gainLeft = 1.0f;
    float gainRight = 1.0f;
    bool readsHeld = false;
    bool backwards = false;  // reads the same excerpt from its end to its start
    int satellite = -1;      // which of ORBIT's satellites carries it, or none
    float peak = 0.5f;       // where the window is loudest: 0 = at the start, 1 = at the end

    // Two halves of a Hann window, one squeezed and one stretched. Mean and energy stay the same.
    float window (double phase) const
    {
        const double p = static_cast<double> (peak);
        return hannWindow.at (phase < p ? 0.5 * phase / p : 0.5 + 0.5 * (phase - p) / (1.0 - p));
    }

    bool active() const { return age < length; }

    void stopEarly()
    {
        if (fadeRemaining == 0)
            fadeRemaining = fadeLength;
    }

    void render (const CaptureBuffer& source, float* left, float* right, int numSamples)
    {
        for (int done = 0; done < numSamples && active(); done += most)
            renderPart (source, left + done, right + done, std::min ({ numSamples - done, length - age, most }));
    }

    // Adds what the grain will play from "later" samples on, one sample out of step, without its gain. envelope gets
    // its window.
    void addAhead (const CaptureBuffer& source, int later, int step, int n, float* left, float* right, float* envelope) const
    {
        const double p = static_cast<double> (peak);
        for (int done = 0; done < n; done += most)
        {
            const int together = std::min (most, n - done);
            const int from = age + later + done * step;
            std::array<double, static_cast<std::size_t> (most)> place;
            for (int i = 0; i < together; ++i)
                place[static_cast<std::size_t> (i)] = static_cast<double> (from + i * step) / length;
            Part level, l, r;
            shapeWindow (place, together, p, level);
            source.readEvery (startTime + from, step, together, l.data(), r.data());
            for (std::size_t i = 0; i < static_cast<std::size_t> (together); ++i)
            {
                left[static_cast<std::size_t> (done) + i] += level[i] * l[i];
                right[static_cast<std::size_t> (done) + i] += level[i] * r[i];
                envelope[static_cast<std::size_t> (done) + i] += level[i];
            }
        }
    }

private:
    static constexpr int most = 32;
    using Part = std::array<float, static_cast<std::size_t> (most)>;

    // In short loops, one step of the work after the other, because that is quicker than sample by sample.
    void renderPart (const CaptureBuffer& source, float* left, float* right, int n)
    {
        const auto count = static_cast<std::size_t> (n);
        const std::int64_t first = backwards ? startTime + length - 1 - age : startTime + age;
        Part level, l, r;
        windows (level, n);
        if (fadeRemaining > 0)
            fadeOut (level, n);
        if (backwards)
            for (std::size_t i = 0; i < count; ++i)
            {
                l[i] = source.readLeft (first - static_cast<std::int64_t> (i));
                r[i] = source.readRight (first - static_cast<std::int64_t> (i));
            }
        else
            source.read (first, n, l.data(), r.data());
        for (std::size_t i = 0; i < count; ++i)
        {
            left[i] += l[i] * level[i] * gainLeft;
            right[i] += r[i] * level[i] * gainRight;
        }
        age += n;
    }

    // The same as window (age / length) for each of the next n samples.
    void windows (Part& level, int n) const
    {
        const double step = 1.0 / length, p = static_cast<double> (peak);
        std::array<double, static_cast<std::size_t> (most)> place;
        for (int i = 0; i < n; ++i)
            place[static_cast<std::size_t> (i)] = (age + i) * step;
        shapeWindow (place, n, p, level);
    }

    // The same as window (place) for each of the first n places, which rise.
    static void shapeWindow (std::array<double, static_cast<std::size_t> (most)>& place, int n, double p, Part& level)
    {
        const auto end = place.begin() + n;
        if (p == 0.5)   // both halves are the window as it is
        {
            std::transform (place.begin(), end, level.begin(), [] (double x) { return hannWindow.at (x); });
            return;
        }
        const auto falling = place.front() >= p ? place.begin() : *(end - 1) < p ? end : std::find_if (place.begin(), end, [p] (double x) { return x >= p; });
        std::transform (place.begin(), falling, place.begin(), [p] (double x) { return 0.5 * x / p; });
        std::transform (falling, end, falling, [p] (double x) { return 0.5 + 0.5 * (x - p) / (1.0 - p); });
        std::transform (place.begin(), end, level.begin(), [] (double x) { return hannWindow.at (x); });
    }

    // Stopped early, the grain ends as soon as nothing is left of it.
    void fadeOut (Part& level, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            auto& now = level[static_cast<std::size_t> (i)];
            if (fadeRemaining == 0)
            {
                now = 0.0f;
                continue;
            }
            now *= static_cast<float> (fadeRemaining) / fadeLength;
            if (--fadeRemaining == 0)
            {
                now = 0.0f;
                length = 0;
            }
        }
    }
};

} // namespace nebula
