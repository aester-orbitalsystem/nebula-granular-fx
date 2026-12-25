#pragma once

#include "Controls.h"
#include "Grid.h"
#include "NebulaProcessor.h"

namespace nebula::ui
{

// What the panels in ADV share: a title, a picture, up to three boxes on the right and one row of knobs.
inline constexpr Knob::Style panelKnob { .diameter = 80.0f, .valueSize = 15.0f, .gap = 12.0f, .nameSize = 15.0f, .valueAlwaysVisible = true };
Knob::Style centred (Knob::Style);

// Puts a ring on the line that all rings in panels share, with its left edge at x.
void placeKnob (const juce::Component& panel, Knob&, float x);
// One row, from one side of the panel to the other.
void placeKnobs (const juce::Component& panel, std::initializer_list<Knob*>);
inline constexpr float panelCorner = 10.0f;
// Row 0 is beside the title.
void placeSideBox (const juce::Component& panel, juce::Component& box, int row);

void drawPanel (juce::Graphics&, const juce::Component& panel, juce::Colour title = colour::ink);

// A panel whose title locks all that is in it.
class LockablePanel : public juce::Component
{
protected:
    LockablePanel (Locks&, const juce::String& title);
    void paint (juce::Graphics&) override;   // the glass and the title

private:
    NameLock titleLock;
};
void drawBoxName (juce::Graphics&, const juce::Component& box);

} // namespace nebula::ui
