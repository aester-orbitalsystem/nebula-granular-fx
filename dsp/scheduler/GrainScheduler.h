#pragma once

#include <cstdint>

namespace nebula
{

// SplitMix64. Seeded, so every random choice can be repeated.
class Random
{
public:
    void seed (std::uint64_t value) { state = value; }

    // 0 up to, but not including, 1
    float next()
    {
        std::uint64_t z = (state += 0x9e3779b97f4a7c15ull);
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
        return static_cast<float> ((z ^ (z >> 31)) >> 40) * 0x1.0p-24f;
    }

private:
    std::uint64_t state = 0;
};

// Decides on which sample each grain starts.
class GrainScheduler
{
public:
    void reset()
    {
        phase = 1.0;
        threshold = 1.0;
    }

    void setGrainsPerSample (double value) { increment = value; }

    // True if a grain starts on the current sample. Call grainStarted() before moving on.
    bool isDue() const { return phase >= threshold; }

    // irregularity 0 = even spacing. random is from 0 to 1.
    void grainStarted (float irregularity, float random)
    {
        phase -= threshold;
        threshold = 1.0 + 0.9 * irregularity * (2.0 * random - 1.0);
    }

    // Moves forward until the next grain is due, by at most limit samples. Returns the distance.
    int advance (int limit)
    {
        int n = 0;
        do
        {
            phase += increment;
            ++n;
        } while (n < limit && ! isDue());
        return n;
    }

private:
    double phase = 1.0;
    double threshold = 1.0;
    double increment = 0.0;
};

} // namespace nebula
