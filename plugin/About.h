#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace nebula
{

// The same number as the installer's, for example 0.1.0-alpha.2. CMake sets it: -DNEBULA_VERSION=...
juce::String pluginVersion();

// What helps to understand a report of a problem, one fact on a line. It names nobody, and holds no path.
// The graphics card is empty until the nebula has drawn.
juce::String supportInfo (const juce::AudioProcessor&, const juce::String& graphicsCard);

} // namespace nebula
