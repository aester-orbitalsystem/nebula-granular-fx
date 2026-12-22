#include "LfoTabs.h"

namespace nebula::ui
{

namespace
{
// Where the mouse is on the window's 1440 x 720 design. Every view covers the window and is scaled with it.
juce::Point<float> inWindow (const juce::Component& c, juce::Point<float> p)
{
    const auto* editor = c.findParentComponentOfClass<juce::AudioProcessorEditor>();
    if (editor == nullptr)
        return p;
    return editor->getLocalPoint (&c, p) * (static_cast<float> (designWidth) / static_cast<float> (juce::jmax (1, editor->getWidth())));
}

void drawField (juce::Graphics& g, juce::Rectangle<float> area, juce::Colour fill, juce::Colour edge)
{
    g.setColour (fill);
    g.fillRoundedRectangle (area, 6.0f);
    g.setColour (edge);
    g.drawRoundedRectangle (area.reduced (0.5f), 6.0f, 1.0f);
}

constexpr float dragStart = 6.0f;
constexpr float carriedDot = 13.0f;
}

LfoTabs::LfoTabs (LfoLinks& links) : tabs { Tab { *this, links, 0 }, Tab { *this, links, 1 } }
{
    for (int i = 0; i < numLfos; ++i)
    {
        auto& tab = tabs[static_cast<std::size_t> (i)];
        addAndMakeVisible (tab);
        // The one that goes out is told of the click too.
        tab.onClick = [this, i]
        {
            if (! isChoosing && chosen() == i && tabs[static_cast<std::size_t> (i)].getToggleState())
                juce::NullCheckedInvocation::invoke (onClick, i);
        };
    }
    tabs[0].setToggleState (true, juce::dontSendNotification);
    tabs[1].onStateChange = [this, last = 0] () mutable
    {
        if (std::exchange (last, chosen()) != chosen())
            juce::NullCheckedInvocation::invoke (onChange);
    };
}

void LfoTabs::choose (int lfo)
{
    const juce::ScopedValueSetter<bool> setter { isChoosing, true };
    tabs[static_cast<std::size_t> (lfo)].setToggleState (true, juce::sendNotificationSync);
}

void LfoTabs::resized()
{
    auto area = getLocalBounds();
    tabs[0].setBounds (area.removeFromLeft (getWidth() / 2));
    tabs[1].setBounds (area);
}

LfoTabs::Tab::Tab (LfoTabs& t, LfoLinks& l, int index) : Button ("LFO " + juce::String (index + 1)), owner (t), links (l), lfo (index)
{
    setComponentID (getName());
    setTitle (getName());
    setHelpText ("Drag " + getName() + " onto the knobs that it should move");
    setMouseClickGrabsKeyboardFocus (false);
    setMouseCursor (juce::MouseCursor::DraggingHandCursor);
    setClickingTogglesState (true);
    setRadioGroupId (1);
}

void LfoTabs::Tab::mouseDown (const juce::MouseEvent& e)
{
    pressed = e.position;
    canCarry = ! e.mods.isPopupMenu();
    Button::mouseDown (e);
}

void LfoTabs::Tab::mouseDrag (const juce::MouseEvent& e)
{
    if (canCarry && ! links.carry.has_value() && e.position.getDistanceFrom (pressed) > dragStart)
    {
        canCarry = false;   // once, so that Escape lets go of it
        links.carry = LfoLinks::Carry { lfo, inWindow (*this, { 17.0f, 17.0f }), {}, owner.view };
        setState (buttonNormal);   // so letting go here does not count as a click
    }
    if (! links.carry.has_value())
        return;
    links.carry->now = inWindow (*this, e.position);
    juce::NullCheckedInvocation::invoke (links.onCarry);
}

void LfoTabs::Tab::mouseUp (const juce::MouseEvent& e)
{
    if (links.carry.has_value())
        juce::NullCheckedInvocation::invoke (links.onDrop);
    else if (canCarry)
        Button::mouseUp (e);
    canCarry = false;
}

void LfoTabs::Tab::mouseEnter (const juce::MouseEvent& e)
{
    links.hovered = lfo;
    Button::mouseEnter (e);
}

void LfoTabs::Tab::mouseExit (const juce::MouseEvent& e)
{
    links.hovered = -1;
    Button::mouseExit (e);
}

void LfoTabs::Tab::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    const auto area = getLocalBounds().toFloat();
    const bool on = getToggleState();
    drawField (g, area, on ? colour::accentFill : highlighted ? colour::field.brighter (0.06f) : colour::field, on ? link::colourOf (lfo) : colour::line);
    drawDot (g, { 17.0f, area.getCentreY() }, lfo, 8.0f);
    drawText (g, getName(), textFont (15.0f, 0.03f), on || highlighted ? colour::ink : colour::muted, area.withTrimmedLeft (32.0f), juce::Justification::centredLeft);
    drawFocus (g, *this, area, 6.0f);
}

