#include "Halo.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <numbers>

namespace nebula
{

namespace
{
constexpr double spectrumSeconds = 0.34;
constexpr double fadeSeconds = 0.05;
constexpr double risingShare = 0.06;          // the halo opens this much faster than it dies away
constexpr double silence = 1.0e-10;           // energy of one frame below which the halo is over
constexpr double lowestHz = 60.0;
constexpr float tintPivotHz = 800.0f;
constexpr float tintPerOctave = 1.5f;         // in powers of two of energy, so 4.5 dB
constexpr float mostTint = 5.0f;              // 15 dB
constexpr double middleHz = 120.0, wideHz = 520.0;   // below the first the halo is mono, above the second it is wide
constexpr int partialReach = 3;                // bins on each side of a peak that belong to it
constexpr int circleSize = 4096;
constexpr double partCost = 12000.0;          // nanoseconds in one part of the work, at most

// Moves a phase, in turns, to 0 up to 1.
float wrapped (float turns) { return turns - std::floor (turns); }

// How far energy spreads at most, in cents. It grows slowly at first.
double centsOf (float diffuse)
{
    const double d = static_cast<double> (diffuse);
    return d * (60.0 + 140.0 * d);
}
}

void HaloMixer::prepare (double sampleRate)
{
    rate = sampleRate;
    size = 1 << std::max (10, static_cast<int> (std::lround (std::log2 (spectrumSeconds * rate))));
    hop = size / 4;
    bins = size / 2 + 1;
    passes = std::countr_zero (static_cast<unsigned> (size));

    // The costs are measured, in nanoseconds for one bin or sample. They only need to be right roughly.
    parts.clear();
    wholeCost = 0.0;
    const auto add = [this] (void (HaloMixer::*work) (int, int, int), int which, int total, double cost)
    {
        const int most = std::max (1, static_cast<int> (partCost / cost));
        for (int from = 0; from < total; from += most)
        {
            const int to = std::min (total, from + most);
            parts.push_back ({ work, which, from, to, wholeCost });
            wholeCost += cost * (to - from);
        }
    };
    const auto addTransform = [&] (int first)
    {
        for (int pass = 0; pass < passes; ++pass)
            add (&HaloMixer::transform, first + pass, size / 2, std::max (1.0, 7.0 / (1 << pass)));
    };
    add (&HaloMixer::takeFrame, 0, size, 1.0);
    addTransform (0);
    add (&HaloMixer::measure, 0, bins, 45.0);
    add (&HaloMixer::hold, 0, bins, 9.0);
    add (&HaloMixer::findPartials, 0, bins, 3.5);
    add (&HaloMixer::turnPartials, 0, 1, 2.0 * bins);
    for (const int channel : { 0, 0, 1, 1 })   // twice in a row gives a round shape
    {
        add (&HaloMixer::scatter, channel, bins, 8.0);
        add (&HaloMixer::gather, channel, bins, 3.0);
    }
    add (&HaloMixer::build, 0, bins, 25.0);
    addTransform (passes);
    add (&HaloMixer::addFrame, 0, size, 1.0);

    const auto n = static_cast<std::size_t> (size);
    const auto b = static_cast<std::size_t> (bins);
    for (auto& buffer : buffers)
        buffer.assign (n, {});
    twiddles.resize (n / 2);
    for (std::size_t i = 0; i < n / 2; ++i)
        twiddles[i] = Complex { std::polar (1.0, -2.0 * std::numbers::pi * static_cast<double> (i) / size) };
    window.resize (n);
    for (std::size_t i = 0; i < n; ++i)
        window[i] = static_cast<float> (0.5 - 0.5 * std::cos (2.0 * std::numbers::pi * static_cast<double> (i) / size));
    circle.resize (circleSize);
    for (std::size_t i = 0; i < circle.size(); ++i)
        circle[i] = std::polar (1.0f, static_cast<float> (2.0 * std::numbers::pi * static_cast<double> (i) / circleSize));

    // The two channels turn apart by up to a quarter turn, so in mono nothing is lost completely.
    octave.resize (b);
    width.resize (b);
    apart.resize (b);
    Random fixed;
    fixed.seed (7);
    for (std::size_t k = 0; k < b; ++k)
    {
        const double hz = static_cast<double> (k) * rate / size;
        octave[k] = static_cast<float> (std::log2 (std::max (20.0, hz) / static_cast<double> (tintPivotHz)));
        width[k] = 0.125f * static_cast<float> (std::clamp ((hz - middleHz) / (wideHz - middleHz), 0.0, 1.0));
        apart[k] = width[k] * (2.0f * fixed.next() - 1.0f);
    }
    for (std::size_t c = 0; c < 2; ++c)
    {
        input[c].resize (n);
        output[c].resize (2 * n);
        measured[c].resize (b);
        held[c].resize (b);
        diffused[c].resize (b);
    }
    difference.resize (b + 3);
    before.resize (b);
    frequency.resize (b);
    phase.resize (b);
    steadiness.assign (b, 1.0f);
    peaks.reserve (b);
    core.prepare (std::max (1, static_cast<int> (fadeSeconds * rate)));
    halo.prepare (std::max (1, static_cast<int> (fadeSeconds * rate)));
    reset();
}

void HaloMixer::reset()
{
    random.seed (11);
    core.jumpToTarget();
    halo.jumpToTarget();
    clear();
}

void HaloMixer::clear()
{
    for (std::size_t c = 0; c < 2; ++c)
    {
        std::fill (input[c].begin(), input[c].end(), 0.0f);
        std::fill (output[c].begin(), output[c].end(), 0.0f);
        std::fill (held[c].begin(), held[c].end(), 0.0);
    }
    for (std::size_t k = 0; k < phase.size(); ++k)
    {
        phase[k] = random.next();
        frequency[k] = 0.25f * static_cast<float> (k % 4);
    }
    time = 0;
    partsDone = 0;
    hasBefore = false;
    silent = true;
}

void HaloMixer::set (bool on, float glow, float newDiffuse, float bloomSeconds, float newTint)
{
    const float angle = on ? glow : 0.0f;
    core.setTarget (angle >= 1.0f ? 0.0f : std::cos (0.5f * std::numbers::pi_v<float> * angle));
    halo.setTarget (std::sin (0.5f * std::numbers::pi_v<float> * angle));
    diffuse = newDiffuse;
    tint = newTint;
    bloom = on ? static_cast<double> (bloomSeconds) : 0.0;
    const double hopSeconds = hop / rate;
    falling = std::pow (10.0, -6.0 * hopSeconds / std::max (0.05, bloom));
    rising = 1.0 - std::exp (-hopSeconds / (risingShare * std::max (0.05, bloom)));
    if (on)
        working = true;
}

void HaloMixer::advance()
{
    if (! working)
        return;
    if (core.isAt (1.0f) && bloom <= 0.0)   // switched off, and faded out
    {
        working = false;
        clear();
        return;
    }

    // The work on one spectrum is spread evenly over half a hop.
    const int at = static_cast<int> (time % hop);
    if (at == 0)
        partsDone = 0;
    const double due = wholeCost * (at + interval) / (hop / 2);
    for (; partsDone < parts.size() && parts[partsDone].after < due; ++partsDone)
        (this->*parts[partsDone].work) (parts[partsDone].which, parts[partsDone].from, parts[partsDone].to);
}

// One transform handles both channels: left as the real part and right as the imaginary part. The oldest
// samples are taken first, before new ones overwrite them.
void HaloMixer::takeFrame (int, int from, int to)
{
    if (from == 0)
    {
        frameDiffuse = diffuse;
        frameTint = tint;
        evenly = tinted = 0.0;
    }
    const auto start = time - time % hop;
    for (int i = from; i < to; ++i)
    {
        const auto source = static_cast<std::size_t> ((start + i) & (size - 1));
        const auto k = static_cast<std::size_t> (i);
        buffers[0][k] = { input[0][source] * window[k], input[1][source] * window[k] };
    }
}

// A part of one pass of a Fourier transform (Stockham, radix 2). The second half of the passes goes back
// from the spectrum to samples.
void HaloMixer::transform (int pass, int from, int to)
{
    const bool back = pass >= passes;
    if (back && silent)
        return;
    const int stride = 1 << (back ? pass - passes : pass);
    const Complex* source = buffers[static_cast<std::size_t> (pass & 1)].data();
    Complex* target = buffers[static_cast<std::size_t> (~pass & 1)].data();
    for (int i = from; i < to;)
    {
        const int base = i & ~(stride - 1);
        const int last = std::min (to, base + stride);
        const float c = twiddles[static_cast<std::size_t> (base)].real();
        const float s = back ? -twiddles[static_cast<std::size_t> (base)].imag() : twiddles[static_cast<std::size_t> (base)].imag();
        for (; i < last; ++i)
        {
            const Complex a = source[i], b = source[i + size / 2];
            const Complex d = a - b;
            target[i + base] = a + b;
            target[i + base + stride] = { d.real() * c - d.imag() * s, d.real() * s + d.imag() * c };
        }
    }
}

void HaloMixer::measure (int, int from, int to)
{
    const auto& spectrum = buffers[static_cast<std::size_t> (passes & 1)];
    const Complex aside = std::polar (1.0f, 0.5f);
    for (int i = from; i < to; ++i)
    {
        const auto k = static_cast<std::size_t> (i);
        const auto a = spectrum[k];
        const auto b = std::conj (spectrum[static_cast<std::size_t> ((size - i) & (size - 1))]);
        const auto left = 0.5f * (a + b);
        const auto right = Complex { 0.0f, -0.5f } * (a - b);

        const double cut = std::min (1.0, static_cast<double> (i) * rate / size / lowestHz);
        const double leftEnergy = cut * cut * static_cast<double> (std::norm (left));
        const double rightEnergy = cut * cut * static_cast<double> (std::norm (right));
        const double tilt = frameTint == 0.0f ? 1.0 : static_cast<double> (std::exp2 (std::clamp (frameTint * tintPerOctave * octave[k], -mostTint, mostTint)));
        evenly += leftEnergy + rightEnergy;
        tinted += tilt * (leftEnergy + rightEnergy);
        measured[0][k] = tilt * leftEnergy;
        measured[1][k] = tilt * rightEnergy;

        // The turn since the last spectrum tells the true frequency, much finer than the bins.
        const auto now = left + right * aside;
        if (hasBefore && leftEnergy + rightEnergy > 0.3 * (held[0][k] + held[1][k]))
        {
            const float expected = 0.25f * static_cast<float> (i % 4);
            const float turned = std::arg (now * std::conj (before[k])) / (2.0f * std::numbers::pi_v<float>) - expected;
            frequency[k] = expected + turned - std::round (turned);
        }
        before[k] = now;
    }
    if (to == bins)
    {
        hasBefore = true;
        scale = tinted > 0.0 ? evenly / tinted : 1.0;
        silent = evenly < silence && std::max (*std::max_element (held[0].begin(), held[0].end()),
                                               *std::max_element (held[1].begin(), held[1].end())) < silence;
    }
}

// Every frequency lights up fast and dies away slowly.
void HaloMixer::hold (int, int from, int to)
{
    for (std::size_t c = 0; c < 2; ++c)
        for (auto k = static_cast<std::size_t> (from); k < static_cast<std::size_t> (to); ++k)
        {
            auto& energy = held[c][k];
            const double now = scale * measured[c][k];
            energy = silent ? 0.0 : now > energy ? energy + rising * (now - energy) : std::max (now, energy * falling);
            diffused[c][k] = energy;
        }
}

void HaloMixer::findPartials (int, int from, int to)
{
    if (silent)
        return;
    const auto total = [this] (int i) { return held[0][static_cast<std::size_t> (i)] + held[1][static_cast<std::size_t> (i)]; };
    if (from == 0)
        peaks.clear();
    for (int i = std::max (2, from); i < std::min (bins - 2, to); ++i)
    {
        const double here = total (i);
        if (here > total (i - 1) && here >= total (i + 1) && here > total (i - 2) && here >= total (i + 2))
            peaks.push_back (i);
    }
}

// Bins close to one peak belong to the same partial, so they turn together. The others hold noise or an
// attack. With free phases an attack dissolves over the whole frame.
void HaloMixer::turnPartials (int, int, int)
{
    if (silent)
        return;
    int from = 0;
    const auto setFree = [this] (int first, int last)
    {
        for (int i = first; i < last; ++i)
        {
            phase[static_cast<std::size_t> (i)] = random.next();
            steadiness[static_cast<std::size_t> (i)] = 2.0f;   // adds up in power, not in level
        }
    };
    for (std::size_t p = 0; p < peaks.size(); ++p)
    {
        const int peak = peaks[p];
        const int first = std::max (from, peak - partialReach);
        const int last = std::min (p + 1 < peaks.size() ? (peak + peaks[p + 1]) / 2 + 1 : bins, peak + partialReach + 1);
        const float turns = wrapped (phase[static_cast<std::size_t> (peak)] + frequency[static_cast<std::size_t> (peak)]);
        setFree (from, first);
        std::fill (phase.begin() + first, phase.begin() + last, turns);
        std::fill (steadiness.begin() + first, steadiness.begin() + last, 1.0f);
        from = last;
    }
    setFree (from, bins);
}

// Spreads the energy of every bin evenly to both sides. The total stays the same.
void HaloMixer::scatter (int channel, int from, int to)
{
    if (silent || frameDiffuse <= 0.0f)
        return;
    if (from == 0)
        std::fill (difference.begin(), difference.end(), 0.0);
    const auto& energy = diffused[static_cast<std::size_t> (channel)];
    const double ratio = std::exp2 (0.5 * centsOf (frameDiffuse) / 1200.0);
    const double reach = 0.5 * (ratio - 1.0 / ratio);
    const auto add = [this] (double place, double value)
    {
        const double at = std::clamp (place, 0.0, static_cast<double> (bins));
        const auto whole = static_cast<std::size_t> (at);
        const double part = at - static_cast<double> (whole);
        difference[whole] += value * (1.0 - part);
        difference[whole + 1] += value * part;
    };
    for (int i = from; i < to; ++i)
    {
        const double side = i * reach;
        const double each = energy[static_cast<std::size_t> (i)] / (2.0 * side + 1.0);
        add (i - side, each);
        add (i + side + 1.0, -each);
    }
}

void HaloMixer::gather (int channel, int from, int to)
{
    if (silent || frameDiffuse <= 0.0f)
        return;
    if (from == 0)
        gathered = 0.0;
    for (auto k = static_cast<std::size_t> (from); k < static_cast<std::size_t> (to); ++k)
        diffused[static_cast<std::size_t> (channel)][k] = std::max (0.0, gathered += difference[k]);
}

void HaloMixer::build (int, int from, int to)
{
    if (silent)
        return;
    auto& spectrum = buffers[static_cast<std::size_t> (passes & 1)];
    // Overlapping frames of the steady layer add up in level, and those of the diffuse one in power.
    const float angle = 0.5f * std::numbers::pi_v<float> * frameDiffuse;
    const float steadyGain = std::cos (angle) / 1.5f / static_cast<float> (size);
    const float diffuseGain = std::sin (angle) / 0.75f / static_cast<float> (size);
    const auto turned = [this] (float turns) { return circle[static_cast<std::size_t> (wrapped (turns) * circleSize) & (circleSize - 1)]; };
    for (int i = from; i < to; ++i)
    {
        const auto k = static_cast<std::size_t> (i);
        const float steady = phase[k] + 0.5f * static_cast<float> (i & 1);   // centres the frame
        const float free = random.next();
        const float away = width[k] * (2.0f * random.next() - 1.0f);
        const auto channel = [&] (std::size_t c, float sign)
        {
            return steadyGain * steadiness[k] * static_cast<float> (std::sqrt (held[c][k])) * turned (steady + sign * apart[k])
                 + diffuseGain * static_cast<float> (std::sqrt (diffused[c][k])) * turned (free + sign * away);
        };
        const auto left = channel (0, -1.0f);
        const auto right = channel (1, 1.0f);
        const Complex i1 { 0.0f, 1.0f };
        if (i == 0 || i == size / 2)
        {
            spectrum[k] = {};
            continue;
        }
        spectrum[k] = left + i1 * right;
        spectrum[static_cast<std::size_t> (size - i)] = std::conj (left) + i1 * std::conj (right);
    }
}

void HaloMixer::addFrame (int, int from, int to)
{
    if (silent)
        return;
    const auto start = time - time % hop + hop / 2;
    for (int i = from; i < to; ++i)
    {
        const auto target = static_cast<std::size_t> ((start + i) & (2 * size - 1));
        const auto k = static_cast<std::size_t> (i);
        output[0][target] += buffers[0][k].real() * window[k];
        output[1][target] += buffers[0][k].imag() * window[k];
    }
}

void HaloMixer::process (float* left, float* right, int numSamples)
{
    if (! working)
        return;
    const auto mask = static_cast<std::int64_t> (size - 1);
    for (int i = 0; i < numSamples; ++i, ++time)
    {
        const auto in = static_cast<std::size_t> (time & mask);
        const auto out = static_cast<std::size_t> (time & (2 * mask + 1));
        input[0][in] = left[i];
        input[1][in] = right[i];
        const float coreGain = core.next(), haloGain = halo.next();
        left[i] = coreGain * left[i] + haloGain * output[0][out];
        right[i] = coreGain * right[i] + haloGain * output[1][out];
        output[0][out] = output[1][out] = 0.0f;
    }
}

} // namespace nebula
