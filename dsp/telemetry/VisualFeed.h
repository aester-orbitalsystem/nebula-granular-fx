#pragma once

#include "../algorithms/Afterimage.h"
#include "../algorithms/Drift.h"
#include "../algorithms/Orbit.h"
#include "../fx/FxParams.h"
#include "../modulation/Lfo.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cstddef>

namespace nebula
{

// One thread writes and one reads. Neither ever waits.
template <typename T, int capacity>
class SpscQueue
{
public:
    // Returns how many were stored. The rest did not fit.
    int push (const T* values, int count)
    {
        const auto end = written.load (std::memory_order_relaxed);
        const auto space = static_cast<std::size_t> (capacity) - (end - read.load (std::memory_order_acquire));
        const auto n = std::min (space, static_cast<std::size_t> (std::max (0, count)));
        for (std::size_t i = 0; i < n; ++i)
            slots[(end + i) % slots.size()] = values[i];
        written.store (end + n, std::memory_order_release);
        return static_cast<int> (n);
    }

    int pop (T* values, int most)
    {
        const auto start = read.load (std::memory_order_relaxed);
        const auto ready = written.load (std::memory_order_acquire) - start;
        const auto n = std::min (ready, static_cast<std::size_t> (std::max (0, most)));
        for (std::size_t i = 0; i < n; ++i)
            values[i] = slots[(start + i) % slots.size()];
        read.store (start + n, std::memory_order_release);
        return static_cast<int> (n);
    }

    // Call from the reading thread.
    void discard() { read.store (written.load (std::memory_order_acquire), std::memory_order_release); }

private:
    static_assert (capacity > 0 && (capacity & (capacity - 1)) == 0, "positions wrap correctly only for powers of two");
    std::array<T, static_cast<std::size_t> (capacity)> slots {};
    std::atomic<std::size_t> written { 0 }, read { 0 };
};

struct GrainEvent
{
    float delaySeconds = 0.0f;   // how far back it reads: from now, or from the freeze point
    float pan = 0.0f;            // -1 = left, 1 = right. WIDTH can move it further out.
    float seconds = 0.0f;        // how long it lasts
    float level = 1.0f;          // 1, or less for the quieter grains of JITTER
    bool backwards = false;
    bool isImage = false;        // plays an image of AFTERIMAGE
};

// What the engine is using now, after modulation. SYNC values are converted to ms and overlap.
struct VisualValues
{
    double sampleRate = 48000.0;
    float sizeMs = 0.0f;
    float overlap = 0.0f;
    float texture = 0.0f;
    float mix = 0.0f;
    float pitchSemitones = 0.0f;
    bool freeze = false;
    float stretch = 0.0f;   // from 0 to 0.9
};

// What the algorithm in use does now, after modulation, with the lengths that SYNC gives. Only its own part is up to
// date. All floats, so that they cross to the picture one by one.
struct AlgorithmNow
{
    float algorithm = 0.0f;                     // an Algorithm
    float orbitCycle = 0.0f, orbitRadius = 0.0f, orbitGapSeconds = 0.0f, resonance = 0.0f;   // cycles are from 0 to 1
    float glow = 0.0f, diffuse = 0.0f, bloomSeconds = 0.0f, tint = 0.0f;
    float tideCycle = 0.0f, flowSeconds = 0.0f, swell = 0.0f, waves = 1.0f;
    float expose = 0.0f;
    float driftCycles = 0.0f, reachSeconds = 0.0f;   // in SYNC they start again after two
    std::array<float, drift::numCurrents> delays {}, speeds {};   // seconds back, and seconds a second into the past
    std::array<float, 2> lfoCycles {}, lfoTurns {};   // without START: the part of the cycle, and the whole cycles before
    std::array<float, 2> lfoValues {};   // with DEPTH, from -1 to 1
};

// How loud every band of frequencies is, for the pictures in ADV.
struct HeardNow
{
    fx::Bands grains = fx::noBands;                            // before the algorithms change them
    std::array<fx::Bands, orbit::numSatellites> satellites { fx::noBands, fx::noBands, fx::noBands };
    afterimage::Forms images {};                               // in the order of the images
};

// Where grains read now, with everything that moves it, in seconds before the present.
struct ReadZone
{
    float start = 0.0f;
    float length = 0.0f;              // from there further back
    float secondsPerQuarter = 0.5f;
};

// Carries what the engine really does from the audio thread to the picture. When the picture is closed
// nothing is written, and when it falls behind the newest data is dropped. The nebula and ADV each have a queue of
// grains, because they are drawn on different threads.
class VisualFeed
{
public:
    static constexpr int audioCapacity = 32768;
    static constexpr int grainCapacity = 1024;
    static constexpr int peaksPerSecond = 100;
    static constexpr int numPeaks = 4 * peaksPerSecond;
    using Peaks = std::array<float, numPeaks>;

