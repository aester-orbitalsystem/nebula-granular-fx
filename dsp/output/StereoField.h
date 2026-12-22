#pragma once

#include <algorithm>
#include <cmath>
#include <numbers>

namespace nebula
{

// SPATIAL: WIDTH, PAN and MONO LOW, on the processed sound only. When all three are neutral, the sound passes
// through unchanged.
class StereoField
{
public:
    static constexpr float lowestHz = 20.0f;    // MONO LOW is off below this
    static constexpr float highestHz = 500.0f;

    void prepare (double newSampleRate)
    {
        sampleRate = newSampleRate;
        glide = static_cast<float> (1.0 - std::exp (-1.0 / (0.02 * sampleRate)));
        reset();
    }

    // Jumps to the current settings.
    void reset()
    {
        now = target;
        first = second = 0.0f;
    }

    // width: 0 = mono, 1 = as it is, 2 = twice as wide. pan: -1 = left, 1 = right.
    void set (float width, float pan, float monoLowHz)
    {
        const bool filters = monoLowHz >= lowestHz;
        const float hz = filters ? std::min (monoLowHz, highestHz) : target.hz;   // it fades out where it was
        target = { width, pan, filters ? 1.0f : 0.0f, hz };
    }

    void process (float* left, float* right, int numSamples)
    {
        if (isNeutral())
        {
            first = second = 0.0f;
            return;
        }
        for (int i = 0; i < numSamples; ++i)
        {
            follow (now.width, target.width);
            follow (now.pan, target.pan);
            follow (now.filter, target.filter);
            follow (now.hz, target.hz);
            const float mid = 0.5f * (left[i] + right[i]);
            float side = 0.5f * (left[i] - right[i]);
            const float high = highPassed (side);
            side = now.width * (side + now.filter * (high - side));
            left[i] = mid + side;
            right[i] = mid - side;
            if (now.pan != 0.0f)
                move (left[i], right[i]);
        }
    }

private:
    struct Settings { float width = 1.0f, pan = 0.0f, filter = 0.0f, hz = 120.0f; };

    bool isNeutral() const
    {
        return now.width == 1.0f && now.pan == 0.0f && now.filter == 0.0f
            && target.width == 1.0f && target.pan == 0.0f && target.filter == 0.0f;
    }

    void follow (float& value, float wanted) const
    {
        value = std::abs (wanted - value) < 1.0e-4f * std::max (1.0f, wanted) ? wanted : value + glide * (wanted - value);
    }

    // Butterworth, 12 dB per octave.
    float highPassed (float in)
    {
        const float x = std::numbers::pi_v<float> * now.hz / static_cast<float> (sampleRate);
        const float g = x * (1.0f + x * x / 3.0f);   // close to tan (x) this low
        constexpr float k = std::numbers::sqrt2_v<float>;
        const float high = (in - (k + g) * first - second) / (1.0f + g * (g + k));
        const float band = g * high + first;
        const float low = g * band + second;
        first = g * high + band;
        second = g * band + low;
        return high;
    }

    // Folds one side into the other, so nothing is lost. The level stays about the same.
    void move (float& left, float& right) const
    {
        const float angle = 0.5f * std::numbers::pi_v<float> * std::abs (now.pan);
        const float moved = std::sin (angle), kept = std::cos (angle), scale = 1.0f / std::sqrt (1.0f + 0.5f * moved);
        float& from = now.pan > 0.0f ? left : right;
        float& to = now.pan > 0.0f ? right : left;
        to = scale * (to + moved * from);
        from *= scale * kept;
    }

    double sampleRate = 48000.0;
    float glide = 1.0f;
    Settings now, target;
    float first = 0.0f, second = 0.0f;
};

} // namespace nebula
