#include "Controls.h"

#include "Hints.h"

#include "Formats.h"

namespace nebula::ui
{

namespace
{
constexpr float startAngle = -0.75f * juce::MathConstants<float>::pi;
constexpr float ringThickness = 0.087f;   // of the diameter, as in the reference picture
constexpr float sweep = 1.5f * juce::MathConstants<float>::pi;

// Icons are drawn as SVG paths in a 24 x 24 box.
void strokeIcon (juce::Graphics& g, const char* svg, juce::Rectangle<float> area, float thickness, juce::PathStrokeType::EndCapStyle ends)
{
    const float scale = area.getWidth() / 24.0f;
    g.strokePath (juce::Drawable::parseSVGPath (svg), { thickness, juce::PathStrokeType::mitered, ends },
                  juce::AffineTransform::scale (scale).translated (area.getTopLeft()));
}

juce::Colour brighterWhen (bool highlighted, juce::Colour c) { return highlighted ? c.brighter (0.25f) : c; }
}

juce::Colour valueColour (float travelled) { return colour::ringLow.interpolatedWith (colour::accent, travelled); }

Knob::Knob (const juce::String& title, juce::RangedAudioParameter& p, Format format, Style s)
    : ValueControl (title, p, std::move (format)), style (s)
{
}

int Knob::height() const { return juce::roundToInt (style.diameter + style.gap + 1.3f * style.nameSize); }

juce::Rectangle<float> Knob::ring() const
{
    return getLocalBounds().toFloat().removeFromTop (style.diameter).withSizeKeepingCentre (style.diameter, style.diameter);
}

bool Knob::hitTest (int x, int y)
{
    return ring().getCentre().getDistanceFrom (juce::Point { x, y }.toFloat()) <= 0.5f * style.diameter;
}

void Knob::paint (juce::Graphics& g)
{
    const auto area = ring();
    const auto centre = area.getCentre();
    const float unit = style.diameter / 100.0f, stroke = ringThickness * style.diameter, radius = 0.5f * (style.diameter - stroke);
    const auto arc = [&] (float from, float to, juce::Colour c)
    {
        juce::Path path;
        path.addCentredArc (centre.x, centre.y, radius, radius, 0.0f, startAngle + sweep * from, startAngle + sweep * to, true);
        g.setColour (c);
        g.strokePath (path, juce::PathStrokeType { stroke, juce::PathStrokeType::curved, juce::PathStrokeType::rounded });
    };
    const float value = proportion();
    g.setColour (colour::ring);
    g.drawEllipse (juce::Rectangle<float> { 2.0f * radius, 2.0f * radius }.withCentre (centre), stroke);
    const float origin = style.fromCentre ? 0.5f : 0.0f;
    if (std::abs (value - origin) > 0.002f)
    {
        const float travelled = std::abs (value - origin) / (style.fromCentre ? 0.5f : 1.0f);
        arc (juce::jmin (origin, value), juce::jmax (origin, value), valueColour (travelled));
    }

    if (live() >= 0.0f)
    {
        const float size = style.valueAlwaysVisible ? 6.0f : 8.0f;   // it must not touch the value
        const auto mark = centre.getPointOnCircumference ((style.valueAlwaysVisible ? 32.5f : 34.0f) * unit, startAngle + sweep * live());
        g.setColour (colour::focus);
        g.fillEllipse (juce::Rectangle<float> { size, size }.withCentre (mark));
    }

    if (style.valueAlwaysVisible || isInUse())
        drawText (g, text(), textFont (style.valueSize), colour::ink, area);
    const auto name = getLocalBounds().toFloat().withTrimmedTop (style.diameter + style.gap);
    drawText (g, getTitle(), textFont (style.nameSize, 0.1f), colour::ink, name, juce::Justification::centredTop);
    if (hasKeyboardFocus (false))
    {
        g.setColour (colour::focus);
        g.drawEllipse (area.reduced (12.5f * unit), 1.5f);
    }
}

MixSlider::MixSlider (juce::RangedAudioParameter& p)
    : ValueControl ("MIX", p, [] (float v) { return juce::String (juce::roundToInt (v)) + " %"; })
{
}

namespace
{
constexpr float barThickness = ringThickness * 104.0f;   // like the rings of MAIN
constexpr float barMargin = 10.0f;                       // from the control's edge to the ends of its travel
constexpr float grip = 9.0f;
}

float MixSlider::travel() const { return juce::jmax (1.0f, static_cast<float> (getWidth()) - 2.0f * barMargin); }
float MixSlider::dragged (juce::Point<float> distance) const { return distance.x / travel(); }

float MixSlider::clicked (juce::Point<float> p) const
{
    const float place = juce::jlimit (0.0f, 1.0f, (p.x - barMargin) / travel());
    // Grabbing the end of the bar beside its exact place must not move it.
    return std::abs (place - proportion()) * travel() <= grip ? -1.0f : place;
}

void MixSlider::paint (juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat();
    const auto bar = [&] (float to, juce::Colour c)
    {
        g.setColour (c);
        g.fillRoundedRectangle (barMargin - 0.5f * barThickness, area.getCentreY() - 0.5f * barThickness, to * travel() + barThickness, barThickness, 0.5f * barThickness);
    };
    bar (1.0f, colour::ring);
    if (proportion() > 0.002f)
        bar (proportion(), valueColour (proportion()));
    if (live() >= 0.0f)
    {
        g.setColour (colour::focus);
        g.fillEllipse (juce::Rectangle<float> { 8.0f, 8.0f }.withCentre ({ barMargin + live() * travel(), area.getBottom() - 4.0f }));
    }
    drawFocus (g, *this, area, 4.0f);
}

LevelBar::LevelBar (const juce::String& title, juce::RangedAudioParameter& p) : ValueControl (title, p, inDecibels) {}

float LevelBar::dragged (juce::Point<float> distance) const { return -distance.y / (static_cast<float> (height) - 56.0f); }

bool LevelBar::hitTest (int x, int) { return std::abs (x - width / 2) <= 20; }

void LevelBar::paint (juce::Graphics& g)
{
    constexpr float centre = 0.5f * width, top = 10.0f, travel = height - 56.0f, bottom = top + travel;
    const auto bar = [&] (float to, juce::Colour c)
    {
        g.setColour (c);
        g.fillRoundedRectangle (centre - 0.5f * barThickness, bottom - to * travel - 0.5f * barThickness, barThickness, to * travel + barThickness, 0.5f * barThickness);
    };
    bar (1.0f, colour::ring);
    if (proportion() > 0.002f)
        bar (proportion(), valueColour (proportion()));
    drawText (g, isInUse() ? text() : getTitle(), textFont (15.0f, isInUse() ? 0.0f : 0.1f), colour::ink, { 0.0f, bottom + 18.0f, width, 24.0f });
    if (hasKeyboardFocus (false))
        drawFocus (g, *this, juce::Rectangle<float> { 24.0f, travel + 20.0f }.withCentre ({ centre, 0.5f * (top + bottom) }), 6.0f);
}

Tabs::Tabs (const juce::String& a, const juce::String& b) : first (a), second (b)
{
    for (auto* tab : { &first, &second })
    {
        tab->setComponentID (tab->getName());
        tab->setTitle (tab->getName());
        tab->setHelpText ("Shows the settings of " + tab->getName());
        tab->setMouseClickGrabsKeyboardFocus (false);
        tab->setClickingTogglesState (true);
        tab->setRadioGroupId (1);
        addAndMakeVisible (tab);
    }
    first.setToggleState (true, juce::dontSendNotification);
    second.onStateChange = [this, last = 0] () mutable
    {
        if (std::exchange (last, chosen()) != chosen())
            juce::NullCheckedInvocation::invoke (onChange);
    };
}

void Tabs::resized()
{
    auto area = getLocalBounds();
    first.setBounds (area.removeFromLeft (getWidth() / 2));
    second.setBounds (area);
}

void Tabs::Tab::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    const auto area = getLocalBounds().toFloat();
    const bool on = getToggleState();
    g.setColour (on ? colour::accentFill : colour::field);
    g.fillRoundedRectangle (area, 6.0f);
    g.setColour (on ? colour::accent : colour::line);
    g.drawRoundedRectangle (area.reduced (0.5f), 6.0f, 1.0f);
    drawText (g, getName(), textFont (15.0f, 0.03f), on ? colour::ink : brighterWhen (highlighted, colour::muted), area);
    drawFocus (g, *this, area, 6.0f);
}