CarriedLfo::CarriedLfo (const LfoLinks& l) : links (l) { setInterceptsMouseClicks (false, false); }

juce::Path CarriedLfo::wire() const
{
    juce::Path path;
    const auto from = links.carry->from, to = links.carry->now;
    const float sag = juce::jmin (90.0f, 0.3f * from.getDistanceFrom (to)), across = to.x - from.x;
    path.startNewSubPath (from);
    path.cubicTo (from.x + 0.25f * across, from.y + sag, from.x + 0.75f * across, to.y + sag, to.x, to.y);
    return path;
}

void CarriedLfo::follow (View now)
{
    const auto before = covered;
    covered = {};
    if (links.carry.has_value())
    {
        showsWire = now == links.carry->startedIn;
        covered = juce::Rectangle<float> { 4.0f * carriedDot, 4.0f * carriedDot }.withCentre (links.carry->now);
        if (showsWire)
            covered = covered.getUnion (wire().getBounds().expanded (3.0f));
    }
    repaint (before.getSmallestIntegerContainer());
    repaint (covered.getSmallestIntegerContainer());
}

void CarriedLfo::paint (juce::Graphics& g)
{
    if (! links.carry.has_value())
        return;
    if (showsWire)
    {
        g.setColour (link::colourOf (links.carry->lfo).withAlpha (0.7f));
        g.strokePath (wire(), juce::PathStrokeType { 2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded });
    }
    drawDot (g, links.carry->now, links.carry->lfo, carriedDot);
}

TargetsButton::TargetsButton (const LfoLinks& l, int index) : Button ("TARGETS"), links (l), lfo (index)
{
    setTitle ("TARGETS");
    setComponentID ("lfo" + juce::String (index + 1) + "Target");   // it took the place of that menu
    setMouseClickGrabsKeyboardFocus (false);
    showCount();
}

void TargetsButton::showCount()
{
    const auto targets = links.targetsOf (lfo);
    const int count = static_cast<int> (targets.size());
    const auto now = count == 0 ? juce::String { "NONE" } : juce::String (count) + (count == 1 ? " KNOB" : " KNOBS");
    juce::StringArray names;
    for (int i = 0; i < juce::jmin (4, count); ++i)
        names.add (fullTargetName (targets[static_cast<std::size_t> (i)]));
    const auto name = "LFO " + juce::String (lfo + 1);
    setHelpText (count == 0 ? "Drag " + name + " onto the knobs that it should move" : name + " moves " + names.joinIntoString (", ") + (count > 4 ? " and " + juce::String (count - 4) + " more" : juce::String {}));
    if (std::exchange (text, now) != now)
        repaint();
}

void TargetsButton::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    const auto area = getLocalBounds().toFloat();
    drawField (g, area, colour::field, highlighted ? colour::muted : colour::line);
    drawText (g, text, textFont (16.0f, 0.05f), colour::ink, area.withTrimmedLeft (13.0f), juce::Justification::centredLeft);
    juce::Path arrow;
    arrow.startNewSubPath (area.getRight() - 19.5f, area.getCentreY() - 4.5f);
    arrow.lineTo (area.getRight() - 15.0f, area.getCentreY());
    arrow.lineTo (area.getRight() - 19.5f, area.getCentreY() + 4.5f);
    g.setColour (colour::ink);
    g.strokePath (arrow, juce::PathStrokeType { 1.4f });
    drawFocus (g, *this, area, 6.0f);
}

namespace
{
constexpr float listTop = 11.0f, barHeight = 7.0f;
}

TargetList::TargetList (LfoLinks& l, bool isNarrow) : links (l), narrow (isNarrow)
{
    setTitle ("TARGETS");
    setComponentID ("targets");
    setHovered ({ Part::back });
    setHovered ({});
}

