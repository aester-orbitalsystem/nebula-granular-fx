#pragma once

#include "Presets.h"

namespace nebula
{

// RANDOM: a new sound, drawn within ranges that stay musical. What sets the level, the key and the time is taken from
// "now", the sound as it is: IN, OUT, MIX, PITCH, SYNC and MONO LOW. FREEZE, BYPASS and CLEAN LOW belong to no preset.
Preset randomSound (const Preset& now, juce::Random&);
bool isRandomSound (const Preset&);

} // namespace nebula
