#include "Connections.h"

namespace nebula
{

namespace
{
// In the order of ModTarget.
constexpr std::array<const char*, numModTargets> names {
    "", "size", "density", "position", "texture", "mix", "driftReach", "driftWander", "shape", "reverse", "memory", "stretch",
    "orbitRadius", "orbitGap", "haloGlow", "haloDiffuse", "haloTint", "tideFlow", "tideSwell", "tideWaves", "afterExpose", "afterBlur",
    "spread", "jitter", "range", "roam", "width", "pan", "driftRate", "orbitRate", "tideRate", "afterRate", "haloBloom", "afterLinger",
    "stretchTime", "monoLow", "siftAmount", "siftTilt", "smearAmount", "smearLength", "combFreq", "combRing", "combAmount", "sinkDepth", "sinkTail",
    "recastAmount", "recastNotes", "recastBright", "auroraWidth", "auroraRate", "spiralRate", "spiralAmount" };

juce::String nameOf (int lfo) { return "lfo" + juce::String (lfo + 1); }
}

juce::String parameterOf (ModTarget t) { return names[static_cast<std::size_t> (t)]; }

int LfoAmounts::count (int lfo) const
{
    const auto& of = places[index (lfo)];
    return static_cast<int> (std::count_if (of.begin(), of.end(), [] (const auto& amount) { return amount.has_value(); }));
}

bool LfoAmounts::isCloseTo (const LfoAmounts& other) const
{
    for (std::size_t lfo = 0; lfo < places.size(); ++lfo)
        for (std::size_t t = 0; t < numModTargets; ++t)
            if (const auto &a = places[lfo][t], &b = other.places[lfo][t]; a.has_value() != b.has_value() || std::abs (a.value_or (0.0f) - b.value_or (0.0f)) > 0.00051f)
                return false;
    return true;
}

juce::var LfoAmounts::toVar() const
{
    auto* all = new juce::DynamicObject;
    const juce::var result { all };
    for (int lfo = 0; lfo < numLfos; ++lfo)
    {
        auto* list = new juce::DynamicObject;
        all->setProperty (nameOf (lfo), list);
        for (std::size_t t = 1; t < numModTargets; ++t)
            if (const auto amount = places[index (lfo)][t])
                list->setProperty (names[t], std::round (1000.0 * static_cast<double> (*amount)) / 10.0);
    }
    return result;
}

LfoAmounts LfoAmounts::fromVar (const juce::var& stored)
{
    LfoAmounts result;
    for (int lfo = 0; lfo < numLfos; ++lfo)
        for (std::size_t t = 1; t < numModTargets; ++t)
        {
            const auto amount = stored[juce::Identifier { nameOf (lfo) }][juce::Identifier { names[t] }];
            if ((amount.isDouble() || amount.isInt() || amount.isInt64()) && std::isfinite (static_cast<double> (amount)))
                result.places[index (lfo)][t] = static_cast<float> (juce::jlimit (-1.0, 1.0, static_cast<double> (amount) / 100.0));
        }
    return result;
}

LfoAmounts withOldTargets (LfoAmounts amounts, const std::array<ModTarget, numLfos>& targets)
{
    for (int lfo = 0; lfo < numLfos; ++lfo)
        if (const auto t = targets[static_cast<std::size_t> (lfo)]; t != ModTarget::off && ! amounts.get (lfo, t).has_value())
            amounts.set (lfo, t, 1.0f);
    return amounts;
}

LfoAmounts SharedLfoAmounts::read() const
{
    LfoAmounts result;
    for (int lfo = 0; lfo < numLfos; ++lfo)
        for (std::size_t t = 1; t < numModTargets; ++t)
            result.set (lfo, static_cast<ModTarget> (t), get (lfo, static_cast<ModTarget> (t)));
    return result;
}

void SharedLfoAmounts::write (const LfoAmounts& amounts)
{
    for (int lfo = 0; lfo < numLfos; ++lfo)
        for (std::size_t t = 0; t < numModTargets; ++t)
            set (lfo, static_cast<ModTarget> (t), t == 0 ? std::nullopt : amounts.get (lfo, static_cast<ModTarget> (t)));
}

} // namespace nebula