static juce::Font choiceFont() { return textFont (16.0f, 0.05f); }

ChoiceBox::ChoiceBox (const juce::String& title, juce::RangedAudioParameter& p, MenuLook& menuLook)
    : Button (title), parameter (p), look (menuLook), attachment (p, [this] (float)
      {
          repaint();
          setDescription (parameter.getCurrentValueAsText());
          juce::NullCheckedInvocation::invoke (onChange);
      })
{
    setTitle (title);
    setComponentID (p.getParameterID());
    setHelpText (hintFor (p.getParameterID()));
    setMouseClickGrabsKeyboardFocus (false);
    attachment.sendInitialUpdate();
}

void ChoiceBox::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
        showHostMenu (*this, parameter);
    else
        Button::mouseDown (e);
}

void ChoiceBox::clicked (const juce::ModifierKeys&)
{
    juce::PopupMenu menu;
    menu.setLookAndFeel (&look);
    const auto names = parameter.getAllValueStrings();
    const int current = juce::roundToInt (value());
    for (int i = 0; i < names.size(); ++i)
    {
        juce::PopupMenu::Item item { names[i] };
        item.setID (i + 1).setTicked (i == current);
        item.customCallback = new MenuLook::ItemHint { hintForChoice (parameter.getParameterID(), i) };
        menu.addItem (std::move (item));
    }
    menu.showMenuAsync (juce::PopupMenu::Options {}.withTargetComponent (this).withMinimumWidth (getScreenBounds().getWidth()),
                        [safe = juce::Component::SafePointer<ChoiceBox> { this }] (int result)
                        {
                            if (safe == nullptr)
                                return;
                            juce::NullCheckedInvocation::invoke (safe->look.onHint, juce::String {});
                            if (result > 0)
                                safe->attachment.setValueAsCompleteGesture (static_cast<float> (result - 1));
                        });
}

