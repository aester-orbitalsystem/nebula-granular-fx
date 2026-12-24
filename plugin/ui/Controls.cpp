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

int Knob::height() const { return juce::roundToInt (link::room + style.diameter + style.gap + 1.3f * style.nameSize); }

juce::Rectangle<float> Knob::ring() const
{
    return getLocalBounds().toFloat().withTrimmedTop (link::room).removeFromTop (style.diameter).withSizeKeepingCentre (style.diameter, style.diameter);
}

juce::Rectangle<float> Knob::numberArea() const { return ring().withSizeKeepingCentre (0.74f * style.diameter, 1.7f * style.valueSize); }

bool Knob::hitTest (int x, int y)
{
    const auto p = juce::Point { x, y }.toFloat();
    return ring().getCentre().getDistanceFrom (p) <= 0.5f * style.diameter || gripAt (p).has_value();
}

float Knob::arcRadius (int lfo) const
{
    const float edge = 0.5f * style.diameter;
    return lfo == 0 ? edge + link::arcGap : edge - ringThickness * style.diameter - link::arcGap;
}

// In the gap at the bottom of the ring, where the value never goes.
juce::Point<float> Knob::dotAt (int index, bool isRaised) const
{
    const auto area = ring();
    return { area.getCentreX() + link::dotDistance * (static_cast<float> (index) - 0.5f * static_cast<float> (numLinks() - 1)),
             area.getBottom() - 1.0f - (isRaised && style.valueAlwaysVisible ? link::lift : 0.0f) };
}

float Knob::placeAt (juce::Point<float> p) const
{
    return juce::jlimit (0.0f, 1.0f, (ring().getCentre().getAngleToPoint (p) - startAngle) / sweep);
}

std::optional<ValueControl::Grip> Knob::gripAt (juce::Point<float> p) const
{
    if (numLinks() == 0)
        return {};
    const auto linked = reaches (false);
    for (int i = 0; i < static_cast<int> (linked.size()); ++i)
        if (const auto& l = linked[static_cast<std::size_t> (i)]; dotAt (i, lfoInUse() == l.lfo).getDistanceFrom (p) <= dotRadius() + 3.0f)
            return Grip { l.lfo, false };
    const float distance = ring().getCentre().getDistanceFrom (p), place = (ring().getCentre().getAngleToPoint (p) - startAngle) / sweep;
    for (const auto& l : linked)
    {
        const float away = distance - arcRadius (l.lfo);
        const bool isNear = l.lfo == 0 ? away >= -3.0f && away <= 6.0f : away >= -4.0f && away <= 3.0f;
        if (isNear && l.to - l.from > 0.004f && place >= l.from - 0.02f && place <= l.to + 0.02f)
            return Grip { l.lfo, true };
    }
    return {};
}