juce::Rectangle<float> TargetList::bar (int row) const { return { narrow ? 154.0f : 188.0f, listTop + static_cast<float> (row * rowHeight), narrow ? 54.0f : 106.0f, 30.0f }; }
juce::Rectangle<float> TargetList::cross (int row) const { return { static_cast<float> (getWidth()) - 52.0f, listTop - 1.0f + static_cast<float> (row * rowHeight), 32.0f, 32.0f }; }
juce::Rectangle<float> TargetList::back() const { return narrow ? juce::Rectangle<float> {} : juce::Rectangle<float> { 20.0f, static_cast<float> (getHeight()) - 52.0f, 100.0f, 40.0f }; }

void TargetList::setLfo (int index)
{
    lfo = index;
    first = 0;
    repaint();
}

void TargetList::scrollTo (int row)
{
    const int last = juce::jmax (0, static_cast<int> (targets.size()) - rows());
    if (std::exchange (first, juce::jlimit (0, last, row)) != first)
        repaint();
}

void TargetList::showLinks()
{
    const auto now = links.targetsOf (lfo);
    std::vector<float> shares;
    std::vector<bool> heard;
    for (const auto t : now)
    {
        shares.push_back (links.amount ({ lfo, t }).value_or (0.0f));
        heard.push_back (links.isAwake (t));
    }
    if (now == targets && shares == amounts && heard == awake)
        return;
    targets = now;
    amounts = shares;
    awake = heard;
    scrollTo (first);
    repaint();
}

TargetList::Place TargetList::placeAt (juce::Point<float> p) const
{
    for (int row = 0; row < juce::jmin (rows(), static_cast<int> (targets.size()) - first); ++row)
    {
        const auto target = targets[static_cast<std::size_t> (first + row)];
        if (bar (row).expanded (6.0f, 0.0f).contains (p))
            return { Part::bar, target };
        if (cross (row).contains (p))
            return { Part::cross, target };
    }
    return { back().contains (p) ? Part::back : Part::nothing };
}

void TargetList::setHovered (Place place)
{
    if (std::exchange (hovered, place) == place)
        return;
    switch (place.part)
    {
        case Part::bar: setHelpText (LfoLinks::hintFor ({ lfo, place.target }, "Drag sideways")); break;
        case Part::cross: setHelpText ("Removes " + fullTargetName (place.target) + " from this LFO"); break;
        case Part::back: setHelpText ("Back to the settings of the LFO"); break;
        case Part::nothing: setHelpText ("What this LFO moves, and how far"); break;
    }
    setMouseCursor (place.part == Part::bar ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
    repaint();
}

void TargetList::mouseMove (const juce::MouseEvent& e) { setHovered (placeAt (e.position)); }
void TargetList::mouseExit (const juce::MouseEvent&) { setHovered ({}); }

void TargetList::mouseDown (const juce::MouseEvent& e)
{
    pressBefore = std::exchange (press, placeAt (e.position));
    if (press.part != Part::bar || e.mods.isPopupMenu())
        return;
    dragging = true;
    moved = false;
    lastX = e.position.x;
    exact = links.amount ({ lfo, press.target }).value_or (0.0f);
}

void TargetList::mouseDrag (const juce::MouseEvent& e)
{
    if (! dragging || (! moved && std::abs (e.position.x - lastX) < 2.0f))
        return;
    moved = true;
    exact = juce::jlimit (-1.0f, 1.0f, exact + (e.mods.isShiftDown() ? link::fine : 1.0f) * 2.0f * (e.position.x - lastX) / bar (0).getWidth());
    lastX = e.position.x;
    links.set ({ lfo, press.target }, std::abs (exact) < link::snap ? 0.0f : exact);
    showLinks();
}

void TargetList::mouseUp (const juce::MouseEvent& e)
{
    if (std::exchange (dragging, false) && moved)
        links.finish();
    if (e.mods.isPopupMenu() || placeAt (e.position) != press)
        return;
    if (press.part == Part::cross)
    {
        links.remove ({ lfo, press.target });
        showLinks();
        setHovered (placeAt (e.position));
    }
    else if (press.part == Part::back)
        juce::NullCheckedInvocation::invoke (onClose);
}

void TargetList::mouseDoubleClick (const juce::MouseEvent&)
{
    if (press.part != Part::bar || press != pressBefore)
        return;
    links.remove ({ lfo, press.target });
    showLinks();
}

void TargetList::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& details)
{
    // A notch of a usual wheel is 0.23, and moves one row.
    wheel += (details.isReversed ? -1.0f : 1.0f) * details.deltaY / 0.2f;
    const int whole = static_cast<int> (wheel);
    wheel -= static_cast<float> (whole);
    if (whole != 0 && ! dragging)
    {
        scrollTo (first - whole);
        setHovered (placeAt (e.position));
    }
}

