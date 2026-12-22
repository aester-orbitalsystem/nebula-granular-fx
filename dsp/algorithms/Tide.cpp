#include "Tide.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace nebula
{

namespace
{
constexpr double spectrumSeconds = 0.085;
constexpr double blendSeconds = 0.05;
constexpr double lowestHz = 60.0, highestHz = 12000.0;   // the waves travel between these
constexpr float mostSwell = 2.99f;                       // in powers of two of level, so 18 dB from trough to crest
constexpr double silence = 1.0e-10;
constexpr float attack = 4.0f;                           // this much more energy at once is a new note
constexpr int partialReach = 3;                         // bins on each side of a peak that belong to it
constexpr int waveSize = 1024;
const std::complex<float> aside = std::polar (1.0f, 0.5f);   // so that opposite channels do not cancel
}

void TideMixer::prepare (double sampleRate)
{
    rate = sampleRate;
    size = 1 << std::max (8, static_cast<int> (std::lround (std::log2 (spectrumSeconds * rate))));
    hop = size / 4;
    bins = size / 2 + 1;
    fourier.prepare (size);

    const int passes = fourier.numPasses();
    work.clear();
    const auto addTransform = [&] (int first)
    {
        for (int pass = 0; pass < passes; ++pass)
            work.add (&TideMixer::transform, first + pass, size / 2, SplitFourier::costOf (pass));
    };
    work.add (&TideMixer::takeFrame, 0, size, 1.0);
    addTransform (0);
    work.add (&TideMixer::store, 0, bins, 19.0);
    work.add (&TideMixer::placeWaves, 0, bins, 5.0);
    work.add (&TideMixer::findPeaks, 0, bins, 30.0);
    work.add (&TideMixer::settle, 0, bins, 20.0);
    work.add (&TideMixer::build, 0, bins, 13.0);
    addTransform (passes);
    work.add (&TideMixer::addFrame, 0, size, 1.0);

    const auto n = static_cast<std::size_t> (size);
    const auto b = static_cast<std::size_t> (bins);
    window.resize (n);
    for (std::size_t i = 0; i < n; ++i)
        window[i] = static_cast<float> (0.5 - 0.5 * std::cos (2.0 * std::numbers::pi * static_cast<double> (i) / size));
    wave.resize (waveSize);
    for (std::size_t i = 0; i < wave.size(); ++i)
        wave[i] = static_cast<float> (0.5 - 0.5 * std::cos (2.0 * std::numbers::pi * static_cast<double> (i) / waveSize));
    place.resize (b);
    for (std::size_t k = 0; k < b; ++k)
        place[k] = static_cast<float> (std::clamp (std::log (std::max (1.0, static_cast<double> (k) * rate / size) / lowestHz)
                                                       / std::log (highestHz / lowestHz), 0.0, 1.0));

    // The bin a wave asks for and the one before it.
    capacity = static_cast<int> (std::ceil (tide::mostFlowSeconds * rate / hop)) + 2;
    for (std::size_t c = 0; c < 2; ++c)
    {
        input[c].resize (2 * n);
        output[c].resize (2 * n);
        history[c].resize (static_cast<std::size_t> (capacity) * b);
    }
    wanted.resize (b);
    lag.resize (b);
    strength.resize (b);
    turn.resize (b);
    heard.resize (b);
    peaks.reserve (b);
    for (auto* ramp : { &blend, &lateness })
        ramp->prepare (std::max (1, static_cast<int> (blendSeconds * rate)));
    reset();
}

void TideMixer::reset()
{
    clear();
    engaged = wantedOn;
    // Nothing has played yet, so there is nothing to blend from.
    warmUp = 0;
    blend.setTarget (engaged ? 1.0f : 0.0f);
    blend.jumpToTarget();
    lateness.setTarget (engaged ? 1.0f : 0.0f);
    lateness.jumpToTarget();
}

void TideMixer::clear()
{
    for (std::size_t c = 0; c < 2; ++c)
    {
        std::fill (input[c].begin(), input[c].end(), 0.0f);
        std::fill (output[c].begin(), output[c].end(), 0.0f);
    }
    std::fill (lag.begin(), lag.end(), 0);
    std::fill (turn.begin(), turn.end(), Complex { 1.0f });
    std::fill (heard.begin(), heard.end(), Complex {});
    // Old spectra are not cleared, because that would take too long at once. They are just not read.
    newest = held = quiet = 0;
    time = 0;
    work.restart();
    silent = true;
}

void TideMixer::set (bool on, double flowSeconds, float newSwell, float newWaves)
{
    flow = std::min (flowSeconds, tide::mostFlowSeconds);
    swell = newSwell;
    waves = newWaves;
    wantedOn = on;
}

void TideMixer::advance (double cycles)
{
    // It switches only here, because the spectra must start on the same samples as these calls.
    if (wantedOn && ! engaged)
    {
        engaged = true;
        warmUp = latency();
    }
    if (! engaged)
        return;
    blend.setTarget (wantedOn && warmUp == 0 ? 1.0f : 0.0f);
    lateness.setTarget (wantedOn ? 1.0f : 0.0f);
    if (! wantedOn && blend.isAt (0.0f))
    {
        engaged = false;
        lateness.jumpToTarget();
        clear();
        return;
    }
    cyclesNow = cycles;
    // The work on one spectrum is spread evenly over half a hop.
    const int at = static_cast<int> (time % hop);
    if (at == 0)
        work.restart();
    work.run (*this, static_cast<double> (at + interval) / (hop / 2));
}

void TideMixer::takeFrame (int, int from, int to)
{
    if (from == 0)
    {
        frameFlow = static_cast<float> (flow * rate / hop);
        frameSwell = swell;
        frameWaves = waves;
        frameCycles = static_cast<float> (cyclesNow - std::floor (cyclesNow));
        before = after = 0.0;
    }
    const auto start = time - time % hop - size;
    for (int i = from; i < to; ++i)
    {
        const auto source = static_cast<std::size_t> ((start + i) & (2 * size - 1));
        const auto k = static_cast<std::size_t> (i);
        fourier.samples()[k] = { input[0][source] * window[k], input[1][source] * window[k] };
    }
}

void TideMixer::transform (int pass, int from, int to)
{
    if (pass < fourier.numPasses() || ! silent)
        fourier.run (pass, from, to);
}

// Separates the two channels and keeps the spectrum.
void TideMixer::store (int, int from, int to)
{
    if (from == 0)
    {
        newest = (newest + 1) % capacity;
        held = std::min (held + 1, capacity);
    }
    const auto& spectrum = fourier.spectrum();
    const auto row = static_cast<std::size_t> (newest) * static_cast<std::size_t> (bins);
    for (int i = from; i < to; ++i)
    {
        const auto k = static_cast<std::size_t> (i);
        const auto a = spectrum[k];
        const auto b = std::conj (spectrum[static_cast<std::size_t> ((size - i) & (size - 1))]);
        const auto left = 0.5f * (a + b);
        const auto d = 0.5f * (a - b);
        const Complex right { d.imag(), -d.real() };
        history[0][row + k] = left;
        history[1][row + k] = right;
        before += static_cast<double> (std::norm (left) + std::norm (right));
    }
    if (to == bins)
    {
        quiet = before < silence ? std::min (quiet + 1, capacity) : 0;
        silent = quiet > static_cast<int> (std::ceil (frameFlow));
        before = 0.0;
    }
}

TideMixer::Complex TideMixer::read (std::size_t channel, int back, int bin) const
{
    if (back >= held)
        return {};
    const int row = newest >= back ? newest - back : newest - back + capacity;
    return history[channel][static_cast<std::size_t> (row) * static_cast<std::size_t> (bins) + static_cast<std::size_t> (bin)];
}

TideMixer::Complex TideMixer::readBoth (int back, int bin) const
{
    const auto left = read (0, back, bin), right = read (1, back, bin);
    return { left.real() + right.real() * aside.real() - right.imag() * aside.imag(),
             left.imag() + right.real() * aside.imag() + right.imag() * aside.real() };
}

void TideMixer::placeWaves (int, int from, int to)
{
    if (silent)
        return;
    // Right after TIDE is switched on, the first complete spectrum stands in for those that are missing.
    const int furthest = std::max (0, held - 1 - size / hop);
    for (int i = from; i < to; ++i)
    {
        const auto k = static_cast<std::size_t> (i);
        const float at = frameCycles - frameWaves * place[k] + tide::mostWaves;
        const float crest = wave[static_cast<std::size_t> ((at - std::floor (at)) * waveSize) & (waveSize - 1)];
        strength[k] = crest;
        wanted[k] = std::min (static_cast<int> (frameFlow * crest + 0.5f), furthest);
    }
}

void TideMixer::findPeaks (int, int from, int to)
{
    if (silent)
        return;
    if (from == 0)
        peaks.clear();
    const auto level = [this] (int i) { return std::norm (readBoth (wanted[static_cast<std::size_t> (i)], i)); };
    const int first = std::max (2, from), last = std::min (bins - 2, to);
    if (first >= last)
        return;
    std::array<float, 5> near { level (first - 2), level (first - 1), level (first), level (first + 1), 0.0f };
    for (int i = first; i < last; ++i)
    {
        near[4] = level (i + 2);
        if (near[2] > near[1] && near[2] >= near[3] && near[2] > near[0] && near[2] >= near[4])
            peaks.push_back (i);
        std::copy (near.begin() + 1, near.end(), near.begin());
    }
}

// Decides from which spectrum the bins around one of them read. When that changes, the sound goes on from the
// phase last heard, so held notes neither dip nor change pitch.
void TideMixer::turnTo (int back, int bin, int from, int to)
{
    const auto k = static_cast<std::size_t> (bin);
    const bool isNew = std::norm (readBoth (back, bin)) > attack * std::norm (heard[k]);
    if (isNew || back != lag[k])
    {
        // An attack keeps its own phases, which keep it sharp.
        Complex turned { 1.0f };
        if (! isNew)
        {
            const auto a = heard[k], b = readBoth (back + 1, bin);
            const Complex step { a.real() * b.real() + a.imag() * b.imag(), a.imag() * b.real() - a.real() * b.imag() };
            const float length = std::sqrt (std::norm (step));
            turned = length > 1.0e-18f ? step / length : Complex { 1.0f };
        }
        std::fill (turn.begin() + from, turn.begin() + to, turned);
    }
    std::fill (lag.begin() + from, lag.begin() + to, back);
}

// The bins of one partial move together. The others, between the notes, move on their own.
void TideMixer::settle (int, int from, int to)
{
    if (silent)
        return;
    if (from == 0)
        settledBins = settledPeaks = 0;
    const auto alone = [this] (int last)
    {
        for (; settledBins < last; ++settledBins)
            turnTo (wanted[static_cast<std::size_t> (settledBins)], settledBins, settledBins, settledBins + 1);
    };
    const int numPeaks = static_cast<int> (peaks.size());
    const auto peakAt = [this] (int i) { return peaks[static_cast<std::size_t> (i)]; };
    for (; settledPeaks < numPeaks && peakAt (settledPeaks) < to; ++settledPeaks)
    {
        const int peak = peakAt (settledPeaks);
        alone (std::max (settledBins, peak - partialReach));
        const int last = std::min (settledPeaks + 1 < numPeaks ? (peak + peakAt (settledPeaks + 1)) / 2 + 1 : bins, peak + partialReach + 1);
        turnTo (wanted[static_cast<std::size_t> (peak)], peak, settledBins, last);
        settledBins = last;
    }
    // The bins just before the next peak wait for it.
    if (settledPeaks == numPeaks || peakAt (settledPeaks) - partialReach >= to)
        alone (std::max (settledBins, to));
    else
        alone (std::max (settledBins, peakAt (settledPeaks) - partialReach));
}

void TideMixer::build (int, int from, int to)
{
    if (silent)
    {
        std::fill (heard.begin() + from, heard.begin() + to, Complex {});
        return;
    }
    auto& spectrum = fourier.spectrum();
    for (int i = from; i < to; ++i)
    {
        const auto k = static_cast<std::size_t> (i);
        const auto times = [] (Complex a, Complex b) { return Complex { a.real() * b.real() - a.imag() * b.imag(), a.real() * b.imag() + a.imag() * b.real() }; };
        auto left = times (read (0, lag[k], i), turn[k]);
        auto right = times (read (1, lag[k], i), turn[k]);
        heard[k] = left + times (right, aside);
        const double energy = static_cast<double> (std::norm (left) + std::norm (right));
        const float gain = frameSwell > 0.0f ? std::exp2 (frameSwell * mostSwell * (strength[k] - 0.5f)) : 1.0f;
        before += energy;
        after += static_cast<double> (gain * gain) * energy;
        left *= gain;
        right *= gain;
        if (i == 0 || i == size / 2)
        {
            spectrum[k] = { left.real(), right.real() };
            continue;
        }
        spectrum[k] = { left.real() - right.imag(), left.imag() + right.real() };
        spectrum[static_cast<std::size_t> (size - i)] = { left.real() + right.imag(), right.real() - left.imag() };
    }
}

// The other regions give way when one rises, so the whole keeps its level.
void TideMixer::addFrame (int, int from, int to)
{
    if (silent)
        return;
    const float gain = static_cast<float> (std::sqrt (after > 0.0 ? before / after : 1.0)) / 1.5f / static_cast<float> (size);
    const auto start = time - time % hop + hop / 2;
    for (int i = from; i < to; ++i)
    {
        const auto target = static_cast<std::size_t> ((start + i) & (2 * size - 1));
        const auto k = static_cast<std::size_t> (i);
        output[0][target] += gain * fourier.samples()[k].real() * window[k];
        output[1][target] += gain * fourier.samples()[k].imag() * window[k];
    }
}

void TideMixer::makeLate (const float* left, const float* right, float* lateLeft, float* lateRight, int numSamples)
{
    for (int i = 0; i < numSamples; ++i)
    {
        const auto source = static_cast<std::size_t> ((time + i - latency()) & (2 * size - 1));
        const float amount = lateness.next();
        lateLeft[i] = left[i] + amount * (input[0][source] - left[i]);
        lateRight[i] = right[i] + amount * (input[1][source] - right[i]);
    }
}

void TideMixer::process (float* left, float* right, int numSamples)
{
    if (! engaged)
        return;
    const auto mask = static_cast<std::int64_t> (2 * size - 1);
    for (int i = 0; i < numSamples; ++i, ++time)
    {
        const auto at = static_cast<std::size_t> (time & mask);
        input[0][at] = left[i];
        input[1][at] = right[i];
        if (warmUp > 0)
            --warmUp;
        const float amount = blend.next();
        left[i] += amount * (output[0][at] - left[i]);
        right[i] += amount * (output[1][at] - right[i]);
        output[0][at] = output[1][at] = 0.0f;
    }
}

} // namespace nebula