void Knob::paint (juce::Graphics& g)
{
    const auto area = ring();
    const auto centre = area.getCentre();
    const float unit = style.diameter / 100.0f, stroke = ringThickness * style.diameter, radius = 0.5f * (style.diameter - stroke);
    const auto arcAt = [&] (float distance, float width, float from, float to, juce::Colour c)
    {
        juce::Path path;
        path.addCentredArc (centre.x, centre.y, distance, distance, 0.0f, startAngle + sweep * from, startAngle + sweep * to, true);
        g.setColour (c);
        g.strokePath (path, juce::PathStrokeType { width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded });
    };
    const auto arc = [&] (float from, float to, juce::Colour c) { arcAt (radius, stroke, from, to, c); };
    const float value = proportion();
    g.setColour (carriedTint());
    g.fillEllipse (area);
    g.setColour (colour::ring);
    g.drawEllipse (juce::Rectangle<float> { 2.0f * radius, 2.0f * radius }.withCentre (centre), stroke);
    if (added() > value + 0.002f)
        arc (value, added(), colour::texture);
    const float origin = style.fromCentre ? 0.5f : 0.0f;
    if (std::abs (value - origin) > 0.002f)
    {
        const float travelled = std::abs (value - origin) / (style.fromCentre ? 0.5f : 1.0f);
        arc (juce::jmin (origin, value), juce::jmax (origin, value), style.isTexture ? colour::texture : valueColour (travelled));
    }

    const auto inUse = lfoInUse();
    const auto linked = reaches (true);
    for (const auto& l : linked)
    {
        const auto c = link::colourOf (l.lfo);
        arcAt (arcRadius (l.lfo), link::arcWidth, 0.0f, 1.0f, c.withAlpha (link::restOfArc));
        if (l.to - l.from > 0.002f)
            arcAt (arcRadius (l.lfo), inUse == l.lfo ? link::arcWidthInUse : link::arcWidth, l.from, l.to, c);
    }
    if (live() >= 0.0f)
    {
        const float size = style.valueAlwaysVisible ? 6.0f : 8.0f;   // it must not touch the value
        const auto mark = centre.getPointOnCircumference (32.5f * unit, startAngle + sweep * live());
        g.setColour (colour::focus);
        g.fillEllipse (juce::Rectangle<float> { size, size }.withCentre (mark));
    }

    const auto name = getLocalBounds().toFloat().withTrimmedTop (link::room + style.diameter + style.gap);
    const auto used = std::find_if (linked.begin(), linked.end(), [&] (const Reach& l) { return inUse == l.lfo; });
    if (used != linked.end())
    {
        drawText (g, shownAmount (used->amount), mediumFont (style.valueSize), link::colourOf (used->lfo), area);
        drawText (g, "AMOUNT", textFont (style.nameSize, 0.06f), link::colourOf (used->lfo), name, juce::Justification::centredTop);
    }
    else
    {
        if (style.valueAlwaysVisible || isInUse())
            drawNumber (g, textFont (style.valueSize));
        drawText (g, getTitle(), textFont (style.nameSize, 0.1f), colour::ink, name, juce::Justification::centredTop);
    }
    int index = 0;
    for (const auto& l : reaches (false))
    {
        const auto dot = dotAt (index++, inUse == l.lfo);
        drawDot (g, dot, l.lfo, dotRadius());
        if (inUse == l.lfo)
            drawArrows (g, dot, l.lfo, dotRadius(), bounce());
    }
    if (isFocusedByKeys (*this))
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

float MixSlider::travel() const { return juce::jmax (1.0f, static_cast<float> (getWidth() - nameWidth) - 2.0f * barMargin); }
float MixSlider::dragged (juce::Point<float> distance) const { return distance.x / travel(); }
float MixSlider::placeAt (juce::Point<float> p) const { return juce::jlimit (0.0f, 1.0f, (p.x - barMargin) / travel()); }

float MixSlider::clicked (juce::Point<float> p) const
{
    const float place = placeAt (p);
    if (numberArea().contains (p))
        return -1.0f;
    // Grabbing the end of the bar beside its exact place must not move it.
    return std::abs (place - proportion()) * travel() <= grip ? -1.0f : place;
}

float MixSlider::lineHeight (int lfo) const { return 0.5f * static_cast<float> (getHeight()) + (lfo == 0 ? -10.0f : 10.0f); }

// Between the bar and the name, which leaves room for a value such as "100 %".
juce::Point<float> MixSlider::dotAt (int index) const
{
    return { static_cast<float> (getWidth()) - 69.0f - 22.0f * static_cast<float> (numLinks() - 1 - index), 0.5f * static_cast<float> (getHeight()) };
}

juce::Rectangle<float> MixSlider::numberArea() const { return getLocalBounds().toFloat().removeFromRight (60.0f).withSizeKeepingCentre (60.0f, 28.0f); }

bool MixSlider::hitTest (int x, int y)
{
    return numberArea().contains (juce::Point { x, y }.toFloat()) || (x <= getWidth() - nameWidth && std::abs (y - getHeight() / 2) <= 14) || gripAt (juce::Point { x, y }.toFloat()).has_value();
}

std::optional<ValueControl::Grip> MixSlider::gripAt (juce::Point<float> p) const
{
    const auto linked = reaches (false);
    for (int i = 0; i < static_cast<int> (linked.size()); ++i)
        if (dotAt (i).getDistanceFrom (p) <= link::dotOnMain + 1.0f)
            return Grip { linked[static_cast<std::size_t> (i)].lfo, false };
    const float place = (p.x - barMargin) / travel();
    for (const auto& l : linked)
        if (std::abs (p.y - lineHeight (l.lfo)) <= 3.5f && l.to - l.from > 0.004f && place >= l.from - 0.005f && place <= l.to + 0.005f)
            return Grip { l.lfo, true };
    return {};
}

void MixSlider::paint (juce::Graphics& g)
{
    const auto all = getLocalBounds().toFloat();
    const auto area = all.withTrimmedRight (static_cast<float> (nameWidth));
    const auto line = [&] (float middle, float thickness, float from, float to, juce::Colour c)
    {
        g.setColour (c);
        g.fillRoundedRectangle (barMargin + from * travel() - 0.5f * thickness, middle - 0.5f * thickness, (to - from) * travel() + thickness, thickness, 0.5f * thickness);
    };
    const auto bar = [&] (float to, juce::Colour c) { line (area.getCentreY(), barThickness, 0.0f, to, c); };
    g.setColour (carriedTint());
    g.fillRoundedRectangle (area.withSizeKeepingCentre (area.getWidth(), 36.0f), 18.0f);
    bar (1.0f, colour::ring);
    if (proportion() > 0.002f)
        bar (proportion(), valueColour (proportion()));

    const auto inUse = lfoInUse();
    const auto linked = reaches (true);
    for (const auto& l : linked)
    {
        line (lineHeight (l.lfo), link::arcWidth, 0.0f, 1.0f, link::colourOf (l.lfo).withAlpha (link::restOfArc));
        line (lineHeight (l.lfo), inUse == l.lfo ? link::arcWidthInUse : link::arcWidth, l.from, l.to, link::colourOf (l.lfo));
    }
    if (live() >= 0.0f)
    {
        const juce::Point at { barMargin + live() * travel(), area.getCentreY() };
        g.setColour (colour::background);
        g.fillEllipse (juce::Rectangle<float> { 11.0f, 11.0f }.withCentre (at));
        g.setColour (colour::focus);
        g.fillEllipse (juce::Rectangle<float> { 8.0f, 8.0f }.withCentre (at));
    }

    int index = 0;
    for (const auto& l : reaches (false))
    {
        const auto dot = dotAt (index++);
        drawDot (g, dot, l.lfo, link::dotOnMain);
        if (inUse == l.lfo)
            drawArrows (g, dot, l.lfo, link::dotOnMain, bounce());
    }
    const auto used = std::find_if (linked.begin(), linked.end(), [&] (const Reach& l) { return inUse == l.lfo; });
    const auto name = all.withLeft (area.getRight());
    if (used != linked.end())
        drawText (g, shownAmount (used->amount), mediumFont (16.0f), link::colourOf (used->lfo), name, juce::Justification::centredRight);
    else if (isInUse())
        drawNumber (g, textFont (16.0f), juce::Justification::centredRight);
    else
        drawText (g, getTitle(), textFont (16.0f, 0.09f), colour::ink, name, juce::Justification::centredRight);
    drawFocus (g, *this, area.withSizeKeepingCentre (area.getWidth(), 28.0f), 4.0f);
}

LevelBar::LevelBar (const juce::String& title, juce::RangedAudioParameter& p) : ValueControl (title, p, inDecibels) {}

float LevelBar::dragged (juce::Point<float> distance) const { return -distance.y / (static_cast<float> (height) - 56.0f); }

juce::Rectangle<float> LevelBar::numberArea() const { return { 4.0f, static_cast<float> (height) - 28.0f, width - 8.0f, 24.0f }; }

bool LevelBar::hitTest (int x, int y) { return std::abs (x - width / 2) <= 20 || numberArea().contains (juce::Point { x, y }.toFloat()); }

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
    if (isInUse())
        drawNumber (g, textFont (15.0f));
    else
        drawText (g, getTitle(), textFont (15.0f, 0.1f), colour::ink, numberArea());
    drawFocus (g, *this, juce::Rectangle<float> { 24.0f, travel + 20.0f }.withCentre ({ centre, 0.5f * (top + bottom) }), 6.0f);
}

