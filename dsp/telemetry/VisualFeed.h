#pragma once

#include "../modulation/Lfo.h"

#include <algorithm>
#include <array>
#include <atomic>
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
    float pan = 0.0f;            // -1 = left, 1 = right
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
};

// Carries what the engine really does from the audio thread to the picture. When the picture is closed
// nothing is written, and when it falls behind the newest data is dropped.
class VisualFeed
{
public:
    static constexpr int audioCapacity = 32768;
    static constexpr int grainCapacity = 1024;

    // Reading side. One thread at a time.
    void open()
    {
        audio.discard();
        grains.discard();
        isOpen.store (true, std::memory_order_release);
    }
    void close() { isOpen.store (false, std::memory_order_release); }
    int readAudio (float* mono, int most) { return audio.pop (mono, most); }
    int readGrains (GrainEvent* events, int most) { return grains.pop (events, most); }
    VisualValues values() const
    {
        return { sampleRate.load (relaxed), sizeMs.load (relaxed), overlap.load (relaxed), texture.load (relaxed),
                 mix.load (relaxed), pitchSemitones.load (relaxed), freeze.load (relaxed) };
    }

    // What the LFOs add now, for the controls. Always up to date, even while the picture is closed.
    Modulation modulation() const
    {
        return { size.load (relaxed), density.load (relaxed), position.load (relaxed), textureShift.load (relaxed),
                 mixShift.load (relaxed), reach.load (relaxed), wander.load (relaxed) };
    }

    // Audio thread.
    void setModulation (const Modulation& m)
    {
        size.store (m.size, relaxed);
        density.store (m.density, relaxed);
        position.store (m.position, relaxed);
        textureShift.store (m.texture, relaxed);
        mixShift.store (m.mix, relaxed);
        reach.store (m.reach, relaxed);
        wander.store (m.wander, relaxed);
    }
    bool wantsData() const { return isOpen.load (std::memory_order_acquire); }
    void grainStarted (const GrainEvent& event) { grains.push (&event, 1); }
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
    }

private:
    static constexpr auto relaxed = std::memory_order_relaxed;

    SpscQueue<float, audioCapacity> audio;
    SpscQueue<GrainEvent, grainCapacity> grains;
    std::atomic<bool> isOpen { false };
    std::atomic<double> sampleRate { 48000.0 };
    std::atomic<float> sizeMs { 0.0f }, overlap { 0.0f }, texture { 0.0f }, mix { 0.0f }, pitchSemitones { 0.0f };
    std::atomic<bool> freeze { false };
    std::atomic<float> size { 0.0f }, density { 0.0f }, position { 0.0f }, textureShift { 0.0f }, mixShift { 0.0f }, reach { 0.0f }, wander { 0.0f };
};

} // namespace nebula
