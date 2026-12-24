#pragma once

#include "SkyDates.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace nebula::ui
{

// Names what crosses the nebula: its name in the lettering of the logo, one line below, in the lower left corner of the picture.
// It comes when the thing is there to be seen, stays long enough to be read, and goes.
class SkyCaption final : public juce::Component
{
public:
    SkyCaption();
    void say (const sky::Words&);
    void setBreathing (bool isOn) { breathes = isOn; }   // a small star in the same place, whose light swells and sinks
    void advance (float seconds);
    bool isSpeaking() const { return words.name != nullptr; }
    float opacity() const { return shown; }
    void paint (juce::Graphics&) override;

private:
    sky::Words words;
    float age = 0.0f, shown = 0.0f;
    bool breathes = false, wasThere = false;
    float star = 0.0f, breath = 0.0f, waited = 0.0f;   // how much of it is there, where its breath is from 0 to 1, since the last picture
};

} // namespace nebula::ui