ChoiceBox::ChoiceBox (const juce::String& title, juce::RangedAudioParameter& p)
    : Button (title), parameter (p), attachment (p, [this] (float)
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
    auto* menu = Menu::of (*this);
    if (menu == nullptr)
        return;
    const auto names = parameter.getAllValueStrings();
    const int current = juce::roundToInt (value());
    MenuItems items;
    for (int i = 0; i < names.size(); ++i)
        items.push_back ({ .text = names[i].toUpperCase(),
                           .action = [safe = SafePointer<ChoiceBox> { this }, i] { if (safe != nullptr) safe->attachment.setValueAsCompleteGesture (static_cast<float> (i)); },
                           .hint = hintForChoice (parameter.getParameterID(), i),
                           .ticked = i == current });
    menu->openUnder (*this, std::move (items));
}

juce::Rectangle<float> ChoiceBox::textArea() const { return getLocalBounds().toFloat().withTrimmedLeft (static_cast<float> (Menu::textInset)).withTrimmedRight (24.0f); }

bool ChoiceBox::fits (const juce::String& choice) const
{
    return juce::GlyphArrangement::getStringWidth (Menu::font(), choice.toUpperCase()) <= textArea().getWidth();
}

void ChoiceBox::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    const auto area = getLocalBounds().toFloat();
    const auto* menu = Menu::of (*this);
    const bool isOpen = menu != nullptr && menu->isOpenFor (*this);
    g.setColour (colour::field);
    g.fillRoundedRectangle (area, 6.0f);
    g.setColour (isOpen ? colour::accent : highlighted ? colour::muted : colour::line);
    g.drawRoundedRectangle (area.reduced (0.5f), 6.0f, 1.0f);
    drawText (g, parameter.getCurrentValueAsText().toUpperCase(), Menu::font(), colour::ink, textArea(), juce::Justification::centredLeft);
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

