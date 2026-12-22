#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace nebula
{

// The same number as the installer's, for example 0.1.0-alpha.2. CMake sets it: -DNEBULA_VERSION=...
juce::String pluginVersion();

// What helps to understand a report of a problem. It names nobody, and holds no path.
struct Setup
{
    juce::String daw, system, graphics, audio;
    bool operator== (const Setup&) const = default;
};

// The graphics card is empty until the nebula has drawn.
Setup setupOf (const juce::AudioProcessor&, const juce::String& graphicsCard);

// One fact on a line, with the version. 0 frames a second leaves them out.
juce::String detailsOf (const Setup&, int framesPerSecond);

// Pages on the web. The form for a problem opens with the setup filled in; nothing is sent before its reader sends it.
juce::URL problemForm (const Setup&);
juce::URL ideaForm();
juce::URL projectPage();
juce::URL manualPage();
juce::URL licencesPage();
juce::URL releasePage (const juce::String& version);
juce::URL releasesList();   // for programs, alphas included

} // namespace nebula