    VisualFeed()
    {
        setFx ({});
        setHeard ({});
    }

    // Reading side. One thread at a time.
    void open()
    {
        audio.discard();
        grains.discard();
        isOpen.store (true, std::memory_order_release);
    }
    void close() { isOpen.store (false, std::memory_order_release); }

    // The same for ADV, on its own thread.
    void openGrains()
    {
        plainGrains.discard();
        grainsAreOpen.store (true, std::memory_order_release);
    }
    void closeGrains() { grainsAreOpen.store (false, std::memory_order_release); }
    int readPlainGrains (GrainEvent* events, int most) { return plainGrains.pop (events, most); }

    // Always up to date, like the modulation below.
    ReadZone zone() const { return { zoneStart.load (relaxed), zoneLength.load (relaxed), quarter.load (relaxed) }; }
    float grainMs() const { return shownMs.load (relaxed); }
    float grainOverlap() const { return shownOverlap.load (relaxed); }
    float level() const { return wetLevel.load (relaxed); }          // of the processed sound: its peaks, falling slowly
    unsigned timesProcessed() const { return processed.load (relaxed); }
    // The last four seconds of the recording, the newest first. Returns how many peaks were ever added.
    unsigned readPeaks (Peaks& newestFirst) const
    {
        const auto end = peaksAdded.load (std::memory_order_acquire);
        for (unsigned i = 0; i < newestFirst.size(); ++i)
            newestFirst[i] = i < end ? peaks[(end - 1 - i) % peaks.size()].load (relaxed) : 0.0f;
        return end;
    }

    int readAudio (float* mono, int most) { return audio.pop (mono, most); }
    int readGrains (GrainEvent* events, int most) { return grains.pop (events, most); }
    VisualValues values() const
    {
        return { sampleRate.load (relaxed), sizeMs.load (relaxed), overlap.load (relaxed), texture.load (relaxed),
                 mix.load (relaxed), pitchSemitones.load (relaxed), freeze.load (relaxed), stretch.load (relaxed) };
    }

    // What the LFOs add now, for the controls. Always up to date, even while the picture is closed.
    Modulation modulation() const
    {
        std::array<float, numShifts> values;
        for (std::size_t i = 0; i < numShifts; ++i)
            values[i] = shifts[i].load (relaxed);
        return std::bit_cast<Modulation> (values);
    }

    // AFTERIMAGE's images now. Those at level 0 are not there.
    afterimage::Pictures images() const
    {
        afterimage::Pictures out;
        for (std::size_t i = 0; i < out.size(); ++i)
            out[i] = { pictures[i][0].load (relaxed), pictures[i][1].load (relaxed), pictures[i][2].load (relaxed), pictures[i][3].load (relaxed) };
        return out;
    }

    // Only up to date while ADV is open.
    HeardNow heard() const
    {
        std::array<float, numHeardValues> values;
        for (std::size_t i = 0; i < values.size(); ++i)
            values[i] = heardValues[i].load (relaxed);
        return std::bit_cast<HeardNow> (values);
    }

    AlgorithmNow algorithm() const
    {
        std::array<float, numAlgorithmValues> values;
        for (std::size_t i = 0; i < values.size(); ++i)
            values[i] = algorithmValues[i].load (relaxed);
        return std::bit_cast<AlgorithmNow> (values);
    }

    // The same for the FX tab. It is only kept up to date while that is open.
    void openFx() { fxIsOpen.store (true, std::memory_order_release); }
    void closeFx() { fxIsOpen.store (false, std::memory_order_release); }
    FxNow fx() const
    {
        std::array<float, numFxValues> values;
        for (std::size_t i = 0; i < values.size(); ++i)
            values[i] = fxValues[i].load (relaxed);
        return std::bit_cast<FxNow> (values);
    }

    // Where ORBIT's satellites are now.
    orbit::Places satellites() const
    {
        orbit::Places places;
        for (std::size_t i = 0; i < places.size(); ++i)
            places[i] = { pans[i].load (relaxed), distances[i].load (relaxed) };
        return places;
    }

