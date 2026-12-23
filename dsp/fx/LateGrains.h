#pragma once

#include "../output/LinearRamp.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <vector>

namespace nebula
{

// The same grains some samples later. When the delay changes, one fades into the other.
class LateGrains
{
public:
    void prepare (double sampleRate, int longest)
    {
        std::size_t size = 1;
        while (size <= static_cast<std::size_t> (std::max (0, longest)))
            size *= 2;
        for (auto& line : lines)
            line.assign (size, 0.0f);
        fade.prepare (std::max (1, static_cast<int> (0.05 * sampleRate)));
        reset (0);
    }

    void reset (int newDelay)
    {
        for (auto& line : lines)
            std::fill (line.begin(), line.end(), 0.0f);
        delay = old = std::clamp (newDelay, 0, static_cast<int> (lines[0].size()) - 1);
        time = 0;
        fade.setTarget (1.0f);
        fade.jumpToTarget();
    }

    // Call it always, so that the past is there when a delay begins. True if late was filled in, and false if
    // there is no delay.
    bool process (const float* left, const float* right, float* lateLeft, float* lateRight, int wanted, int numSamples)
    {
        wanted = std::clamp (wanted, 0, static_cast<int> (lines[0].size()) - 1);
        const bool isLate = delay > 0 || old > 0 || wanted > 0;
        const auto mask = lines[0].size() - 1;
        for (int i = 0; i < numSamples; ++i, ++time)
        {
            lines[0][time & mask] = left[i];
            lines[1][time & mask] = right[i];
            if (! isLate)
                continue;
            // A change waits for the end of the last one. It is looked for at every sample, wherever a buffer of the host is cut.
            if (fade.isAt (1.0f))
            {
                old = delay;
                if (wanted != delay)
                {
                    delay = wanted;
                    fade.setTarget (0.0f);
                    fade.jumpToTarget();
                    fade.setTarget (1.0f);
                }
            }
            const float amount = fade.next();
            const auto from = (time - static_cast<std::size_t> (old)) & mask, to = (time - static_cast<std::size_t> (delay)) & mask;
            lateLeft[i] = (1.0f - amount) * lines[0][from] + amount * lines[0][to];
            lateRight[i] = (1.0f - amount) * lines[1][from] + amount * lines[1][to];
        }
        return isLate;
    }

private:
    std::array<std::vector<float>, 2> lines;
    LinearRamp fade;
    int delay = 0, old = 0;   // it fades from the old one
    std::size_t time = 0;
};

} // namespace nebula
