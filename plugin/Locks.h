#pragma once

#include <juce_core/juce_core.h>

#include <atomic>

namespace nebula
{

// The settings that RANDOM leaves alone, by the ID of their parameter. A setting that has a second parameter for SYNC goes
// by the first. They belong to the project and not to a preset, so loading one changes no lock.
class Locks
{
public:
    // IN, OUT, MIX, PITCH and MONO LOW never move, so there is nothing to lock.
    static bool canLock (const juce::String& id);
    static const juce::StringArray& everything();   // that can be locked
    // What the title of a panel locks. Empty for a panel that has no such title.
    static const juce::StringArray& ofPanel (const juce::String& title);
    // What the LFOs do as a whole: their settings and what they move.
    static constexpr const char* movement = "movement";

    bool has (const juce::String& id) const;
    bool hasAll (const juce::StringArray& ids) const;
    bool isEmpty() const;
    void toggle (const juce::StringArray& ids);   // locks them all, or frees them if they all are
    void clear();
    int version() const { return changes; }       // another one after each change

    juce::StringArray all() const;
    void set (const juce::StringArray&);          // what cannot be locked is left out

private:
    juce::CriticalSection mutex;   // hosts save and restore on any thread
    juce::StringArray locked;
    std::atomic<int> changes { 0 };
};

} // namespace nebula