void NavButton::joinTo (NavButton& right)
{
    const int middle = (getRight() + right.getX()) / 2;
    joinedRight = middle - getRight();
    right.joinedLeft = right.getX() - middle;
    setBounds (getBounds().withRight (middle));
    right.setBounds (right.getBounds().withLeft (middle));
}

void NavButton::setMark (bool isMarked)
{
    if (std::exchange (marked, isMarked) != isMarked)
        repaint();
}

void NavButton::setHeld (float amount, juce::Colour c)
{
    heldColour = c;
    if (std::abs (std::exchange (held, amount) - amount) > 0.0f)
        repaint();
}

void NavButton::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    const auto area = getLocalBounds().withTrimmedLeft (joinedLeft).withTrimmedRight (joinedRight).toFloat();
    const bool on = getToggleState();
    drawText (g, getName(), textFont (16.0f, 0.09f), on ? juce::Colour { 0xfff4effc } : brighterWhen (highlighted, colour::muted), area);
    if (marked)
    {
        const float right = area.getCentreX() + 0.5f * juce::GlyphArrangement::getStringWidth (textFont (16.0f, 0.09f), getName());
        g.setColour (colour::accent);
        g.fillEllipse (juce::Rectangle<float> { 6.0f, 6.0f }.withCentre ({ right + 6.0f, area.getCentreY() - 8.0f }));
    }
    if (on)
    {
        g.setColour (colour::accent);
        g.fillRect (area.reduced (4.0f, 0.0f).withTop (area.getBottom() - 4.0f).withHeight (3.0f));
    }
    else if (held > 0.0f)
    {
        const auto line = area.reduced (4.0f, 0.0f).withTop (area.getBottom() - 4.0f).withHeight (3.0f);
        g.setColour (heldColour);
        g.fillRect (line.withWidth (held * line.getWidth()));
    }
    drawFocus (g, *this, area, 4.0f);
}

namespace
{
const juce::Rectangle<int> newsPlace { 199, 10, 28, 36 };   // between the line and the name

// Four thin points around the centre.
juce::Path fourPoints (juce::Point<float> centre, float reach, float turn)
{
    juce::Path star;
    star.addStar (centre, 4, 0.2f * reach, reach, turn);
    return star;
}

void drawNews (juce::Graphics& g, juce::Point<float> centre, float glint)
{
    const float halo = 13.0f;
    g.setGradientFill ({ colour::ink.withAlpha (0.08f + 0.4f * glint), centre, colour::ink.withAlpha (0.0f), centre.translated (halo, 0.0f), true });
    g.fillEllipse (juce::Rectangle<float> { 2.0f * halo, 2.0f * halo }.withCentre (centre));
    g.setColour (juce::Colours::white.withAlpha (0.75f * glint));
    g.fillPath (fourPoints (centre, 6.0f * glint, 0.25f * juce::MathConstants<float>::pi));
    g.setColour (juce::Colours::white.withAlpha (0.85f + 0.15f * glint));
    g.fillPath (fourPoints (centre, 8.0f + 4.5f * glint, 0.0f));
}
}

