#pragma once

#include <juce_core/juce_core.h>

namespace nebula::ui
{

// One line on what a control does to the sound. The header shows it while the mouse is on the control, so it
// must fit on one line there. LFO 1 and LFO 2 share theirs. Empty for an unknown parameter.
juce::String hintFor (const juce::String& parameterID);

// The same for one choice of a menu, counted from 0. Empty when the names say it all.
juce::String hintForChoice (const juce::String& parameterID, int choice);

} // namespace nebula::ui
