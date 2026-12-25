#pragma once

#include "../output/LinearRamp.h"
#include "../spectrum/SplitFourier.h"
#include "../spectrum/SplitWork.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <utility>
#include <vector>

namespace nebula::fx
{

inline constexpr int interval = 64;           // samples between two calls of advance
inline constexpr double blendSeconds = 0.05;  // when an effect is switched

// The sound between b and c, a share of the way from b to c. a and d are their other neighbours.
inline float betweenSamples (float a, float b, float c, float d, float share)
{
    return b + 0.5f * share * (c - a + share * (2.0f * a - 5.0f * b + 4.0f * c - d + share * (3.0f * (b - c) + d - a)));
}

// Takes the sound apart into spectra, lets Effect change each one, and puts it together again, latency() samples
// late. Effect adds its own parts with shapeSpectrum: they read and write left and right. An effect that only listens
// reads the spectra and makes its sound by itself.
template <typename Effect>
class SpectralLine
{
public:
    using Complex = std::complex<float>;

    // later: how many samples more to wait before a sound is analysed, for an effect that looks ahead.
    void prepare (double sampleRate, int newSize, int overlapping, bool onlyListens = false, int newLater = 0)
    {
        rate = sampleRate;
        size = newSize;
        hop = size / overlapping;
        later = newLater;
        ring = static_cast<int> (std::bit_ceil (static_cast<unsigned> (std::max (2 * size, size + later + hop))));
        bins = size / 2 + 1;
        fourier.prepare (size);
        const auto n = static_cast<std::size_t> (size), b = static_cast<std::size_t> (bins);
        window.resize (n);
        for (std::size_t i = 0; i < n; ++i)
            window[i] = static_cast<float> (0.5 - 0.5 * std::cos (2.0 * std::numbers::pi * static_cast<double> (i) / size));
        for (std::size_t c = 0; c < 2; ++c)
        {
            input[c].resize (static_cast<std::size_t> (ring));
            output[c].resize (static_cast<std::size_t> (ring));
        }
        left.resize (b);
        right.resize (b);
        work.clear();
        add (&Effect::takeFrame, 0, size, 1.0);
        addTransform (0);
        add (&Effect::separate, 0, bins, 4.0);
        static_cast<Effect&> (*this).shapeSpectrum();
        if (! onlyListens)
        {
            add (&Effect::join, 0, bins, 4.0);
            addTransform (fourier.numPasses());
            add (&Effect::addFrame, 0, size, 1.0);
        }
        start();
    }

    // Forgets the sound before. The output is real after latency() samples. In the middle of a sound, start softly:
    // a sound that breaks in would be analysed as a loud attack. That takes softStart() samples more.
    void start (bool softly = false)
    {
        for (std::size_t c = 0; c < 2; ++c)
        {
            std::fill (input[c].begin(), input[c].end(), 0.0f);
            std::fill (output[c].begin(), output[c].end(), 0.0f);
        }
        time = 0;
        fadeLeft = softly ? softStart() : 0;
        silent = true;
        work.restart();
        static_cast<Effect&> (*this).forget();
    }

    int latency() const { return size + hop; }
    int softStart() const { return size / 2; }
    double seconds() const { return static_cast<double> (size + latency()) / rate; }

    // Call every interval samples, counted from start. The work on one spectrum is spread evenly over one hop.
    void advance()
    {
        const int at = static_cast<int> (time % hop);
        if (at == 0)
            work.restart();
        work.run (static_cast<Effect&> (*this), static_cast<double> (at + interval) / hop);
    }

    // At most up to the next call of advance.
    void process (const float* inLeft, const float* inRight, float* outLeft, float* outRight, int numSamples)
    {
        for (int i = 0; i < numSamples; ++i, ++time)
        {
            const auto at = placeOf (time);
            take (at, inLeft[i], inRight[i]);
            outLeft[i] = std::exchange (output[0][at], 0.0f);
            outRight[i] = std::exchange (output[1][at], 0.0f);
        }
    }

protected:
    std::size_t placeOf (std::int64_t when) const { return static_cast<std::size_t> (when & (ring - 1)); }

