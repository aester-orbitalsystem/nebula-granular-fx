#include "Listener.h"

#include <algorithm>
#include <cmath>

namespace nebula::visual
{

namespace
{
constexpr float pi = 3.14159265358979f;
constexpr int bands = Hearing::bands;

float ramp (float value, float from, float to) { return std::clamp ((value - from) / (to - from), 0.0f, 1.0f); }
int thirdOf (int band) { return band < 14 ? 0 : band < 33 ? 1 : 2; }
}

void Listener::prepare (double sampleRate)
{
    *this = {};
    for (int i = 0; i < blockSize; ++i)
        window[(size_t) i] = 0.5f - 0.5f * std::cos (2.0f * pi * (float) i / blockSize);
    for (int i = 0; i < blockSize / 2; ++i)
    {
        cosines[(size_t) i] = std::cos (2.0f * pi * (float) i / blockSize);
        sines[(size_t) i] = -std::sin (2.0f * pi * (float) i / blockSize);
    }
    for (int i = 0; i <= bands; ++i)
        edges[(size_t) i] = (float) (45.0 * std::pow (14000.0 / 45.0, i / (double) bands) * blockSize / sampleRate);
    slow.fill (0.02f);
    usualChange.fill (0.1f);
    now.attacks.reserve (16);
}

void Listener::transform()
{
    for (int i = 1, j = 0; i < blockSize; ++i)
    {
        int bit = blockSize >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j)
        {
            std::swap (real[(size_t) i], real[(size_t) j]);
            std::swap (imaginary[(size_t) i], imaginary[(size_t) j]);
        }
    }
    for (int length = 2; length <= blockSize; length <<= 1)
    {
        const int half = length / 2, stride = blockSize / length;
        for (int k = 0; k < half; ++k)
        {
            const float c = cosines[(size_t) (k * stride)], s = sines[(size_t) (k * stride)];
            for (int i = k; i < blockSize; i += length)
            {
                const auto a = (size_t) i, b = (size_t) (i + half);
                const float x = real[b] * c - imaginary[b] * s, y = real[b] * s + imaginary[b] * c;
                real[b] = real[a] - x;
                imaginary[b] = imaginary[a] - y;
                real[a] += x;
                imaginary[a] += y;
            }
        }
    }
}

