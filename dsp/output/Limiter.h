#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace nebula
{

// Safety limiter: nothing leaves above full scale. It sees peaks coming, because the sound leaves latency()
// samples late, so the gain moves around a peak in a smooth curve instead of cutting its top off. Below full scale
// the sound passes unchanged.
class Limiter
{
public:
    void prepare (double sampleRate)
    {
        half = std::max (1, static_cast<int> (0.5 * lookaheadSeconds * sampleRate));
        window = latency() + 1 + static_cast<int> (holdSeconds * sampleRate);
        release = std::exp (-1.0 / (releaseSeconds * sampleRate));
        const auto frames = static_cast<std::size_t> (latency());
        left.resize (frames);
        right.resize (frames);
        first.resize (static_cast<std::size_t> (half));
        second.resize (static_cast<std::size_t> (half) + 1);
        peaks.resize (static_cast<std::size_t> (window) + 1);
        reset();
    }

    void reset()
    {
        std::fill (left.begin(), left.end(), 0.0f);
        std::fill (right.begin(), right.end(), 0.0f);
        time = 0;
        oldest = newest = 0;
        at = 0;
        rest();
    }

    int latency() const { return 2 * half; }

    // While limits is false the sound only waits, and a gain already lowered comes back.
    void process (float& l, float& r, bool limits = true)
    {
        const float peak = limits ? std::max (std::abs (l), std::abs (r)) : 0.0f;
        std::swap (l, left[at]);
        std::swap (r, right[at]);
        at = at + 1 == left.size() ? 0 : at + 1;

        follow (peak);
        ++time;
        if (envelope <= 1.0)
        {
            if (sinceRest > latency())
                return;
            if (++sinceRest > latency())
                return rest();
        }
        else
            sinceRest = 0;

        // Two means in a row make a smooth curve that has fully arrived when the peak leaves.
        const double wanted = 1.0 / envelope;
        const double mean = averaged (first, atFirst, sumFirst, wanted);
        const double gain = averaged (second, atSecond, sumSecond, mean);
        l = static_cast<float> (l * gain);
        r = static_cast<float> (r * gain);
        if (limits)   // only takes care of rounding
        {
            l = std::clamp (l, -1.0f, 1.0f);
            r = std::clamp (r, -1.0f, 1.0f);
        }
    }

private:
    static constexpr double lookaheadSeconds = 0.0015;
    static constexpr double holdSeconds = 0.012;   // keeps the gain still within one wave of a low note
    static constexpr double releaseSeconds = 0.1;

    struct Peak
    {
        std::int64_t time = 0;
        float value = 0.0f;
    };

    void rest()
    {
        envelope = 1.0;
        std::fill (first.begin(), first.end(), 1.0);
        std::fill (second.begin(), second.end(), 1.0);
        sumFirst = static_cast<double> (first.size());
        sumSecond = static_cast<double> (second.size());
        atFirst = atSecond = 0;
        sinceRest = latency() + 1;
    }

    // The largest peak of the window, then a slow fall. Only peaks above full scale are kept, each one only
    // until a larger one comes.
    void follow (float peak)
    {
        const auto before = [this] (std::size_t i) { return i == 0 ? peaks.size() - 1 : i - 1; };
        if (oldest != newest && peaks[oldest].time <= time - window)
            oldest = oldest + 1 == peaks.size() ? 0 : oldest + 1;
        if (peak > 1.0f)
        {
            while (oldest != newest && peaks[before (newest)].value <= peak)
                newest = before (newest);
            peaks[newest] = { time, peak };
            newest = newest + 1 == peaks.size() ? 0 : newest + 1;
        }
        const double highest = oldest != newest ? static_cast<double> (peaks[oldest].value) : 1.0;
        const double fallen = 1.0 + release * (envelope - 1.0);
        envelope = std::max (highest, fallen < 1.00001 ? 1.0 : fallen);
    }

    static double averaged (std::vector<double>& values, std::size_t& next, double& sum, double value)
    {
        sum += value - values[next];
        values[next] = value;
        next = next + 1 == values.size() ? 0 : next + 1;
        return sum / static_cast<double> (values.size());
    }

    int half = 1, window = 1;
    double release = 0.0, envelope = 1.0;
    std::vector<float> left, right;    // the sound on its way
    std::size_t at = 0;
    std::vector<Peak> peaks;           // a ring, from the oldest and largest to the newest and smallest
    std::size_t oldest = 0, newest = 0;
    std::int64_t time = 0;
    std::vector<double> first, second;
    std::size_t atFirst = 0, atSecond = 0;
    double sumFirst = 1.0, sumSecond = 1.0;
    int sinceRest = 0;
};

} // namespace nebula
