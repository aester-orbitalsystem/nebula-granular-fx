#pragma once

#include <algorithm>
#include <bit>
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
        const auto frames = std::bit_ceil (std::max<std::size_t> (minimumFrames, 1024));
        mask = static_cast<std::int64_t> (frames) - 1;
        left.assign (frames, 0.0f);
        right.assign (frames, 0.0f);
    }

    void clear()
    {
        std::fill (left.begin(), left.end(), 0.0f);
        std::fill (right.begin(), right.end(), 0.0f);
    }

    // Clears the times from "from" up to, but not including, "to".
    void clear (std::int64_t from, std::int64_t to)
    {
        while (from < to)
        {
            const auto i = index (from);
            const auto n = std::min (static_cast<std::size_t> (to - from), left.size() - i);
            std::fill_n (left.data() + i, n, 0.0f);
            std::fill_n (right.data() + i, n, 0.0f);
            from += static_cast<std::int64_t> (n);
        }
    }

    std::int64_t capacity() const { return mask + 1; }

    void write (std::int64_t time, float l, float r)
    {
        left[index (time)] = l;
        right[index (time)] = r;
    }

    float readLeft (std::int64_t time) const { return left[index (time)]; }
    float readRight (std::int64_t time) const { return right[index (time)]; }

    // Reads n samples from "from" on.
    void read (std::int64_t from, int n, float* l, float* r) const
    {
        for (int done = 0; done < n;)
        {
            const auto i = index (from + done);
            const auto together = std::min (static_cast<std::size_t> (n - done), left.size() - i);
            std::copy_n (left.data() + i, together, l + done);
            std::copy_n (right.data() + i, together, r + done);
            done += static_cast<int> (together);
        }
    }

    // Reads n samples, one out of every step.
    void readEvery (std::int64_t from, int step, int n, float* l, float* r) const
    {
        const auto first = index (from), last = first + static_cast<std::size_t> (n - 1) * static_cast<std::size_t> (step);
        for (int i = 0; i < n; ++i)
        {
            const auto k = last < left.size() ? first + static_cast<std::size_t> (i) * static_cast<std::size_t> (step) : index (from + i * step);
            l[i] = left[k];
            r[i] = right[k];
        }
    }

    // Copies the times from "from" up to, but not including, "to". Both buffers must be the same size.
    void copyFrom (const CaptureBuffer& source, std::int64_t from, std::int64_t to)
    {
        while (from < to)
        {
            const auto i = index (from);
            const auto n = std::min (static_cast<std::size_t> (to - from), left.size() - i);
            std::copy_n (source.left.data() + i, n, left.data() + i);
            std::copy_n (source.right.data() + i, n, right.data() + i);
            from += static_cast<std::int64_t> (n);
        }
    }

private:
    std::size_t index (std::int64_t time) const { return static_cast<std::size_t> (time & mask); }

    std::vector<float> left, right;
    std::int64_t mask = 0;
};

} // namespace nebula
