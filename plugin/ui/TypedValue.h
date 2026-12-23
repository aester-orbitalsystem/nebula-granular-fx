#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <optional>

namespace nebula::ui
{

// The value that someone typed for a parameter, brought back to its limits, or nothing when it cannot be read. Takes
// the ways the controls write values and the usual others: "350", "350 ms", "0,35 s", "-6 dB", "L 30", "1/8T", "2 BARS".
// A number alone is in the unit of the value shown, so that 2 means two seconds where the control says 1.20 s.
std::optional<float> typedValue (const juce::String& typed, const juce::RangedAudioParameter&, const juce::String& shown);

} // namespace nebula::ui
