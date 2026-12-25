#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <utility>
#include <vector>

namespace nebula
{

// CLEAN LOW: leaves the lows of the input as they are, at any MIX, and lets the grains work only above them.
//
// The two sides of a Linkwitz-Riley crossover, 24 dB per octave, add up to the same level at every frequency. The
// upper side is made of two equal filters. The dry sound goes through both. The processed sound takes the first before
// the grains, so that no low is transposed or smeared upwards, and the second after the effects, so that nothing they
// make lands on the clean lows, and so that what FREEZE holds follows at once. Off, everything passes unchanged.
class CleanLow
{
public:
    static constexpr float lowestHz = 20.0f, highestHz = 500.0f;
    static constexpr int maxBlock = 64;

    struct Pair { float left = 0.0f, right = 0.0f; };
    struct Parts
    {
        Pair grains;   // what is recorded
        Pair dry;      // what MIX turns down
        Pair low;      // what always passes
    };

    // The processed sound can come so many samples later than usual: then its lows are cut that much later too.
    void prepare (double newSampleRate, int latest)
    {
        sampleRate = newSampleRate;
        past.assign (static_cast<std::size_t> (latest), {});
        oldest = 0;
        glide = static_cast<float> (1.0 - std::exp (-1.0 / (0.02 * sampleRate)));
        reset();
    }

    // Jumps to the current settings.
    void reset()
    {
        now = target;
        clear();
    }

    void set (float hz)   // off below lowestHz
    {
        const bool on = hz >= lowestHz, wasOff = ! isWorking();
        target = { on ? 1.0f : 0.0f, on ? std::min (hz, highestHz) : target.hz };   // it fades out where it was
        // It may have faded out in the middle of the last block, after begin().
        if (wasOff)
            rest();
    }

    bool isWorking() const { return now.amount != 0.0f || target.amount != 0.0f; }

    // Forgets the processed sound. The input goes on as it was.
    void emptyProcessed() { after = {}; }

    // Call it at the start of every block, then split() and cut() once for each of its samples.
    void begin()
    {
        if (! isWorking())
            rest();
    }

    // Whether it was heard at this sample of the block. Call it after split().
    bool isHeard (int i) const { return steps[static_cast<std::size_t> (i)].amount != 0.0f; }

    Parts split (int i, float left, float right)
    {
        follow (now.amount, target.amount);
        follow (now.hz, target.hz);
        const float x = std::numbers::pi_v<float> * now.hz / static_cast<float> (sampleRate);
        const float g = x * (1.0f + x * x / 3.0f);   // close to tan (x) this low
        const auto step = steps[static_cast<std::size_t> (i)] = { now.amount, g };
        if (! past.empty())
        {
            lateSteps[static_cast<std::size_t> (i)] = std::exchange (past[oldest], step);
            oldest = oldest + 1 == past.size() ? 0 : oldest + 1;
            isEmpty = false;
        }
        Parts parts;
        channel (0, g, left, parts.grains.left, parts.dry.left, parts.low.left);
        channel (1, g, right, parts.grains.right, parts.dry.right, parts.low.right);
        return parts;
    }

    void cut (int i, bool isLate, float& left, float& right)
    {
        const auto step = (isLate ? lateSteps : steps)[static_cast<std::size_t> (i)];
        left += step.amount * (after[0].process (left, step.g).high - left);
        right += step.amount * (after[1].process (right, step.g).high - right);
    }

private:
    struct Settings { float amount = 0.0f, hz = 120.0f; };
    struct Step { float amount = 0.0f, g = 0.0f; };

    // Butterworth, 12 dB per octave, both sides at once.
    struct Filter
    {
        struct Sides { float low, high; };
        Sides process (float in, float g)
        {
            constexpr float k = std::numbers::sqrt2_v<float>;
            const float high = (in - (k + g) * first - second) / (1.0f + g * (g + k));
            const float band = g * high + first;
            const float low = g * band + second;
            first = g * high + band;
            second = g * band + low;
            return { low, high };
        }
        float first = 0.0f, second = 0.0f;
    };

    void channel (std::size_t c, float g, float in, float& grains, float& dry, float& low)
    {
        const auto sides = before[c].process (in, g);
        grains = in + now.amount * (sides.high - in);
        dry = in + now.amount * (upper[c].process (sides.high, g).high - in);
        low = now.amount * lower[c].process (sides.low, g).low;
    }

    void rest()
    {
        now.hz = target.hz;
        clear();
    }

    void clear()
    {
        before = upper = lower = after = {};
        if (! std::exchange (isEmpty, true))
            std::fill (past.begin(), past.end(), Step {});
    }

    void follow (float& value, float wanted) const
    {
        value = std::abs (wanted - value) < 1.0e-4f * std::max (1.0f, wanted) ? wanted : value + glide * (wanted - value);
    }

    double sampleRate = 48000.0;
    float glide = 1.0f;
    Settings now, target;
    std::array<Filter, 2> before, upper, lower, after;
    std::array<Step, maxBlock> steps {}, lateSteps {};
    std::vector<Step> past;   // a ring
    std::size_t oldest = 0;
    bool isEmpty = true;
};

} // namespace nebula