void TargetList::paint (juce::Graphics& g)
{
    const auto left = juce::Justification::centredLeft, right = juce::Justification::centredRight;
    const auto area = getLocalBounds().toFloat();
    const int count = static_cast<int> (targets.size());
    if (count == 0)
        drawText (g, "Drag LFO " + juce::String (lfo + 1) + " onto a knob", textFont (15.0f), colour::muted, area.withHeight (area.getHeight() - (narrow ? 22.0f : 40.0f)));
    for (int row = 0; row < juce::jmin (rows(), count - first); ++row)
    {
        const auto target = targets[static_cast<std::size_t> (first + row)];
        const auto owner = targetOwner (target);
        const float visible = awake[static_cast<std::size_t> (first + row)] ? 1.0f : 0.5f;
        const auto line = bar (row);
        const auto name = targetName (target);
        const auto font = textFont (15.0f, 0.06f);
        drawText (g, name, font, colour::ink.withMultipliedAlpha (visible), line.withLeft (28.0f).withRight (line.getX() - 8.0f), left);
        if (owner.isNotEmpty())
            drawText (g, owner, textFont (12.0f, 0.03f), colour::muted.withMultipliedAlpha (visible),
                      line.withLeft (34.0f + juce::GlyphArrangement::getStringWidth (font, name)).withRight (line.getX() - 6.0f), left);

        const float amount = amounts[static_cast<std::size_t> (first + row)], middle = line.getCentreX(), end = middle + 0.5f * line.getWidth() * amount;
        const auto stroke = [&] (float from, float to, juce::Colour c)
        {
            g.setColour (c.withMultipliedAlpha (visible));
            g.fillRoundedRectangle (juce::Rectangle<float>::leftTopRightBottom (juce::jmin (from, to) - 0.5f * barHeight, line.getCentreY() - 0.5f * barHeight,
                                                                                juce::jmax (from, to) + 0.5f * barHeight, line.getCentreY() + 0.5f * barHeight), 0.5f * barHeight);
        };
        stroke (line.getX(), line.getRight(), colour::ring);
        stroke (middle, end, link::colourOf (lfo));
        drawText (g, shownAmount (amount), textFont (15.0f), colour::ink.withMultipliedAlpha (visible), line.withLeft (line.getRight()).withRight (area.getRight() - 56.0f), right);

        const auto x = cross (row).withSizeKeepingCentre (10.0f, 10.0f);
        g.setColour (hovered == Place { Part::cross, target } ? colour::ink : colour::muted);
        g.drawLine ({ x.getTopLeft(), x.getBottomRight() }, 1.6f);
        g.drawLine ({ x.getTopRight(), x.getBottomLeft() }, 1.6f);
    }
    if (narrow)
        return;
    if (count > rows())
        drawText (g, juce::String (first + 1) + "-" + juce::String (juce::jmin (count, first + rows())) + " / " + juce::String (count), textFont (15.0f), colour::muted,
                  back().withLeft (area.getRight() - 128.0f).withRight (area.getRight() - 28.0f), right);
    const auto button = back();
    juce::Path arrow;
    arrow.startNewSubPath (button.getX() + 14.0f, button.getCentreY() - 6.0f);
    arrow.lineTo (button.getX() + 8.0f, button.getCentreY());
    arrow.lineTo (button.getX() + 14.0f, button.getCentreY() + 6.0f);
    const auto ink = hovered.part == Part::back ? colour::ink : colour::muted;
    g.setColour (ink);
    g.strokePath (arrow, juce::PathStrokeType { 1.6f });
    drawText (g, "BACK", textFont (15.0f, 0.1f), ink, button.withTrimmedLeft (24.0f), left);
}

} // namespace nebula::ui
