#include "Locks.h"

#include <algorithm>
#include <map>

namespace nebula
{

namespace
{
const std::map<juce::String, juce::StringArray>& panels()
{
    static const std::map<juce::String, juce::StringArray> all {
        { "GRAIN ENGINE", { "shape", "size", "density", "spread", "jitter", "reverse" } },
        { "POSITION", { "position", "range", "roam", "stretch", "stretchTime", "memory", "freezeMode", "freezeStart", "freezeLength" } },
        { "SPATIAL", { "width", "pan" } },
        { "ALGORITHM", { "algorithm", "driftReach", "driftRate", "driftWander", "driftReverse", "orbitRadius", "orbitRate", "orbitGap", "orbitResonance", "orbitPlay",
                         "haloGlow", "haloDiffuse", "haloBloom", "haloTint", "tideFlow", "tideRate", "tideSwell", "tideWaves", "afterExpose", "afterRate", "afterLinger", "afterBlur" } },
        { "MODULATION", { Locks::movement, "lfo1Rate", "lfo1Depth", "lfo2Rate", "lfo2Depth" } },
        { "SPECTRAL", { "siftAmount", "siftTilt", "smearAmount", "smearLength", "auroraWidth", "auroraRate" } },
    };
    return all;
}
}

const juce::StringArray& Locks::everything()
{
    static const auto all = []
    {
        juce::StringArray ids { "texture", "recastAmount", "recastNotes", "recastBright", "combFreq", "combRing", "combAmount", "sinkDepth", "sinkTail" };
        for (const auto& panel : panels())
            ids.addArray (panel.second);
        return ids;
    }();
    return all;
}

bool Locks::canLock (const juce::String& id) { return everything().contains (id); }

const juce::StringArray& Locks::ofPanel (const juce::String& title)
{
    static const juce::StringArray none;
    const auto found = panels().find (title);
    return found != panels().end() ? found->second : none;
}

bool Locks::has (const juce::String& id) const
{
    const juce::ScopedLock lock { mutex };
    return locked.contains (id);
}

bool Locks::hasAll (const juce::StringArray& ids) const
{
    const juce::ScopedLock lock { mutex };
    return ! ids.isEmpty() && std::ranges::all_of (ids, [&] (const auto& id) { return locked.contains (id); });
}

bool Locks::isEmpty() const
{
    const juce::ScopedLock lock { mutex };
    return locked.isEmpty();
}

void Locks::toggle (const juce::StringArray& ids)
{
    {
        const juce::ScopedLock lock { mutex };
        if (hasAll (ids))
        {
            for (const auto& id : ids)
                locked.removeString (id);
            if (ids.size() == 1)
                freeUnseen (ids[0]);
        }
        else
            locked.mergeArray (ids);
        ++changes;
    }
    juce::NullCheckedInvocation::invoke (onChange);
}

void Locks::freeUnseen (const juce::String& justFreed)
{
    static const juce::StringArray nameless { movement, "algorithm", "driftReverse", "orbitResonance", "orbitPlay", "freezeMode", "freezeStart", "freezeLength" };
    // The panel ALGORITHM shows the names of one algorithm at a time.
    const auto isSeenWith = [&] (const juce::String& id)
    {
        for (const char* algorithm : { "drift", "orbit", "halo", "tide", "after" })
            if (justFreed.startsWith (algorithm))
                return id.startsWith (algorithm);
        return true;
    };
    for (const auto& panel : panels())
    {
        const auto& ids = panel.second;
        const bool hasUnseen = std::ranges::any_of (ids, [&] (const auto& id) { return nameless.contains (id) && locked.contains (id); });
        const bool isSeen = std::ranges::any_of (ids, [&] (const auto& id) { return ! nameless.contains (id) && isSeenWith (id) && locked.contains (id); });
        if (ids.contains (justFreed) && hasUnseen && ! isSeen)
            for (const auto& id : ids)
                locked.removeString (id);
    }
}

void Locks::clear()
{
    set ({});
    juce::NullCheckedInvocation::invoke (onChange);
}

juce::StringArray Locks::all() const
{
    const juce::ScopedLock lock { mutex };
    return locked;
}

void Locks::set (const juce::StringArray& ids)
{
    const juce::ScopedLock lock { mutex };
    locked.clear();
    for (const auto& id : ids)
        if (canLock (id))
            locked.addIfNotAlreadyThere (id);
    ++changes;
}

} // namespace nebula