juce::Rectangle<float> ChoiceBox::textArea() const { return getLocalBounds().toFloat().withTrimmedLeft (13.0f).withTrimmedRight (24.0f); }

bool ChoiceBox::fits (const juce::String& choice) const
{
    return juce::GlyphArrangement::getStringWidth (choiceFont(), choice.toUpperCase()) <= textArea().getWidth();
}

void ChoiceBox::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    const auto area = getLocalBounds().toFloat();
    g.setColour (colour::field);
    g.fillRoundedRectangle (area, 6.0f);
    g.setColour (highlighted ? colour::muted : colour::line);
    g.drawRoundedRectangle (area.reduced (0.5f), 6.0f, 1.0f);
    drawText (g, parameter.getCurrentValueAsText().toUpperCase(), choiceFont(), colour::ink, textArea(), juce::Justification::centredLeft);
    juce::Path arrow;
    arrow.startNewSubPath (area.getRight() - 22.0f, area.getCentreY() - 2.0f);
    arrow.lineTo (area.getRight() - 17.5f, area.getCentreY() + 2.5f);
    arrow.lineTo (area.getRight() - 13.0f, area.getCentreY() - 2.0f);
    g.setColour (colour::ink);
    g.strokePath (arrow, juce::PathStrokeType { 1.4f });
    drawFocus (g, *this, area, 6.0f);
}

PushButton::PushButton (const juce::String& name, juce::RangedAudioParameter* p) : Button (name), parameter (p)
{
    setTitle (name);
    setMouseClickGrabsKeyboardFocus (false);
    setComponentID (p != nullptr ? p->getParameterID() : name.toLowerCase());
    if (p != nullptr)
    {
        setHelpText (hintFor (p->getParameterID()));
        setClickingTogglesState (true);
        attachment = std::make_unique<juce::ButtonParameterAttachment> (*p, *this);
    }
}

