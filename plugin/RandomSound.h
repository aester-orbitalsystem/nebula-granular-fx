#pragma once

#include "Locks.h"
#include "Presets.h"

namespace nebula
{

// RANDOM: a new sound, drawn within ranges that stay musical. What sets the level, the key and the time is taken from
// "now", the sound as it is: IN, OUT, MIX, PITCH, SYNC and MONO LOW. FREEZE, BYPASS and CLEAN LOW belong to no preset.
// So is all that is locked. A locked setting of an algorithm or an effect keeps that one in use, and the LFOs that move a
// locked setting go on as they were.
Preset randomSound (const Preset& now, const Locks&, juce::Random&);
bool isRandomSound (const Preset&);

} // namespace nebula
