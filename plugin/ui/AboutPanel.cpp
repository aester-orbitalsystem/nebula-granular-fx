#include "AboutPanel.h"

#include "Panel.h"

namespace nebula::ui
{

namespace
{
juce::Font linkFont() { return textFont (15.0f, 0.06f); }

// Text whose letters stand on the line y.
void write (juce::Graphics& g, const juce::String& text, const juce::Font& font, juce::Colour c, float x, float y)
{
    drawText (g, text, font, c, { x, y - font.getAscent(), 640.0f, font.getHeight() }, juce::Justification::centredLeft);
}

juce::String shortened (const juce::String& text, const juce::Font& font, float widest)
{
    auto shown = text;
    for (int length = text.length(); length > 0 && juce::GlyphArrangement::getStringWidth (font, shown) > widest; --length)
        shown = text.substring (0, length).trimEnd() + juce::String::charToString (0x2026);
    return shown;
}
}

void AboutPanel::Link::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    const auto place = getLocalBounds().toFloat();
    drawText (g, getName(), linkFont(), highlighted ? colour::accent : colour::ink, place);
    drawFocus (g, *this, place, 4.0f);
}

void AboutPanel::Cross::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    const auto place = getLocalBounds().toFloat();
    const auto icon = place.withSizeKeepingCentre (12.0f, 12.0f);
    juce::Path lines;
    lines.startNewSubPath (icon.getTopLeft());
    lines.lineTo (icon.getBottomRight());
    lines.startNewSubPath (icon.getTopRight());
    lines.lineTo (icon.getBottomLeft());
    g.setColour (highlighted ? colour::accent : colour::ink);
    g.strokePath (lines, juce::PathStrokeType { 1.6f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded });
    drawFocus (g, *this, place, 6.0f);
}

AboutPanel::AboutPanel()
{
    setTitle ("About Nebula");
    setComponentID ("about");
    setWantsKeyboardFocus (true);
    setFocusContainerType (FocusContainerType::keyboardFocusContainer);   // Tab stays in the panel
    for (auto* button : std::initializer_list<juce::Component*> { &report, &idea, &copyDetails, &project, &manual, &licences, &cross })
        addAndMakeVisible (button);
    report.setBounds (72, 214, 254, 36);
    idea.setBounds (72, 260, 254, 36);
    copyDetails.setBounds (392, 260, 254, 36);
    cross.setBounds (juce::Rectangle<int> { 44, 44 }.withCentre ({ 711, 113 }));
    for (const auto& [link, x] : { std::pair { &project, 72 }, std::pair { &manual, 162 }, std::pair { &licences, 258 } })
        link->setBounds (x - 8, 372, juce::roundToInt (juce::GlyphArrangement::getStringWidth (linkFont(), link->getName())) + 16, 30);

    report.onClick = [this] { browse (problemForm (setup)); };
    idea.onClick = [this] { browse (ideaForm()); };
    project.onClick = [this] { browse (projectPage()); };
    manual.onClick = [this] { browse (manualPage()); };
    licences.onClick = [this] { browse (licencesPage()); };
    copyDetails.onClick = [this]
    {
        copy (detailsOf (setup, framesPerSecond));
        showCopied (true);
        startTimer (2000);
    };
    cross.onClick = [this] { juce::NullCheckedInvocation::invoke (onClose); };
}

void AboutPanel::open() { opened = true; }

void AboutPanel::close()
{
    opened = false;
    showCopied (false);
    if (hasKeyboardFocus (true))
        giveAwayKeyboardFocus();   // otherwise the first knob gets it, and shows it
}

void AboutPanel::showCopied (bool isCopied)
{
    stopTimer();
    copyDetails.setButtonText (isCopied ? "COPIED" : "COPY THESE DETAILS");
    copyDetails.setMain (isCopied);
}

void AboutPanel::setSetup (const Setup& now, int rate)
{
    framesPerSecond = rate;
    if (now == setup)
        return;
    setup = now;
    repaint();
}

void AboutPanel::setSolid (float amount)
{
    if (std::abs (std::exchange (solid, amount) - amount) > 0.0f)
        repaint();
}

void AboutPanel::mouseDown (const juce::MouseEvent& e)
{
    if (! area.contains (e.getPosition()))
        juce::NullCheckedInvocation::invoke (onClose);
}

bool AboutPanel::keyPressed (const juce::KeyPress& key)
{
    if (key != juce::KeyPress::escapeKey)
        return false;
    juce::NullCheckedInvocation::invoke (onClose);
    return true;
}

void AboutPanel::visibilityChanged()
{
    if (isShowing())
        grabKeyboardFocus();   // for Escape
}

void AboutPanel::paint (juce::Graphics& g)
{
    const auto box = area.toFloat();
    g.setColour (colour::glass.interpolatedWith (colour::panel, solid));
    g.fillRoundedRectangle (box, panelCorner);
    g.setColour (colour::line.interpolatedWith (colour::strongLine, solid));
    g.drawRoundedRectangle (box.reduced (0.5f), panelCorner, 1.0f);
    g.setColour (colour::line);
    g.fillRect (362.0f, 108.0f, 1.0f, 188.0f);
    g.fillRect (72.0f, 312.0f, 644.0f, 1.0f);

    const auto label = textFont (15.0f, 0.1f), text = textFont (15.0f);
    write (g, "VERSION", label, colour::muted, 72.0f, 122.0f);
    const auto version = pluginVersion();
    const float width = juce::GlyphArrangement::getStringWidth (titleFont (34.0f), version);
    write (g, version, titleFont (34.0f * juce::jmin (1.0f, 274.0f / width)), colour::ink, 72.0f, 160.0f);
    if (version.containsChar ('-'))   // an alpha, or a build for tests
        write (g, "Sound and settings can still change", text, colour::muted, 72.0f, 190.0f);

    write (g, "YOUR SETUP", label, colour::muted, 392.0f, 122.0f);
    float y = 153.0f;
    for (const auto& [name, value] : { std::pair { "DAW", &setup.daw }, std::pair { "System", &setup.system }, std::pair { "Graphics", &setup.graphics }, std::pair { "Audio", &setup.audio } })
    {
        write (g, name, text, colour::muted, 392.0f, y);
        write (g, shortened (*value, text, 240.0f), text, colour::ink, 478.0f, y);
        y += 26.0f;
    }

    write (g, juce::String::charToString (0xa9) + " 2026 ORBITAL SYSTEM. Free software under the GNU AGPLv3, without any warranty.", text, colour::muted, 72.0f, 338.0f);
    write (g, "Made with JUCE, Signalsmith Stretch, and the fonts Inter and Gilda Display.", text, colour::muted, 72.0f, 360.0f);
}

} // namespace nebula::ui