void AboutButton::press()
{
    pressedAt = juce::Time::getMillisecondCounterHiRes();
    ignored = false;
}

bool AboutButton::release() { return std::exchange (pressedAt, 0.0) > 0.0 && ! ignored; }

double AboutButton::secondsHeld() const { return pressedAt > 0.0 ? 0.001 * (juce::Time::getMillisecondCounterHiRes() - pressedAt) : 0.0; }

void AboutButton::mouseDown (const juce::MouseEvent& e)
{
    press();
    PushButton::mouseDown (e);
}

void AboutButton::mouseUp (const juce::MouseEvent& e)
{
    if (! release())
        setState (buttonNormal);   // so that it does not count as a click
    PushButton::mouseUp (e);
}

bool AboutButton::keyPressed (const juce::KeyPress& k)
{
    if (k != juce::KeyPress::returnKey && k != juce::KeyPress::spaceKey)
        return PushButton::keyPressed (k);
    if (key == 0)
    {
        key = k.getKeyCode();
        press();
    }
    return true;   // also when the system repeats it
}

bool AboutButton::keyStateChanged (bool isDownNow)
{
    if (key == 0)
        return PushButton::keyStateChanged (isDownNow);
    if (! juce::KeyPress::isKeyCurrentlyDown (key))
    {
        key = 0;
        if (release())
            triggerClick();
    }
    return true;
}

void AboutButton::focusLost (FocusChangeType)
{
    if (std::exchange (key, 0) != 0)
        release();
}

void AboutButton::moveStar (juce::Point<float> away)
{
    if (std::exchange (star, away) != away)
        repaint();
}

void AboutButton::setNews (bool isNew)
{
    if (std::exchange (news, isNew) != isNew)
        repaint();
}

void AboutButton::twinkle (double seconds)
{
    if (! news)
        return;
    const double wave = 0.5 + 0.5 * std::sin (juce::MathConstants<double>::twoPi * seconds / 2.2);
    glint = static_cast<float> (wave * wave * wave);   // a short flash, then a longer rest
    repaint (newsPlace);
}

void AboutButton::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    const auto place = getLocalBounds().toFloat();
    if (highlighted)
    {
        g.setColour (colour::accentFill.withAlpha (0.5f));
        g.fillRoundedRectangle (place, 8.0f);
    }
    const float middle = place.getCentreY();
    const auto logo = juce::AffineTransform::scale (56.0f / 90.0f).translated (14.0f, middle - 23.0f * 56.0f / 90.0f);
    g.setColour (colour::ink);
    g.strokePath (juce::Drawable::parseSVGPath ("M27 40 C12 47 0 45 5 35 C12 21 47 3 72 2 C89 2 88 11 70 22"), juce::PathStrokeType { 2.0f }, logo);
    g.fillPath (juce::Drawable::parseSVGPath ("M46 9 C46.6 17.5 47.6 19.6 57 21 C47.6 22 46.4 24.4 44.5 37 C43.9 24.6 42.6 22.6 33 22.6 C42.2 20.8 44 18.4 46 9Z"), juce::AffineTransform::translation (star).followedBy (logo));

    const auto left = juce::Justification::centredLeft;
    const auto brand = textFont (17.0f, 0.06f);
    drawText (g, "ORBITAL", brand, colour::ink, { 80.0f, middle - 20.0f, 100.0f, 20.0f }, left);
    drawText (g, "SYSTEM", brand, colour::ink, { 80.0f, middle, 100.0f, 20.0f }, left);
    drawText (g, "Nebula", titleFont (36.0f), colour::ink, { 229.0f, middle - 28.0f, 150.0f, 34.0f }, left);
    drawText (g, "GRANULAR FX", textFont (12.0f, 0.26f), colour::ink, { 230.0f, middle + 9.0f, 150.0f, 15.0f }, left);
    g.setColour (colour::strongLine);
    g.fillRect (196.0f, middle - 23.0f, 1.0f, 46.0f);

    const juce::Point<float> centre { 370.0f, middle };
    const float way = getToggleState() ? -1.0f : 1.0f;   // up while the panel is open
    juce::Path chevron;
    chevron.startNewSubPath (centre.translated (-6.0f, -3.0f * way));
    chevron.lineTo (centre.translated (0.0f, 3.0f * way));
    chevron.lineTo (centre.translated (6.0f, -3.0f * way));
    g.setColour (highlighted || getToggleState() ? colour::ink : colour::muted);
    g.strokePath (chevron, juce::PathStrokeType { 1.6f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded });
    if (news)
        drawNews (g, { static_cast<float> (newsPlace.getCentreX()), middle - 4.0f }, glint);
    drawFocus (g, *this, place, 8.0f);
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
    setDescription (name.isEmpty() ? juce::String { "No preset" } : name + (line.isEmpty() ? "" : ", " + line) + (changed ? ", changed" : ""));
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

