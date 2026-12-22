#pragma once

#include "modulation/Lfo.h"

#include <juce_core/juce_core.h>

#include <array>
#include <atomic>
#include <optional>

namespace nebula
{

inline constexpr int numLfos = 2;

// The controls that each LFO moves, and how far: a share of its DEPTH from -1 to 1, or nothing.
class LfoAmounts
{
public:
    std::optional<float> get (int lfo, ModTarget t) const { return places[index (lfo)][index (t)]; }
    void set (int lfo, ModTarget t, std::optional<float> amount) { places[index (lfo)][index (t)] = amount; }
    int count (int lfo) const;
    bool isCloseTo (const LfoAmounts&) const;   // as close as a preset stores them

    // In percent, by the name of the parameter. What does not make sense is left out.
    juce::var toVar() const;
    static LfoAmounts fromVar (const juce::var&);

private:
    template <typename T> static std::size_t index (T value) { return static_cast<std::size_t> (value); }
    std::array<std::array<std::optional<float>, numModTargets>, numLfos> places {};
};

// Adds what the old Target parameters move, at 100 %. An amount for the same control comes first.
LfoAmounts withOldTargets (LfoAmounts, const std::array<ModTarget, numLfos>& targets);

// The parameter that a target moves in FREE. Its ID names the target in projects and presets. Empty for off.
juce::String parameterOf (ModTarget);

// The same amounts, shared with the audio thread without locking.
class SharedLfoAmounts
{
public:
    SharedLfoAmounts() { write ({}); }
    LfoAmounts read() const;
    void write (const LfoAmounts&);
    std::optional<float> get (int lfo, ModTarget t) const
    {
        const float amount = places[static_cast<std::size_t> (lfo)][static_cast<std::size_t> (t)].load (std::memory_order_relaxed);
        return amount < -1.0f ? std::nullopt : std::optional { amount };
    }
    void set (int lfo, ModTarget t, std::optional<float> amount)
    {
        places[static_cast<std::size_t> (lfo)][static_cast<std::size_t> (t)].store (amount.value_or (nothing), std::memory_order_relaxed);
    }

private:
    static constexpr float nothing = -2.0f;
    std::array<std::array<std::atomic<float>, numModTargets>, numLfos> places;
};

} // namespace nebula
