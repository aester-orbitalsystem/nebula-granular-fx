#include "Panel.h"

namespace nebula::ui
{

Knob::Style centred (Knob::Style s)
{
    s.fromCentre = true;
    return s;
}

void placeKnob (const juce::Component& panel, Knob& knob, float x)
{
    // Names and the arcs of the LFOs are wider than the ring.
    constexpr int width = 112;
    knob.setBounds (juce::roundToInt (x) + (grid::ring - width) / 2, panel.getHeight() - grid::ringFromBottom - juce::roundToInt (link::room), width, knob.height());
}

void placeKnobs (const juce::Component& panel, std::initializer_list<Knob*> knobs)
{
    const float apart = static_cast<float> (panel.getWidth() - 2 * grid::padding - grid::ring) / static_cast<float> (knobs.size() - 1);
    float x = grid::padding;
    for (auto* knob : knobs)
    {
        placeKnob (panel, *knob, x);
        x += apart;
    }
}

void placeSideBox (const juce::Component& panel, juce::Component& box, int row)
{
    constexpr int tops[] { grid::padding, grid::secondBox, grid::thirdBox }, width = 176;
    box.setBounds (panel.getWidth() - grid::padding - width, tops[row], width, grid::boxHeight);
}

void drawPanel (juce::Graphics& g, const juce::Component& panel, juce::Colour title)
{
    const auto area = panel.getLocalBounds().toFloat();
    g.setColour (colour::panelGlass);
    g.fillRoundedRectangle (area, panelCorner);
    g.setColour (colour::line);
    g.drawRoundedRectangle (area.reduced (0.5f), panelCorner, 1.0f);
    drawText (g, panel.getTitle(), panelTitleFont(), title, { static_cast<float> (grid::padding), static_cast<float> (grid::titleAxis) - 11.0f, 200.0f, 22.0f }, juce::Justification::centredLeft);
}

LockablePanel::LockablePanel (Locks& locks, const juce::String& title) : titleLock (locks, Locks::ofPanel (title), title)
{
    setTitle (title);
    addAndMakeVisible (titleLock);
    titleLock.setBounds (grid::padding - 6, grid::titleAxis - 15, juce::roundToInt (juce::GlyphArrangement::getStringWidth (panelTitleFont(), title)) + 12, 30);
}

void LockablePanel::paint (juce::Graphics& g) { drawPanel (g, *this, titleLock.colour()); }

void drawBoxName (juce::Graphics& g, const juce::Component& box)
{
    drawText (g, box.getTitle(), textFont (15.0f, 0.1f), colour::muted, box.getBounds().toFloat().translated (0.0f, -24.0f).withHeight (20.0f),
              juce::Justification::centredLeft);
}

} // namespace nebula::ui