    void take (std::size_t at, float inLeft, float inRight)
    {
        float level = 1.0f;
        if (fadeLeft > 0)   // along the first half of a window
            level = window[static_cast<std::size_t> (size / 2 - fadeLeft--)];
        input[0][at] = level * inLeft;
        input[1][at] = level * inRight;
    }

    void add (void (Effect::*part) (int, int, int), int which, int total, double cost) { work.add (part, which, total, cost); }

    double hzOf (int bin) const { return bin * rate / size; }
    float powerOf (std::size_t bin) const { return 0.5f * (std::norm (left[bin]) + std::norm (right[bin])); }

    double rate = 48000.0;
    int size = 0, hop = 0, bins = 0, later = 0, ring = 0;
    std::vector<Complex> left, right;   // the spectrum, a sine of level 1 gives 1
    bool silent = true;                 // nothing comes out of this spectrum
    std::array<std::vector<float>, 2> input;   // rings of ring samples
    std::int64_t time = 0;

private:
    friend Effect;

    void addTransform (int first)
    {
        for (int pass = 0; pass < fourier.numPasses(); ++pass)
            add (&Effect::transform, first + pass, size / 2, SplitFourier::costOf (pass));
    }

    void takeFrame (int, int from, int to)
    {
        const auto first = time - time % hop - size - later;
        for (int i = from; i < to; ++i)
        {
            const auto source = placeOf (first + i);
            const auto k = static_cast<std::size_t> (i);
            fourier.samples()[k] = { input[0][source] * window[k], input[1][source] * window[k] };
        }
    }

    void transform (int pass, int from, int to)
    {
        if (pass < fourier.numPasses() || ! silent)
            fourier.run (pass, from, to);
    }

    void separate (int, int from, int to)
    {
        const auto& spectrum = fourier.spectrum();
        const float half = 2.0f / static_cast<float> (size);
        for (int i = from; i < to; ++i)
        {
            const auto k = static_cast<std::size_t> (i);
            const auto a = spectrum[k];
            const auto b = std::conj (spectrum[static_cast<std::size_t> ((size - i) & (size - 1))]);
            left[k] = half * (a + b);
            const auto d = half * (a - b);
            right[k] = { d.imag(), -d.real() };
        }
    }

    void join (int, int from, int to)
    {
        if (silent)
            return;
        auto& spectrum = fourier.spectrum();
        for (int i = from; i < to; ++i)
        {
            const auto k = static_cast<std::size_t> (i);
            const auto l = left[k], r = right[k];
            if (i == 0 || i == size / 2)
            {
                spectrum[k] = { l.real(), r.real() };
                continue;
            }
            spectrum[k] = { l.real() - r.imag(), l.imag() + r.real() };
            spectrum[static_cast<std::size_t> (size - i)] = { l.real() + r.imag(), r.real() - l.imag() };
        }
    }

    void addFrame (int, int from, int to)
    {
        if (silent)
            return;
        // Both windows together add up to 3 / 8 of the overlap. The spectrum was made 4 / size times as large.
        const float gain = static_cast<float> (hop) / static_cast<float> (size) * 8.0f / 3.0f / 4.0f;
        const auto first = time - time % hop + hop;
        for (int i = from; i < to; ++i)
        {
            const auto target = placeOf (first + i);
            const auto k = static_cast<std::size_t> (i);
            output[0][target] += gain * fourier.samples()[k].real() * window[k];
            output[1][target] += gain * fourier.samples()[k].imag() * window[k];
        }
    }

    SplitWork<Effect> work;
    SplitFourier fourier;
    std::vector<float> window;
    std::array<std::vector<float>, 2> output;          // rings too
    int fadeLeft = 0;                                  // samples
};

// Chooses between the untouched sound and one of several lines, which are not equally late. The next one first runs
// unheard until it has real sound, and then takes over in a short blend. Choices made meanwhile wait.
template <typename Line, int count>
class LineSwitch
{
public:
    static constexpr int through = -1;

    void prepare (double sampleRate)
    {
        blend.prepare (std::max (1, static_cast<int> (blendSeconds * sampleRate)));
        start (through);
    }

