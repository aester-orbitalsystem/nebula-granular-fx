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

// One short, windowed read from the capture buffer. Its settings are fixed when it starts.
struct Grain
{
    std::int64_t startTime = 0;
    double startFraction = 0.0;
    double rate = 1.0;
    int length = 0;
    int age = 0;
    float gainLeft = 1.0f;
    float gainRight = 1.0f;

    bool active() const { return age < length; }

    void render (const CaptureBuffer& source, float* left, float* right, int numSamples)
    {
        const int n = std::min (numSamples, length - age);
        const double windowStep = 1.0 / length;
        for (int i = 0; i < n; ++i, ++age)
        {
            // Computed from the age rather than accumulated, so long grains do not drift.
            const double offset = startFraction + age * rate;
            const auto whole = static_cast<std::int64_t> (offset);
            float l, r;
            source.read (startTime + whole, static_cast<float> (offset - static_cast<double> (whole)), l, r);
            const float w = hannWindow.at (age * windowStep);
            left[i] += l * w * gainLeft;
            right[i] += r * w * gainRight;
        }
    }
};

} // namespace nebula
