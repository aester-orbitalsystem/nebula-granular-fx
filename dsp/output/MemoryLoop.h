#pragma once

#include "Limiter.h"
#include "LinearRamp.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <vector>

namespace nebula
{

// MEMORY: returns the grains to the recording, so they are granulated again. Every pass is a
// little softer, darker and more diffuse. The way back takes exactly returnDelay samples, so the
// result does not depend on how the audio is split into segments.
class MemoryLoop
{
public:
    static constexpr int returnDelay = 64;
    static constexpr float mostReturned = 0.92f;

    void prepare (double sampleRate)
    {
        for (std::size_t i = 0; i < lines.size(); ++i)
            lines[i].assign (std::max<std::size_t> (1, static_cast<std::size_t> (lineMs[i] * sampleRate / 1000.0)), 0.0f);
        const auto smoothing = [sampleRate] (double hz)
        {
            return static_cast<float> (1.0 - std::exp (-2.0 * std::numbers::pi * hz / sampleRate));
        };
        highCut = smoothing (7000.0);
        lowCut = smoothing (110.0);
        drainLength = static_cast<int> (drainSeconds * sampleRate);
        const int rampLength = std::max (1, static_cast<int> (0.05 * sampleRate));
        input.prepare (rampLength);
        amount.prepare (rampLength);
        level.prepare (rampLength);
        limiter.prepare (sampleRate);
        reset();
    }

    void reset()
    {
        for (auto& line : lines)
            std::fill (line.begin(), line.end(), 0.0f);
        heads.fill (0);
        tone.fill (0.0f);
        pending.fill (0.0f);
        head = 0;
        draining = feeding ? drainLength : 0;
        input.setTarget (feeding ? 1.0f : 0.0f);
        input.jumpToTarget();
        amount.jumpToTarget();
        level.jumpToTarget();
        limiter.reset();
    }

    // memory is from 0 to 1. While recording into nothing audible, as in FREEZE, returns can pause.
    void set (float memory, bool paused)
    {
        const float wanted = mostReturned * memory;
        amount.setTarget (paused ? 0.0f : wanted);
        // What comes back adds level, so the grains are turned down to match.
        level.setTarget (std::pow (1.0f - wanted * wanted, 0.35f));
        feeding = wanted > 0.0f && ! paused;
        if (feeding)
            draining = drainLength;
    }

    // What to add to the recording. offset counts from the last processed sample and stays below returnDelay.
    void read (int offset, float& left, float& right) const
    {
        const auto i = static_cast<std::size_t> ((head + offset) % returnDelay) * 2;
        left = pending[i];
        right = pending[i + 1];
    }

    // Takes the grains, and sets the level of what is heard of them. Both may be the same memory.
    void process (const float* grainsLeft, const float* grainsRight, float* left, float* right, int numSamples)
    {
        for (int i = 0; i < numSamples; ++i)
        {
            const float returned = amount.next();
            if (draining > 0)
            {
                // Cut at once, or before the way back has closed, the grains would be recorded with a click.
                const bool feeds = feeding || returned > 0.0f;
                input.setTarget (feeds ? 1.0f : 0.0f);
                const float fed = input.next();
                push (fed * grainsLeft[i], fed * grainsRight[i], returned);
                if (! feeds)
                    --draining;
            }
            const float gain = level.next();
            left[i] *= gain;
            right[i] *= gain;
        }
    }

private:
    static constexpr float diffusion = 0.6f;
    static constexpr double drainSeconds = 2.0;
    // Four per side, with different lengths so that the sides drift apart.
    static constexpr std::array<double, 8> lineMs { 5.3, 11.9, 23.7, 41.3, 6.1, 13.3, 26.9, 37.9 };

    void push (float l, float r, float returned)
    {
        l = darker (l, 0);
        r = darker (r, 2);
        for (std::size_t i = 0; i < 4; ++i)
        {
            l = diffuse (l, i);
            r = diffuse (r, i + 4);
        }
        limiter.process (l, r);
        const auto i = static_cast<std::size_t> (head) * 2;
        pending[i] = returned * l;
        pending[i + 1] = returned * r;
        head = (head + 1) % returnDelay;
    }

    float darker (float x, std::size_t s)
    {
        tone[s] += highCut * (x - tone[s]);
        tone[s + 1] += lowCut * (tone[s] - tone[s + 1]);
        return tone[s] - tone[s + 1];
    }

    float diffuse (float x, std::size_t i)
    {
        auto& line = lines[i];
        auto& at = heads[i];
        const float old = line[at];
        const float in = x + diffusion * old;
        line[at] = in;
        at = at + 1 == line.size() ? 0 : at + 1;
        return old - diffusion * in;
    }

    std::array<std::vector<float>, 8> lines;
    std::array<std::size_t, 8> heads {};
    std::array<float, 4> tone {};
    std::array<float, 2 * returnDelay> pending {};
    int head = 0;
    int draining = 0;   // samples left to run after the last return
    int drainLength = 0;
    bool feeding = false;
    float highCut = 1.0f, lowCut = 0.0f;
    LinearRamp input, amount, level;
    Limiter limiter;
};

} // namespace nebula
