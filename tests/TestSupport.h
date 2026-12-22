#pragma once

#include "GrainEngine.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <numbers>
#include <vector>

namespace test
{

using Mono = std::vector<float>;
struct Stereo { Mono left, right; };

inline Mono sine (double hz, double seconds, double sampleRate = 48000.0, float level = 0.5f)
{
    Mono out (static_cast<std::size_t> (seconds * sampleRate));
    for (std::size_t i = 0; i < out.size(); ++i)
        out[i] = level * static_cast<float> (std::sin (2.0 * std::numbers::pi * hz * static_cast<double> (i) / sampleRate));
    return out;
}

// Harmonics with a moving level: closer to an instrument than a single sine.
inline Mono tone (double hz, double seconds, double sampleRate = 48000.0)
{
    Mono out (static_cast<std::size_t> (seconds * sampleRate));
    for (std::size_t i = 0; i < out.size(); ++i)
    {
        const double t = static_cast<double> (i) / sampleRate;
        double s = 0.0;
        for (int h = 1; h <= 6; ++h)
            s += std::sin (2.0 * std::numbers::pi * hz * h * t + h) / h;
        out[i] = static_cast<float> (0.2 * s * (0.7 + 0.3 * std::sin (2.0 * std::numbers::pi * 1.7 * t)));
    }
    return out;
}

using BlockHook = std::function<void (nebula::GrainEngine&, std::size_t startSample)>;

// The engine alone, with its latency.
inline Stereo renderLate (nebula::GrainEngine& engine, const Mono& l, const Mono& r, int blockSize, const BlockHook& hook = {})
{
    Stereo out { Mono (l.size()), Mono (l.size()) };
    for (std::size_t pos = 0; pos < l.size();)
    {
        if (hook) hook (engine, pos);
        const auto n = std::min (l.size() - pos, static_cast<std::size_t> (blockSize));
        const float* in[] { l.data() + pos, r.data() + pos };
        float* dst[] { out.left.data() + pos, out.right.data() + pos };
        engine.process (in, 2, dst, 2, static_cast<int> (n));
        pos += n;
    }
    return out;
}

// Takes the latency away, like a host does.
inline Stereo render (nebula::GrainEngine& engine, const Mono& l, const Mono& r, int blockSize, const BlockHook& hook = {})
{
    const auto late = static_cast<std::size_t> (engine.latency());
    const auto longer = [late] (Mono x) { x.resize (x.size() + late, 0.0f); return x; };
    auto out = renderLate (engine, longer (l), longer (r), blockSize, hook);
    for (auto* channel : { &out.left, &out.right })
        channel->erase (channel->begin(), channel->begin() + static_cast<std::ptrdiff_t> (late));
    return out;
}

inline double rms (const Mono& x, std::size_t from = 0)
{
    double sum = 0.0;
    for (std::size_t i = from; i < x.size(); ++i) sum += static_cast<double> (x[i]) * x[i];
    return std::sqrt (sum / static_cast<double> (x.size() - from));
}

// Largest difference in level between two sounds, in dB, over stretches of 200 ms that are not near silence.
inline double levelDifference (const Mono& a, const Mono& b, double sampleRate = 48000.0)
{
    const auto n = static_cast<std::size_t> (0.2 * sampleRate);
    double most = 0.0;
    for (std::size_t from = 0; from + n <= std::min (a.size(), b.size()); from += n)
    {
        const auto level = [&] (const Mono& x)
        {
            double sum = 0.0;
            for (std::size_t i = from; i < from + n; ++i) sum += static_cast<double> (x[i]) * x[i];
            return std::sqrt (sum / static_cast<double> (n));
        };
        if (level (a) > 0.01 || level (b) > 0.01)
            most = std::max (most, std::abs (20.0 * std::log10 ((level (a) + 1.0e-9) / (level (b) + 1.0e-9))));
    }
    return most;
}

inline float peak (const Mono& x)
{
    float p = 0.0f;
    for (float v : x) p = std::max (p, std::abs (v));
    return p;
}

inline float largestStep (const Mono& x, std::size_t from = 1)
{
    float step = 0.0f;
    for (std::size_t i = from; i < x.size(); ++i) step = std::max (step, std::abs (x[i] - x[i - 1]));
    return step;
}

// Level of one frequency, ignoring the first second.
inline double levelAt (const Mono& x, double hz, double sampleRate = 48000.0)
{
    double re = 0.0, im = 0.0;
    const auto from = static_cast<std::size_t> (sampleRate);
    for (std::size_t i = from; i < x.size(); ++i)
    {
        const double p = 2.0 * std::numbers::pi * hz * static_cast<double> (i) / sampleRate;
        re += x[i] * std::cos (p);
        im += x[i] * std::sin (p);
    }
    return 2.0 * std::hypot (re, im) / static_cast<double> (x.size() - from);
}

} // namespace test