void BoxButton::setMain (bool isMain)
{
    if (std::exchange (main, isMain) != isMain)
        repaint();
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

CornerButton::CornerButton (const juce::String& name, const char* s, float t, juce::RangedAudioParameter* p) : PushButton (name, p), sign (s), thickness (t) {}

void CornerButton::setLight (float amount)
{
    if (std::abs (std::exchange (light, amount) - amount) > 0.0f)
        repaint();
}

void CornerButton::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    const bool on = getToggleState();
    const juce::Rectangle<float> box { 0.5f * static_cast<float> (getWidth()) - 23.5f, 6.0f, 47.0f, 47.0f };
    g.setColour (colour::accentFill.withAlpha (on ? 1.0f : light));
    g.fillRoundedRectangle (box, 9.0f);
    g.setColour (on || light > 0.05f ? colour::accent : highlighted ? colour::muted : colour::strongLine);
    g.drawRoundedRectangle (box.reduced (0.5f), 9.0f, 1.0f);
    g.setColour (colour::ink);
    strokeIcon (g, sign, box.withSizeKeepingCentre (24.0f, 24.0f), thickness, juce::PathStrokeType::rounded);
    drawText (g, getName(), textFont (15.0f, 0.06f), on || highlighted ? colour::ink : colour::muted, getLocalBounds().toFloat().withTop (58.0f).withHeight (20.0f));
    drawFocus (g, *this, box, 9.0f);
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

namespace
{
void drawSwitch (juce::Graphics& g, juce::Point<float> centre, bool on, bool highlighted)
{
    const auto track = juce::Rectangle<float> { 36.0f, 20.0f }.withCentre (centre);
    g.setColour (on ? colour::accent : highlighted ? colour::strongLine : colour::ring);
    g.fillRoundedRectangle (track, 10.0f);
    g.setColour (on ? colour::background : highlighted ? colour::ink : colour::muted);
    g.fillEllipse (juce::Rectangle<float> { 13.0f, 13.0f }.withCentre ({ on ? track.getRight() - 10.0f : track.getX() + 10.0f, centre.y }));
}
}

NameSwitch::NameSwitch (const juce::String& name, juce::RangedAudioParameter& p) : PushButton (name, &p) { buttonStateChanged(); }

void NameSwitch::buttonStateChanged()
{
    setHelpText ((getToggleState() ? "" : "Off. ") + hintFor (getComponentID()));
    PushButton::buttonStateChanged();
}

void NameSwitch::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    const auto area = getLocalBounds().toFloat();
    const bool on = getToggleState();
    const auto dot = juce::Rectangle<float> { 7.0f, 7.0f }.withCentre ({ area.getX() + 8.0f, area.getCentreY() });
    g.setColour (on ? colour::accent : highlighted ? colour::muted : colour::strongLine);
    if (on)
        g.fillEllipse (dot);
    else
        g.drawEllipse (dot.reduced (0.5f), 1.2f);
    drawText (g, getName(), textFont (15.0f, 0.06f), on ? colour::ink : brighterWhen (highlighted, colour::muted), area.withTrimmedLeft (19.0f), juce::Justification::centredLeft);
    drawFocus (g, *this, area, 5.0f);
}