    // Audio thread.
    void setSatellites (const orbit::Places& places)
    {
        for (std::size_t i = 0; i < places.size(); ++i)
        {
            pans[i].store (places[i].pan, relaxed);
            distances[i].store (places[i].distance, relaxed);
        }
    }
    void setAlgorithm (const AlgorithmNow& now)
    {
        const auto values = std::bit_cast<std::array<float, numAlgorithmValues>> (now);
        for (std::size_t i = 0; i < values.size(); ++i)
            algorithmValues[i].store (values[i], relaxed);
    }
    void setHeard (const HeardNow& now)
    {
        const auto values = std::bit_cast<std::array<float, numHeardValues>> (now);
        for (std::size_t i = 0; i < values.size(); ++i)
            heardValues[i].store (values[i], relaxed);
    }
    bool wantsFx() const { return fxIsOpen.load (std::memory_order_acquire); }
    void setFx (const FxNow& now)
    {
        const auto values = std::bit_cast<std::array<float, numFxValues>> (now);
        for (std::size_t i = 0; i < values.size(); ++i)
            fxValues[i].store (values[i], relaxed);
    }
    void setImages (const afterimage::Pictures& shown)
    {
        for (std::size_t i = 0; i < shown.size(); ++i)
        {
            pictures[i][0].store (shown[i].pan, relaxed);
            pictures[i][1].store (shown[i].level, relaxed);
            pictures[i][2].store (shown[i].blur, relaxed);
            pictures[i][3].store (shown[i].number, relaxed);
        }
    }
    void setModulation (const Modulation& m)
    {
        const auto values = std::bit_cast<std::array<float, numShifts>> (m);
        for (std::size_t i = 0; i < numShifts; ++i)
            shifts[i].store (values[i], relaxed);
    }
    bool wantsData() const { return isOpen.load (std::memory_order_acquire); }
    bool wantsGrains() const { return grainsAreOpen.load (std::memory_order_acquire); }
    void grainStarted (const GrainEvent& event, bool isPlain)
    {
        if (wantsData())
            grains.push (&event, 1);
        if (isPlain && wantsGrains())
            plainGrains.push (&event, 1);
    }
    void setZone (const ReadZone& z)
    {
        zoneStart.store (z.start, relaxed);
        zoneLength.store (z.length, relaxed);
        quarter.store (z.secondsPerQuarter, relaxed);
    }
    void setSize (float ms, float overlapping)
    {
        shownMs.store (ms, relaxed);
        shownOverlap.store (overlapping, relaxed);
    }
    void setLevel (float peakNow)
    {
        wetLevel.store (peakNow, relaxed);
        processed.fetch_add (1, relaxed);
    }
    void addPeak (float value)
    {
        const auto n = peaksAdded.load (relaxed);
        peaks[n % peaks.size()].store (value, relaxed);
        peaksAdded.store (n + 1, std::memory_order_release);
    }
    void addAudio (const float* mono, int count) { audio.push (mono, count); }
    void setValues (const VisualValues& v)
    {
        sampleRate.store (v.sampleRate, relaxed);
        sizeMs.store (v.sizeMs, relaxed);
        overlap.store (v.overlap, relaxed);
        texture.store (v.texture, relaxed);
        mix.store (v.mix, relaxed);
        pitchSemitones.store (v.pitchSemitones, relaxed);
        freeze.store (v.freeze, relaxed);
        stretch.store (v.stretch, relaxed);
    }

private:
    static constexpr std::size_t numShifts = sizeof (Modulation) / sizeof (float);
    static constexpr std::size_t numAlgorithmValues = sizeof (AlgorithmNow) / sizeof (float);
    static constexpr std::size_t numFxValues = sizeof (FxNow) / sizeof (float);
    static constexpr std::size_t numHeardValues = sizeof (HeardNow) / sizeof (float);
    static constexpr auto relaxed = std::memory_order_relaxed;

    SpscQueue<float, audioCapacity> audio;
    SpscQueue<GrainEvent, grainCapacity> grains, plainGrains;
    std::atomic<bool> isOpen { false }, grainsAreOpen { false }, fxIsOpen { false };
    std::atomic<float> zoneStart { 0.0f }, zoneLength { 0.0f }, quarter { 0.5f }, shownMs { 0.0f }, shownOverlap { 0.0f }, wetLevel { 0.0f };
    std::atomic<unsigned> processed { 0 }, peaksAdded { 0 };
    std::array<std::atomic<float>, 512> peaks {};   // more than are shown, so writing never reaches the oldest one shown
    std::atomic<double> sampleRate { 48000.0 };
    std::atomic<float> sizeMs { 120.0f }, overlap { 4.0f }, texture { 0.0f }, mix { 0.5f },   // until the engine reports
                        pitchSemitones { 0.0f }, stretch { 0.0f };
    std::atomic<bool> freeze { false };
    std::array<std::atomic<float>, numShifts> shifts {};
    std::array<std::atomic<float>, numAlgorithmValues> algorithmValues {};
    std::array<std::atomic<float>, numFxValues> fxValues {};
    std::array<std::atomic<float>, numHeardValues> heardValues {};
    std::array<std::atomic<float>, orbit::numSatellites> pans {}, distances {};
    std::array<std::array<std::atomic<float>, 4>, afterimage::mostImages> pictures {};
};

} // namespace nebula
