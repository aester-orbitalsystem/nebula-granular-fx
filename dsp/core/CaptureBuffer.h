#pragma once

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace nebula
{

// Circular stereo recording addressed by absolute sample time, so readers never handle wrapping.
class CaptureBuffer
{
public:
    void prepare (std::size_t minimumFrames)
    {
        const auto frames = std::bit_ceil (minimumFrames);
        mask = static_cast<std::int64_t> (frames) - 1;
        left.assign (frames, 0.0f);
        right.assign (frames, 0.0f);
        written = 0;
    }

    void clear()
    {
        std::fill (left.begin(), left.end(), 0.0f);
        std::fill (right.begin(), right.end(), 0.0f);
        written = 0;
    }

    void write (float l, float r)
    {
        // One bad sample from another plugin would otherwise be replayed by every grain.
        const auto i = static_cast<std::size_t> (written & mask);
        left[i] = std::isfinite (l) ? l : 0.0f;
        right[i] = std::isfinite (r) ? r : 0.0f;
        ++written;
    }

    std::int64_t samplesWritten() const { return written; }
    std::int64_t capacity() const { return mask + 1; }

    // Cubic Hermite read at time + fraction.
    void read (std::int64_t time, float fraction, float& l, float& r) const
    {
        const auto a = static_cast<std::size_t> ((time - 1) & mask);
        const auto b = static_cast<std::size_t> (time & mask);
        const auto c = static_cast<std::size_t> ((time + 1) & mask);
        const auto d = static_cast<std::size_t> ((time + 2) & mask);
        l = hermite (left[a], left[b], left[c], left[d], fraction);
        r = hermite (right[a], right[b], right[c], right[d], fraction);
    }

private:
    static float hermite (float a, float b, float c, float d, float t)
    {
        const float c1 = 0.5f * (c - a);
        const float c2 = a - 2.5f * b + 2.0f * c - 0.5f * d;
        const float c3 = 0.5f * (d - a) + 1.5f * (b - c);
        return ((c3 * t + c2) * t + c1) * t + b;
    }

    std::vector<float> left, right;
    std::int64_t mask = 0;
    std::int64_t written = 0;
};

} // namespace nebula
