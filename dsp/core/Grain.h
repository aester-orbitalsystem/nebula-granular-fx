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
    bool placed = false;     // uses the values below for VOID
    bool backwards = false;  // reads the same excerpt from its end to its start
    int satellite = -1;      // which of ORBIT's satellites carries it, or none
    // VOID places a grain: some of each channel goes to the other one, and distance makes it duller.
    float crossLeft = 0.0f, crossRight = 0.0f;
    float brightness = 1.0f;
    float lowLeft = 0.0f, lowRight = 0.0f;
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
        const int n = std::min (numSamples, length - age);
        const double windowStep = 1.0 / length;
        const std::int64_t first = backwards ? startTime + length - 1 : startTime;
        const std::int64_t step = backwards ? -1 : 1;
        for (int i = 0; i < n; ++i, ++age)
        {
            float w = window (age * windowStep);
            if (fadeRemaining > 0)
            {
                w *= static_cast<float> (fadeRemaining) / fadeLength;
                if (--fadeRemaining == 0)
                {
                    length = 0;
                    return;
                }
            }
            const float l = source.readLeft (first + step * age) * w;
            const float r = source.readRight (first + step * age) * w;
            if (! placed)
            {
                left[i] += l * gainLeft;
                right[i] += r * gainRight;
                continue;
            }
            lowLeft += brightness * (l * gainLeft + r * crossLeft - lowLeft);
            lowRight += brightness * (r * gainRight + l * crossRight - lowRight);
            left[i] += lowLeft;
            right[i] += lowRight;
        }
    }
};

} // namespace nebula