void PushButton::mouseDown (const juce::MouseEvent& e)
{
    if (parameter != nullptr && e.mods.isPopupMenu())
        showHostMenu (*this, *parameter);
    else
        Button::mouseDown (e);
}

void PushButton::buttonStateChanged()
{
    if (onHover != nullptr)
        onHover (isOver());
}

int NavButton::bestWidth() const
{
    return juce::roundToInt (juce::GlyphArrangement::getStringWidth (textFont (16.0f, 0.09f), getName())) + 40;
}

void NavButton::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    const auto area = getLocalBounds().toFloat();
    const bool on = getToggleState();
    drawText (g, getName(), textFont (16.0f, 0.09f), on ? juce::Colour { 0xfff4effc } : brighterWhen (highlighted, colour::muted), area);
    if (on)
    {
        g.setColour (colour::accent);
        g.fillRect (area.reduced (4.0f, 0.0f).withTop (area.getBottom() - 4.0f).withHeight (3.0f));
    }
    drawFocus (g, *this, area, 4.0f);
}

void ChevronButton::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    const auto area = getLocalBounds().toFloat();
    const auto centre = area.getCentre();
    const float way = right ? 1.0f : -1.0f;
    juce::Path chevron;
    chevron.startNewSubPath (centre.translated (-3.0f * way, -6.0f));
    chevron.lineTo (centre.translated (3.0f * way, 0.0f));
    chevron.lineTo (centre.translated (-3.0f * way, 6.0f));
    g.setColour (brighterWhen (highlighted, colour::ink));
    g.strokePath (chevron, juce::PathStrokeType { 1.6f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded });
    drawFocus (g, *this, area, 6.0f);
}

void PresetNameButton::setPreset (const juce::String& newName, const juce::String& newLine, bool isChanged)
{
    if (name == newName && line == newLine && changed == isChanged)
        return;
    name = newName;
    line = newLine;
    changed = isChanged;
    setDescription (name.isEmpty() ? juce::String { "No preset" } : name + ", " + line + (changed ? ", changed" : ""));
    repaint();
}

void PresetNameButton::setHint (const juce::String& newHint)
{
    hint = newHint;
    repaint();
}

void PresetNameButton::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    constexpr float widest = 300.0f, dot = 8.0f;
    const auto area = getLocalBounds().toFloat();
    const auto font = textFont (17.0f, 0.04f);
    auto shown = name.isEmpty() ? juce::String { "No preset" } : name;
    const auto width = [&] { return juce::GlyphArrangement::getStringWidth (font, shown); };
    for (int length = shown.length(); width() > widest && length > 0; --length)
        shown = name.substring (0, length).trimEnd() + "...";
    drawText (g, shown, font, name.isEmpty() ? brighterWhen (highlighted, colour::muted) : brighterWhen (highlighted, colour::ink), area.withY (17.0f).withHeight (24.0f));
    if (changed && name.isNotEmpty())
    {
        g.setColour (colour::accent);
        g.fillEllipse (juce::Rectangle<float> { dot, dot }.withCentre ({ area.getCentreX() - 0.5f * width() - 11.0f, 29.5f }));
    }
    drawText (g, hint.isEmpty() ? line : hint, textFont (15.0f, hint.isEmpty() ? 0.1f : 0.0f), colour::muted, area.withY (41.0f).withHeight (22.0f));
    drawFocus (g, *this, area.reduced (0.0f, 8.0f), 6.0f);
}

void SaveButton::setChanged (bool isChanged)
{
    if (std::exchange (changed, isChanged) != isChanged)
        repaint();
}

void SaveButton::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    const auto area = getLocalBounds().toFloat();
    const bool open = getToggleState();
    drawText (g, getName(), textFont (16.0f, 0.09f), open || changed ? colour::ink : brighterWhen (highlighted, colour::muted), area);
    if (open)
    {
        g.setColour (colour::accent);
        g.fillRect (area.withSizeKeepingCentre (48.0f, 3.0f).withY (area.getBottom() - 4.0f));
    }
    drawFocus (g, *this, area, 4.0f);
}