const Hearing& Listener::hear (const float* block, float seconds)
{
    const auto ease = [seconds] (float time) { return 1.0f - std::exp (-seconds / time); };
    now.attacks.clear();

    // Quiet playing is raised slowly, like an ear getting used to it, so it still forms a structure.
    // Real silence stays silent.
    float power = 1.0e-10f;
    for (int i = 0; i < blockSize; ++i)
        power += block[i] * block[i] / blockSize;
    const float inputDb = 10.0f * std::log10 (power);
    peakDb = std::max (-52.0f, inputDb > peakDb ? peakDb + (inputDb - peakDb) * ease (0.15f) : peakDb - 2.5f * seconds);
    const float lift = std::pow (10.0f, std::max (0.0f, -16.0f - peakDb) / 20.0f) * ramp (inputDb, -74.0f, -64.0f);
    now.loudness = std::clamp (1.0f + (peakDb + 16.0f) / 60.0f, 0.5f, 1.0f);

    float lifted = 0.0f;
    for (int i = 0; i < blockSize; ++i)
    {
        const float v = block[i] * lift;
        real[(size_t) i] = v * window[(size_t) i];
        imaginary[(size_t) i] = 0.0f;
        lifted += v * v;
    }
    transform();

    std::array<float, bands> size {};
    float top = 0.0f, sum = 0.0f, logs = 0.0f;
    for (int b = 0; b < bands; ++b)
    {
        const int first = std::max (1, (int) std::floor (edges[(size_t) b]));
        const int last = std::min (blockSize / 2, std::max (first + 1, (int) std::ceil (edges[(size_t) b + 1])));
        float s = 0.0f;
        for (int k = first; k < last; ++k)
            s += real[(size_t) k] * real[(size_t) k] + imaginary[(size_t) k] * imaginary[(size_t) k];
        const float m = std::sqrt (s) / 512.0f * std::pow (1.045f, (float) b);
        size[(size_t) b] = m;
        top = std::max (top, m);
        sum += m;
        logs += std::log (m + 1.0e-6f);
    }

    const float level = ramp (10.0f * std::log10 (lifted / blockSize + 1.0e-9f), -58.0f, -12.0f);
    reference = std::max (0.0025f, reference + (top - reference) * ease (top > reference ? 0.08f : 6.0f));

    std::array<float, 3> total {}, change {}, changeAt {};
    int peaks = 0;
    float weighted = 0.0f, all = 1.0e-6f;
    for (int b = 0; b < bands; ++b)
    {
        const auto i = (size_t) b;
        const auto third = (size_t) thirdOf (b);
        const float v = std::pow (std::min (1.0f, size[i] / reference), 0.7f) * (0.25f + 0.75f * level) * std::min (1.0f, level * 6.0f);
        now.energy[i] += (v - now.energy[i]) * ease (v > now.energy[i] ? 0.02f : 0.16f);
        total[third] += v;
        weighted += v * (float) b;
        all += v;
        const float logSize = std::log (1.0f + 40.0f * size[i]), rise = std::max (0.0f, logSize - previous[i]);
        previous[i] = logSize;
        change[third] += rise;
        changeAt[third] += rise * (float) b;
        if (b > 0 && b < bands - 1 && size[i] > size[i - 1] * 1.25f && size[i] > size[i + 1] * 1.25f && size[i] > reference * 0.06f)
            ++peaks;
        slow[i] += (v - slow[i]) * ease (2.2f);
    }

    const float low = total[0] / 9.0f, mid = total[1] / 12.0f, high = total[2] / 8.0f;
    now.lowChange = low - now.low;
    now.low += (low - now.low) * ease (0.12f);
    now.mid += (mid - now.mid) * ease (0.12f);
    now.high += (high - now.high) * ease (0.12f);
    now.level += (level - now.level) * ease (0.1f);

    for (int third = 0; third < 3; ++third)
    {
        const auto i = (size_t) third;
        wait[i] -= seconds;
        if (change[i] / std::max (0.6f, usualChange[i]) > 2.3f && change[i] > 1.4f && wait[i] <= 0.0f)
        {
            wait[i] = 0.11f;
            now.attacks.push_back ({ changeAt[i] / change[i], third, std::min (1.0f, change[i] / 9.0f) * (0.4f + 0.6f * level) });
        }
        usualChange[i] += (change[i] - usualChange[i]) * ease (0.5f);
    }

    const float attacked = now.attacks.empty() ? 0.0f : 1.0f;
    now.onsets += (attacked / std::max (seconds, 0.001f) / 6.0f - now.onsets) * ease (1.6f);
    now.gap += ((level < 0.22f ? 1.0f : 0.0f) - now.gap) * ease (1.6f);

    // The character of the sound is only learned while there is sound.
    const float learn = level > 0.12f ? ease (1.1f) : 0.0f, mean = sum / bands + 1.0e-6f;
    now.flat += (std::exp (logs / bands) / mean - now.flat) * learn;
    now.peaky += (std::min (1.0f, top / mean / 10.0f) - now.peaky) * learn;
    now.centre += (weighted / all / bands - now.centre) * learn;
    now.rich += (std::min (1.0f, (float) peaks / 9.0f) - now.rich) * learn;
    now.sustain += (std::exp (-(change[0] + change[1] + change[2]) / 4.0f) - now.sustain) * learn;

    // The timbre signature: the first cosine terms of the slow spectrum, as in speech recognition.
    float slowMean = 0.0f, deviation = 1.0e-4f;
    for (const float v : slow)
        slowMean += v / bands;
    for (const float v : slow)
        deviation += std::abs (v - slowMean) / bands;
    for (int c = 0; c < 4; ++c)
    {
        float q = 0.0f;
        for (int b = 0; b < bands; ++b)
            q += (slow[(size_t) b] - slowMean) * std::cos (pi * (float) (c + 1) * ((float) b + 0.5f) / bands);
        now.timbre[(size_t) c] += (std::tanh (q / bands / deviation * 1.6f) - now.timbre[(size_t) c]) * ease (1.5f);
    }

    auto weights = scores();
    float weightSum = 0.0f;
    for (float& w : weights)
        weightSum += w = std::exp (w / 0.16f);
    for (size_t i = 0; i < 6; ++i)
        now.formations[i] += (weights[i] / weightSum - now.formations[i]) * ease (1.4f);
    return now;
}

// How well the sound suits each formation.
std::array<float, 6> Listener::scores() const
{
    const float calm = ramp (-now.onsets, -0.9f, -0.4f);
    return { ramp (now.peaky, 0.3f, 0.9f) * 0.6f + now.sustain * 0.4f,
             ramp (now.flat, 0.1f, 0.5f) * 0.7f + now.sustain * 0.3f,
             (ramp (now.low, 0.1f, 0.5f) * 0.6f + now.level * 0.4f) * (0.35f + 0.6f * calm),
             std::min (1.0f, now.gap * 1.1f + now.onsets * 0.3f),
             now.rich * 0.9f,
             now.sustain * 0.5f + (1.0f - now.centre) * 0.4f + ramp (now.onsets, 0.7f, 1.1f) * 0.22f };
}

} // namespace nebula::visual
