#include "AboutPanel.h"

#include "Panel.h"

namespace nebula::ui
{

namespace
{
juce::Font linkFont() { return textFont (15.0f, 0.06f); }

int versionsWidth() { return juce::roundToInt (juce::GlyphArrangement::getStringWidth (linkFont(), "LOOK FOR NEW VERSIONS")) + 50; }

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

void AboutPanel::Notice::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    const auto place = getLocalBounds().toFloat();
    const auto line = place.reduced (8.0f, 0.0f);
    g.setColour (highlighted ? colour::ink : colour::accent);
    g.fillRect (line.withTop (line.getBottom() - 4.0f).withHeight (1.0f));
    drawText (g, getButtonText(), textFont (15.0f), highlighted ? colour::ink : colour::accent, line, juce::Justification::centredLeft);
    drawFocus (g, *this, place, 4.0f);
}

void AboutPanel::Check::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    const auto place = getLocalBounds().toFloat();
    const auto box = place.reduced (8.0f, 0.0f).removeFromLeft (16.0f).withSizeKeepingCentre (16.0f, 16.0f);
    const bool on = getToggleState();
    g.setColour (on ? colour::accentFill : colour::field);
    g.fillRoundedRectangle (box, 4.0f);
    g.setColour (on || highlighted ? colour::accent : colour::strongLine);
    g.drawRoundedRectangle (box.reduced (0.5f), 4.0f, 1.0f);
    if (on)
    {
        juce::Path tick;
        tick.startNewSubPath (box.getX() + 4.0f, box.getY() + 8.3f);
        tick.lineTo (box.getX() + 7.0f, box.getY() + 11.3f);
        tick.lineTo (box.getX() + 12.2f, box.getY() + 5.0f);
        g.setColour (colour::ink);
        g.strokePath (tick, juce::PathStrokeType { 1.7f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded });
    }
    drawText (g, getName(), linkFont(), highlighted ? colour::accent : colour::ink, place.withTrimmedLeft (34.0f), juce::Justification::centredLeft);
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
    for (auto* button : std::initializer_list<juce::Component*> { &manual, &report, &idea, &copyDetails, &project, &licences, &versions, &cross })
        addAndMakeVisible (button);
    addChildComponent (notice);
    manual.setBounds (56, 212, 254, 34);
    report.setBounds (56, 252, 254, 34);
    idea.setBounds (56, 292, 254, 34);
    copyDetails.setBounds (376, 292, 254, 34);
    cross.setBounds (juce::Rectangle<int> { 44, 44 }.withCentre ({ 695, 121 }));
    for (const auto& [link, x] : { std::pair { &project, 524 }, std::pair { &licences, 614 } })
        link->setBounds (x - 8, 363, juce::roundToInt (juce::GlyphArrangement::getStringWidth (linkFont(), link->getName())) + 16, 28);
    versions.setBounds (48, 393, versionsWidth(), 28);
    versions.setToggleState (true, juce::dontSendNotification);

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
    notice.onClick = [this] { browse (releasePage (newVersion)); };
    versions.onClick = [this] { juce::NullCheckedInvocation::invoke (onLooksForVersions, versions.getToggleState()); };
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

void AboutPanel::setNewVersion (const juce::String& version)
{
    if (std::exchange (newVersion, version) == version)
        return;
    const auto text = version + " is available";
    notice.setButtonText (text);
    notice.setTitle (text);
    notice.setBounds (48, 178, juce::jmin (290, juce::roundToInt (std::ceil (juce::GlyphArrangement::getStringWidth (textFont (15.0f), text))) + 17), 26);
    notice.setVisible (version.isNotEmpty());
    repaint();
}

void AboutPanel::setLooksForVersions (bool on) { versions.setToggleState (on, juce::dontSendNotification); }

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

void AboutPanel::paint (juce::Graphics& g)
{
    const auto box = area.toFloat();
    g.setColour (colour::glass.interpolatedWith (colour::panel, solid));
    g.fillRoundedRectangle (box, panelCorner);
    g.setColour (colour::line.interpolatedWith (colour::strongLine, solid));
    g.drawRoundedRectangle (box.reduced (0.5f), panelCorner, 1.0f);
    g.setColour (colour::line);
    g.fillRect (346.0f, 116.0f, 1.0f, 210.0f);
    g.fillRect (56.0f, 338.0f, 644.0f, 1.0f);

    const auto label = textFont (15.0f, 0.1f), text = textFont (15.0f);
    write (g, "VERSION", label, colour::muted, 56.0f, 130.0f);
    const auto version = pluginVersion();
    const float width = juce::GlyphArrangement::getStringWidth (titleFont (34.0f), version);
    write (g, version, titleFont (34.0f * juce::jmin (1.0f, 274.0f / width)), colour::ink, 56.0f, 168.0f);
    if (newVersion.isEmpty() && version.containsChar ('-'))   // an alpha, or a build for tests
        write (g, "Sound and settings can still change", text, colour::muted, 56.0f, 198.0f);

    write (g, "YOUR SETUP", label, colour::muted, 376.0f, 130.0f);
    float y = 164.0f;
    for (const auto& [name, value] : { std::pair { "DAW", &setup.daw }, std::pair { "System", &setup.system }, std::pair { "Graphics", &setup.graphics }, std::pair { "Audio", &setup.audio } })
    {
        write (g, name, text, colour::muted, 376.0f, y);
        write (g, shortened (*value, text, 240.0f), text, colour::ink, 462.0f, y);
        y += 30.0f;
    }

    write (g, juce::String::charToString (0xa9) + " 2026 ORBITAL SYSTEM. Free software under the GNU AGPLv3, without any warranty.", text, colour::muted, 56.0f, 362.0f);
    write (g, "Made with JUCE, Signalsmith Stretch, Inter and Gilda Display.", text, colour::muted, 56.0f, 383.0f);
    write (g, "At most once a day. GitHub then sees your IP address.", text, colour::muted, static_cast<float> (versions.getRight()) + 8.0f, 412.0f);
}

} // namespace nebula::ui
