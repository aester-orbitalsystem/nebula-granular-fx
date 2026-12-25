#include "Panel.h"

namespace nebula::ui
{

Knob::Style centred (Knob::Style s)
{
    s.fromCentre = true;
    return s;
}

void placeKnobs (const juce::Component& panel, std::initializer_list<Knob*> knobs, int width)
{
    const auto cell = static_cast<float> ((width > 0 ? width : panel.getWidth()) - 56) / static_cast<float> (knobs.size());
    float x = 28.0f;
    for (auto* knob : knobs)
    {
        // The arcs of the LFOs need a little more room than the ring, on every side.
        knob->setBounds (juce::Rectangle<float> { x - 4.0f, static_cast<float> (panel.getHeight()) - 134.0f - link::room, cell + 8.0f, static_cast<float> (knob->height()) }.toNearestInt());
        x += cell;
    }
}

void placeSideBox (const juce::Component& panel, juce::Component& box, int row)
{
    constexpr int tops[] { 17, 82, 143 };
    box.setBounds (panel.getWidth() - 188, tops[row], 160, 34);
}

juce::Rectangle<float> pictureArea (const juce::Component& panel, bool besideBoxes)
{
    return { 28.0f, 66.0f, besideBoxes ? 180.0f : static_cast<float> (panel.getWidth()) - 56.0f, 100.0f };
}

void drawPanel (juce::Graphics& g, const juce::Component& panel, juce::Colour title)
{
    const auto area = panel.getLocalBounds().toFloat();
    g.setColour (colour::panelGlass);
    g.fillRoundedRectangle (area, panelCorner);
    g.setColour (colour::line);
    g.drawRoundedRectangle (area.reduced (0.5f), panelCorner, 1.0f);
    drawText (g, panel.getTitle(), panelTitleFont(), title, { 28.0f, 22.0f, 200.0f, 22.0f }, juce::Justification::centredLeft);
}

LockablePanel::LockablePanel (Locks& locks, const juce::String& title) : titleLock (locks, Locks::ofPanel (title), title)
{
    setTitle (title);
    addAndMakeVisible (titleLock);
    titleLock.setBounds (22, 18, juce::roundToInt (juce::GlyphArrangement::getStringWidth (panelTitleFont(), title)) + 12, 30);
}

void LockablePanel::paint (juce::Graphics& g) { drawPanel (g, *this, titleLock.colour()); }

void drawBoxName (juce::Graphics& g, const juce::Component& box)
{
    drawText (g, box.getTitle(), textFont (15.0f, 0.1f), colour::muted, box.getBounds().toFloat().translated (0.0f, -24.0f).withHeight (20.0f),
              juce::Justification::centredLeft);
}

} // namespace nebula::ui