    // Nothing has played yet, so there is nothing to blend from.
    void start (int which)
    {
        now = next = which;
        warmUp = 0;
        if (now != through)
            line (now).start();
        rest();
    }

    // Call every interval samples, before process. prepareSpectrum (line) gives a line its values.
    template <typename PrepareSpectrum>
    void advance (int wanted, PrepareSpectrum prepareSpectrum)
    {
        change (wanted);
        const auto run = [&] (int which)
        {
            if (which == through)
                return;
            prepareSpectrum (line (which));
            line (which).advance();
        };
        run (now);
        if (next != now)
            run (next);
    }

    // At most up to the next call of advance.
    void process (float* left, float* right, int numSamples)
    {
        if (now == through && next == through)
            return;
        float oldLeft[interval], oldRight[interval], newLeft[interval], newRight[interval];
        const auto play = [&] (int which, float* outLeft, float* outRight)
        {
            if (which != through)
                return line (which).process (left, right, outLeft, outRight, numSamples);
            std::copy_n (left, numSamples, outLeft);
            std::copy_n (right, numSamples, outRight);
        };
        play (now, oldLeft, oldRight);
        if (now == next)
        {
            std::copy_n (oldLeft, numSamples, left);
            std::copy_n (oldRight, numSamples, right);
            return;
        }
        play (next, newLeft, newRight);
        warmUp = std::max (0, warmUp - numSamples);
        for (int i = 0; i < numSamples; ++i)
        {
            const float amount = blend.next();
            left[i] = oldLeft[i] + amount * (newLeft[i] - oldLeft[i]);
            right[i] = oldRight[i] + amount * (newRight[i] - oldRight[i]);
        }
    }

    Line& line (int which) { return lines[static_cast<std::size_t> (which)]; }
    const Line& line (int which) const { return lines[static_cast<std::size_t> (which)]; }
    int latency() const { return next == through ? 0 : lines[static_cast<std::size_t> (next)].latency(); }
    double lineSeconds() const { return next == through ? 0.0 : lines[static_cast<std::size_t> (next)].seconds(); }

private:
    void rest()
    {
        blend.setTarget (0.0f);
        blend.jumpToTarget();
    }

    void change (int wanted)
    {
        if (now != next && blend.isAt (1.0f))
        {
            now = next;
            rest();
        }
        if (now == next && wanted != now)
        {
            next = wanted;
            warmUp = 0;
            if (next != through)
            {
                line (next).start (true);
                warmUp = line (next).latency() + line (next).softStart();
            }
        }
        if (now != next && warmUp == 0)
            blend.setTarget (1.0f);
    }

    std::array<Line, static_cast<std::size_t> (count)> lines;
    int now = through, next = through;
    int warmUp = 0;
    LinearRamp blend;
};

// Brings an effect that makes the sound louder or softer back to the level it had. It only listens while there is
// sound to compare with, so what rings on afterwards dies away by itself.
class LevelMatch
{
public:
    void reset() { before = after = 0.0; gain = 1.0f; }

    // Energies of the same stretch of time, which lasts share of the memory.
    float follow (double energyBefore, double energyAfter, double share, float most)
    {
        if (energyBefore > quietShare * before && energyBefore > silence)
        {
            const double k = before == 0.0 ? 1.0 : std::min (1.0, share);
            before += k * (energyBefore - before);
            after += k * (energyAfter - after);
            gain = std::min (most, static_cast<float> (std::sqrt (before / std::max (after, silence))));
        }
        return gain;
    }

    // What rings up faster than the memory can follow is held back at once.
    // energyNow is what the untouched sound has at the same time, so its own attacks may pass.
    float holdBack (double energyAfter, double energyNow = 0.0)
    {
        const double most = std::max (before, energyNow);
        if (energyAfter > silence && most > silence)
            gain = std::min (gain, static_cast<float> (std::sqrt (mostAbove * most / energyAfter)));
        return gain;
    }

private:
    static constexpr double quietShare = 0.03, silence = 1.0e-12, mostAbove = 4.0;   // energies
    double before = 0.0, after = 0.0;
    float gain = 1.0f;
};

} // namespace nebula::fx
