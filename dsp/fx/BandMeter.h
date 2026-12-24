#pragma once

#include "../spectrum/SplitFourier.h"
#include "FxParams.h"

#include <vector>

namespace nebula
{

// The level of each frequency of a sound, for the pictures. Only runs while one of them is open.
class BandMeter
{
public:
    // Meters that run side by side do their work at different times if each has its own delay, below 1.
    void prepare (double newRate, double delay = 0.0)
    {
        firstHop = hop + static_cast<int> (delay * hop);
        rate = newRate;
        fourier.prepare (size);
        sound.assign (static_cast<std::size_t> (size), 0.0f);
        window.resize (sound.size());
        for (std::size_t i = 0; i < window.size(); ++i)
            window[i] = static_cast<float> (0.5 - 0.5 * std::cos (2.0 * std::numbers::pi * static_cast<double> (i) / size));
        reset();
    }

    void reset()
    {
        std::fill (sound.begin(), sound.end(), 0.0f);
        bands = fx::noBands;
        at = 0;
        untilNext = firstHop;
    }

    void add (const float* left, const float* right, int numSamples)
    {
        for (int i = 0; i < numSamples; ++i)
        {
            sound[at] = 0.5f * (left[i] + right[i]);
            at = (at + 1) % sound.size();
            if (--untilNext <= 0)
            {
                untilNext = hop;
                measure();
            }
        }
    }

    const fx::Bands& levels() const { return bands; }

    static constexpr int size = 4096;

    // The levels of one moment, at once.
    const fx::Bands& levelsOf (const float* left, const float* right, int count)
    {
        reset();
        for (int i = std::max (0, count - size); i < count; ++i)
        {
            sound[at] = 0.5f * (left[i] + right[i]);
            at = (at + 1) % sound.size();
        }
        measure();
        return bands;
    }

private:
    static constexpr int hop = 1024;

    void measure()
    {
        auto& samples = fourier.samples();
        for (std::size_t i = 0; i < sound.size(); ++i)
            samples[i] = window[i] * sound[(at + i) % sound.size()];
        for (int pass = 0; pass < fourier.numPasses(); ++pass)
            fourier.run (pass, 0, size / 2);
        const auto& spectrum = fourier.spectrum();
        const auto level = [&] (int bin) { return std::abs (spectrum[static_cast<std::size_t> (std::clamp (bin, 1, size / 2 - 1))]); };
        for (int b = 0; b < fx::numBands; ++b)
        {
            const double from = (b == 0 ? 20.0 : fx::hzOf (b - 0.5)) * size / rate, to = (b == fx::numBands - 1 ? 16000.0 : fx::hzOf (b + 0.5)) * size / rate;
            // The loudest bin inside, or the place between two bins where the band is narrower than they are.
            const auto below = static_cast<int> (from);
            const float part = static_cast<float> (0.5 * (from + to) - below);
            float most = to - from < 1.0 ? level (below) + std::min (1.0f, part) * (level (below + 1) - level (below)) : 0.0f;
            for (int bin = below + 1; bin <= static_cast<int> (to); ++bin)
                most = std::max (most, level (bin));
            // A Hann window halves a sine, and half of it is at negative frequencies.
            bands[static_cast<std::size_t> (b)] = std::max (fx::silence, 20.0f * std::log10 (4.0f * most / size + 1.0e-9f));
        }
    }

    double rate = 48000.0;
    SplitFourier fourier;
    std::vector<float> sound, window;
    fx::Bands bands = fx::noBands;
    std::size_t at = 0;
    int firstHop = hop, untilNext = hop;
};

} // namespace nebula