void NumberText::paint (juce::Graphics& g)
{
    drawNumber (g, textFont (15.0f));
    drawFocus (g, *this, getLocalBounds().toFloat(), 5.0f);
}

SmallSwitch::SmallSwitch (const juce::String& name, juce::RangedAudioParameter& p) : PushButton (name, &p)
{
    setComponentID (p.getParameterID() + "Small");
    buttonStateChanged();
}

void SmallSwitch::buttonStateChanged()
{
    setHelpText ((getToggleState() ? "Switches off " : "Switches on ") + getName());
    PushButton::buttonStateChanged();
}

void SmallSwitch::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    const auto area = getLocalBounds().toFloat();
    drawSwitch (g, area.getCentre(), getToggleState(), highlighted);
    drawFocus (g, *this, area.reduced (2.0f), 6.0f);
}

EffectSwitch::EffectSwitch (const juce::String& name, juce::RangedAudioParameter& p, bool isTitle) : PushButton (name, &p), title (isTitle)
{
    buttonStateChanged();
}

void EffectSwitch::buttonStateChanged()
{
    setHelpText ((getToggleState() ? "" : "Off. ") + hintFor (getComponentID()));
    PushButton::buttonStateChanged();
}

void EffectSwitch::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    const auto area = getLocalBounds().toFloat();
    const bool on = getToggleState();
    const float margin = title ? 20.0f : 10.0f, middle = title ? 23.0f : 21.0f;
    drawText (g, getName(), title ? panelTitleFont() : mediumFont (15.0f, 0.1f), on ? colour::ink : title ? colour::ink.withAlpha (0.68f) : colour::muted,
              area.withTrimmedLeft (margin).withHeight (2.0f * middle), juce::Justification::centredLeft);
    drawSwitch (g, { area.getRight() - margin - 18.0f, middle }, on, highlighted);
    drawFocus (g, *this, area.reduced (2.0f), 6.0f);
}

SettingsButton::SettingsButton() : PushButton ("Settings") {}

bool SettingsButton::isOpen() const
{
    const auto* menu = Menu::of (*this);
    return menu != nullptr && menu->isOpenFor (*this);
}

void SettingsButton::advance (float seconds)
{
    constexpr float eighth = juce::MathConstants<float>::pi / 4.0f;   // from one tooth to the next
    const float wanted = isOpen() ? 2.0f * eighth : isOver() ? 0.5f * eighth : 0.0f;
    const float step = (wanted - turned) * (1.0f - std::exp (-seconds / 0.07f));
    if (std::abs (wanted - turned) < 0.002f)
        turned = wanted;
    else
        turned += step;
    if (std::abs (step) > 0.0f)
        repaint();
}

void SettingsButton::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    const auto area = getLocalBounds().toFloat();
    const auto icon = area.withSizeKeepingCentre (25.0f, 25.0f);
    const bool open = isOpen();
    g.setColour (open ? colour::accent : highlighted ? colour::ink : colour::muted);
    const float unit = icon.getWidth() / 24.0f;
    g.drawEllipse (juce::Rectangle<float> { 13.6f * unit, 13.6f * unit }.withCentre (icon.getCentre()), 1.7f * unit);
    juce::Path teeth;
    for (int i = 0; i < 8; ++i)
    {
        const float angle = static_cast<float> (i) * juce::MathConstants<float>::pi / 4.0f + turned;
        teeth.startNewSubPath (icon.getCentre().getPointOnCircumference (7.4f * unit, angle));
        teeth.lineTo (icon.getCentre().getPointOnCircumference (10.6f * unit, angle));
    }
    g.strokePath (teeth, juce::PathStrokeType { 2.6f * unit });
    if (open)   // as under the open tab
        g.fillRect (area.reduced (4.0f, 0.0f).withTop (area.getBottom() - 4.0f).withHeight (3.0f));
    drawFocus (g, *this, area, 6.0f);
}

} // namespace nebula::ui