void BoxButton::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    const auto area = getLocalBounds().toFloat();
    const float alpha = isEnabled() ? 1.0f : 0.4f;
    g.setColour ((main ? colour::accentFill : colour::field).withMultipliedAlpha (alpha));
    g.fillRoundedRectangle (area, 6.0f);
    g.setColour ((main ? colour::accent : highlighted ? colour::muted : colour::line).withMultipliedAlpha (alpha));
    g.drawRoundedRectangle (area.reduced (0.5f), 6.0f, 1.0f);
    drawText (g, getButtonText(), textFont (15.0f, 0.06f), brighterWhen (highlighted, colour::ink).withMultipliedAlpha (alpha), area);
    drawFocus (g, *this, area, 6.0f);
}

FreezeButton::FreezeButton (juce::RangedAudioParameter& p) : PushButton ("FREEZE", &p) {}

void FreezeButton::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    const auto area = getLocalBounds().toFloat();
    const auto box = area.withWidth (area.getHeight());
    const bool on = getToggleState();
    if (on)
    {
        g.setColour (colour::accentFill);
        g.fillRoundedRectangle (box, 9.0f);
    }
    g.setColour (on ? colour::accent : brighterWhen (highlighted, colour::strongLine));
    g.drawRoundedRectangle (box.reduced (0.5f), 9.0f, 1.0f);
    g.setColour (colour::ink);
    strokeIcon (g, "M12 2v20M3.3 7l17.4 10M3.3 17L20.7 7M9 3.5l3 3 3-3M9 20.5l3-3 3 3M2.9 10.6L7 9.5 5.9 5.4M21.1 13.4L17 14.5l1.1 4.1M5.9 18.6L7 14.5l-4.1-1.1M18.1 5.4L17 9.5l4.1 1.1",
                box.withSizeKeepingCentre (27.0f, 27.0f), 1.5f, juce::PathStrokeType::rounded);
    drawText (g, getName(), textFont (16.0f, 0.09f), colour::ink, area.withTrimmedLeft (box.getWidth() + 14.0f), juce::Justification::centredLeft);
    drawFocus (g, *this, box, 9.0f);
}

ToggleBox::ToggleBox (const juce::String& name, juce::RangedAudioParameter& p) : PushButton (name, &p) {}

void ToggleBox::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    const auto area = getLocalBounds().toFloat();
    const bool on = getToggleState();
    g.setColour (on ? colour::accentFill : colour::field);
    g.fillRoundedRectangle (area, 6.0f);
    g.setColour (on ? colour::accent : highlighted ? colour::muted : colour::line);
    g.drawRoundedRectangle (area.reduced (0.5f), 6.0f, 1.0f);
    drawText (g, getName(), textFont (16.0f, 0.05f), on ? colour::ink : brighterWhen (highlighted, colour::muted), area);
    drawFocus (g, *this, area, 6.0f);
}

SettingsButton::SettingsButton() : PushButton ("Settings") {}

void SettingsButton::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    const auto area = getLocalBounds().toFloat();
    const auto icon = area.withSizeKeepingCentre (25.0f, 25.0f);
    g.setColour (brighterWhen (highlighted, colour::ink));
    const float unit = icon.getWidth() / 24.0f;
    g.drawEllipse (juce::Rectangle<float> { 13.6f * unit, 13.6f * unit }.withCentre (icon.getCentre()), 1.7f * unit);
    juce::Path teeth;
    for (int i = 0; i < 8; ++i)
    {
        const float angle = static_cast<float> (i) * juce::MathConstants<float>::pi / 4.0f;
        teeth.startNewSubPath (icon.getCentre().getPointOnCircumference (7.4f * unit, angle));
        teeth.lineTo (icon.getCentre().getPointOnCircumference (10.6f * unit, angle));
    }
    g.strokePath (teeth, juce::PathStrokeType { 2.6f * unit });
    drawFocus (g, *this, area, 6.0f);
}

} // namespace nebula::ui
