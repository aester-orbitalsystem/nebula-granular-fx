#pragma once

#include "SplitFourier.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <complex>
#include <cstddef>
#include <utility>
#include <vector>

namespace nebula
{

// Compares what is playing with every place in an excerpt at once, through Fourier transforms. That is many times
// quicker than place by place, but rounds differently. So it only says which places can still be the best one, and
// the caller compares those exactly.
class LikenessSearch
{
public:
    // The longest excerpt.
    void prepare (int mostSamples)
    {
        fourier.prepare (static_cast<int> (std::bit_ceil (static_cast<unsigned> (std::max (mostSamples, 256)))));
        const auto n = fourier.samples().size();
        played.resize (n);
        heard.resize (n);
        bounds.resize (n);
    }

    struct Played { const float* left; const float* right; const float* envelope; int count; };
    struct Heard { const float* left; const float* right; const float* power; int places; };   // places + count - 1 samples

    // Calls check (place) from the first to the last for each place whose likeness may be above atLeast and may be
    // the highest. The likeness is the sum of the products of the sound, divided by the root of the energy under the
    // envelope.
    template <typename Check>
    void find (const Played& p, const Heard& h, float atLeast, Check check)
    {
        const auto n = fourier.samples().size();
        const auto count = static_cast<std::size_t> (p.count), places = static_cast<std::size_t> (h.places);
        const std::size_t frames = places + count - 1;
        double playedPower = 0.0, envelopePower = 0.0, heardPower = 0.0, heardSquared = 0.0;
        for (std::size_t i = 0; i < count; ++i)
        {
            playedPower += static_cast<double> (p.left[i] * p.left[i] + p.right[i] * p.right[i]);
            envelopePower += static_cast<double> (p.envelope[i] * p.envelope[i]);
        }
        for (std::size_t i = 0; i < frames; ++i)
        {
            heardPower += static_cast<double> (h.power[i]);
            heardSquared += static_cast<double> (h.power[i]) * static_cast<double> (h.power[i]);
        }
        const bool isSilent = ! (heardPower > 0.0 && playedPower > 0.0);
        if (isSilent && atLeast >= 0.0f)
            return;   // silence is like nothing
        if (isSilent || frames > n || ! std::isfinite (heardSquared + playedPower + envelopePower))
        {
            for (std::size_t i = 0; i < places; ++i)
                check (static_cast<int> (i));
            return;
        }

        // Everything at a similar level, so one part does not drown in the rounding of another.
        const auto scale = [] (double power) { return static_cast<float> (1.0 / std::sqrt (std::max (power, 1.0e-30))); };
        const float playedScale = scale (playedPower), heardScale = scale (heardPower), envelopeScale = scale (envelopePower), powerScale = scale (heardSquared);
        forward (played, count, [&] (std::size_t i) { return Complex { playedScale * p.left[i], playedScale * p.right[i] }; });
        forward (heard, frames, [&] (std::size_t i) { return Complex { heardScale * h.left[i], heardScale * h.right[i] }; });
        // Two real signals in one transform: the envelope and the power.
        auto& both = fourier.samples();
        std::fill (both.begin(), both.end(), Complex {});
        for (std::size_t i = 0; i < count; ++i)
            both[i].real (envelopeScale * p.envelope[i]);
        for (std::size_t i = 0; i < frames; ++i)
            both[i].imag (powerScale * h.power[i]);
        run (0);
        auto& spectrum = fourier.spectrum();
        for (std::size_t k = 0; k <= n / 2; ++k)
        {
            const std::size_t mirror = (n - k) & (n - 1);
            // Only the real part of the product counts, so its spectrum is made symmetric.
            const Complex sound = 0.5f * (times (std::conj (played[k]), heard[k]) + times (played[mirror], std::conj (heard[mirror])));
            const Complex a = spectrum[k], b = std::conj (spectrum[mirror]);
            const Complex envelope = 0.5f * (a + b), power = turned (0.5f * (b - a));
            const Complex energy = times (std::conj (envelope), power);
            spectrum[k] = sound + turned (energy);
            spectrum[mirror] = std::conj (sound) + turned (std::conj (energy));
        }
        run (fourier.numPasses());

        const double back = 1.0 / static_cast<double> (n);
        const double soundLevel = std::sqrt (playedPower * heardPower), energyLevel = std::sqrt (envelopePower * heardSquared);
        double best = static_cast<double> (atLeast) - rounding * std::abs (static_cast<double> (atLeast));
        const auto& result = fourier.samples();
        for (std::size_t i = 0; i < places; ++i)
        {
            const double product = soundLevel * back * static_cast<double> (result[i].real());
            const double energy = std::max (0.0, energyLevel * back * static_cast<double> (result[i].imag())) + quietest;
            const double above = product + rounding * soundLevel, below = product - rounding * soundLevel;
            const double more = energy + rounding * energyLevel, less = std::max (quietest, energy - rounding * energyLevel);
            bounds[i] = above / std::sqrt (above > 0.0 ? less : more);
            best = std::max (best, below / std::sqrt (below > 0.0 ? more : less));
        }
        for (std::size_t i = 0; i < places; ++i)
            if (bounds[i] >= best)
                check (static_cast<int> (i));
    }

    static constexpr double quietest = 1.0e-9;   // is added to the energy

private:
    using Complex = SplitFourier::Complex;
    static constexpr double rounding = 4.0e-6;   // of the transforms and of the exact comparison, with room to spare

    static Complex times (Complex a, Complex b) { return { a.real() * b.real() - a.imag() * b.imag(), a.real() * b.imag() + a.imag() * b.real() }; }
    static Complex turned (Complex a) { return { -a.imag(), a.real() }; }

    void run (int first)
    {
        for (int pass = first; pass < first + fourier.numPasses(); ++pass)
            fourier.run (pass, 0, static_cast<int> (fourier.samples().size() / 2));
    }

    template <typename Value>
    void forward (std::vector<Complex>& target, std::size_t count, Value value)
    {
        auto& samples = fourier.samples();
        for (std::size_t i = 0; i < count; ++i)
            samples[i] = value (i);
        std::fill (samples.begin() + static_cast<std::ptrdiff_t> (count), samples.end(), Complex {});
        run (0);
        std::copy (fourier.spectrum().begin(), fourier.spectrum().end(), target.begin());
    }

    SplitFourier fourier;
    std::vector<Complex> played, heard;   // spectra
    std::vector<double> bounds;
};

} // namespace nebula
