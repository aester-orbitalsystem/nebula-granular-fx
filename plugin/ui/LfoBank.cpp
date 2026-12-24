#include "LfoBank.h"

#include "Hints.h"
#include "modulation/LfoShapes.h"

namespace nebula::ui
{

namespace
{
constexpr int numLiving = numLfoShapes - firstLivingShape, perRow = 7;
constexpr float gap = 4.0f;
}

ShapeChoice::ShapeChoice (NebulaProcessor& p, int number)
    : first (p.parameter (id::lfo (number, "Shape"))), bank (p.parameter (id::lfo (number, "Bank"))),
      firstAttachment (first, [this] (float) { juce::NullCheckedInvocation::invoke (onChange); }),
      bankAttachment (bank, [this] (float) { juce::NullCheckedInvocation::invoke (onChange); })
{
}

LfoShape ShapeChoice::shape() const { return shapeOf (first.convertFrom0to1 (first.getValue()), bank.convertFrom0to1 (bank.getValue())); }

void ShapeChoice::choose (LfoShape wanted)
{
    if (wanted == shape())
        return;
    const auto place = placeOf (wanted);
    if (place.shape >= 0)
        firstAttachment.setValueAsCompleteGesture (static_cast<float> (place.shape));
    bankAttachment.setValueAsCompleteGesture (static_cast<float> (place.bank));
}

LfoShape ShapeChoice::inBank (int place) { return static_cast<LfoShape> ((place + firstLivingShape) % numLfoShapes); }

void ShapeChoice::step (int by)
{
    const int place = (static_cast<int> (shape()) - firstLivingShape + numLfoShapes) % numLfoShapes;
    choose (inBank ((place + by + numLfoShapes) % numLfoShapes));
}

juce::String ShapeChoice::hintOf (LfoShape s)
{
    const auto place = placeOf (s);
    return place.bank > 0 ? hintForChoice ("lfo1Bank", place.bank) : hintForChoice ("lfo1Shape", place.shape);
}

ShapeName::ShapeName (const ShapeChoice& c, int number) : PushButton ("SHAPE"), choice (c), lfo (number - 1)
{
    setComponentID (id::lfo (number, "Shape").getParamID());
    setHelpText (hintFor (getComponentID()));
}

void ShapeName::preview (std::optional<LfoShape> s)
{
    if (std::exchange (previewed, s) != s)
        repaint();
}

void ShapeName::setOpen (bool isOpen)
{
    if (std::exchange (open, isOpen) != isOpen)
        repaint();
}

void ShapeName::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
        showHostMenu (*this, choice.parameter());
    else
        PushButton::mouseDown (e);
}

void ShapeName::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    const auto area = getLocalBounds().toFloat();
    drawText (g, nameOf (previewed.value_or (choice.shape())).toUpperCase(), mediumFont (15.0f, 0.08f), highlighted || open ? colour::ink : link::colourOf (lfo), area);
    drawFocus (g, *this, area, 6.0f);
}

ShapeBank::ShapeBank (ShapeChoice& c, int number, bool isWide)
    : choice (c), lfo (number - 1), livingHeight (isWide ? 42.0f : 29.0f), rowHeight (isWide ? 44.0f : 30.0f)
{
    setTitle ("SHAPES");
    setComponentID (id::lfo (number, "Bank").getParamID());
    setHelpText (hintFor (getComponentID()));
}

juce::Rectangle<float> ShapeBank::cell (LfoShape s) const
{
    const auto width = static_cast<float> (getWidth());
    const int index = static_cast<int> (s);
    if (isLiving (s))
        return { static_cast<float> (index - firstLivingShape) * width / numLiving, 0.0f, width / numLiving - gap, livingHeight };
    return { static_cast<float> (index % perRow) * width / perRow, livingHeight + 3.0f + static_cast<float> (index / perRow) * rowHeight, width / perRow - gap, rowHeight - 3.0f };
}

std::optional<LfoShape> ShapeBank::shapeAt (juce::Point<float> p) const
{
    for (int i = 0; i < numLfoShapes; ++i)
        if (const auto s = static_cast<LfoShape> (i); cell (s).contains (p))
            return s;
    return {};
}

void ShapeBank::setHovered (std::optional<LfoShape> s)
{
    if (std::exchange (hovered, s) == s)
        return;
    setHelpText (s.has_value() ? ShapeChoice::hintOf (*s) : hintFor (getComponentID()));
    juce::NullCheckedInvocation::invoke (onHover, s);
    repaint();
}

void ShapeBank::mouseMove (const juce::MouseEvent& e) { setHovered (shapeAt (e.position)); }
void ShapeBank::mouseExit (const juce::MouseEvent&) { setHovered ({}); }

void ShapeBank::visibilityChanged()
{
    if (! isVisible())
        setHovered ({});
}

void ShapeBank::mouseDown (const juce::MouseEvent& e)
{
    const auto pressed = shapeAt (e.position);
    if (e.mods.isPopupMenu())
        showHostMenu (*this, choice.parameter());
    else if (pressed == choice.shape())
        juce::NullCheckedInvocation::invoke (onClose);
    else if (pressed.has_value())
        choice.choose (*pressed);
}

void ShapeBank::advance (float seconds)
{
    time += seconds;
    repaint (0, 0, getWidth(), juce::roundToInt (livingHeight) + 1);
}

void ShapeBank::paint (juce::Graphics& g)
{
    for (int i = 0; i < numLfoShapes; ++i)
    {
        LfoParams lfoShown { .shape = static_cast<LfoShape> (i), .wild = 0.7f };
        const auto area = cell (lfoShown.shape);
        if (! g.getClipBounds().toFloat().intersects (area))
            continue;
        const bool isChosen = lfoShown.shape == choice.shape(), isHovered = lfoShown.shape == hovered;
        if (isChosen || isHovered)
        {
            g.setColour (isChosen ? colour::accentFill : colour::field);
            g.fillRoundedRectangle (area, 6.0f);
            g.setColour (isChosen ? link::colourOf (lfo) : colour::line);
            g.drawRoundedRectangle (area.reduced (0.5f), 6.0f, 1.0f);
        }
        const bool moves = isLiving (lfoShown.shape);
        if (lfoShown.shape == LfoShape::leaps)
            lfoShown.smooth = 0.15f;
        const double span = ! moves ? 0.9999 : lfoShown.shape == LfoShape::chaos ? 2.2 : 1.6, start = moves ? 40.0 + 0.35 * time : 0.0;
        const auto room = area.reduced (moves ? 8.0f : 9.0f, moves ? 6.0f : 8.0f);
        juce::Path line;
        constexpr int points = 48;
        for (int p = 0; p <= points; ++p)
        {
            const float x = static_cast<float> (p) / points;
            const juce::Point at { room.getX() + x * room.getWidth(), room.getCentreY() - 0.5f * room.getHeight() * lfoValue (lfoShown, 0, start + span * x) };
            p == 0 ? line.startNewSubPath (at) : line.lineTo (at);
        }
        g.setColour (isChosen ? link::colourOf (lfo) : isHovered ? colour::ink : colour::muted);
        g.strokePath (line, juce::PathStrokeType { isChosen ? 2.0f : 1.6f, juce::PathStrokeType::curved });
    }
}

SettingBar::SettingBar (const juce::String& title, juce::RangedAudioParameter& p, Format f, bool isCentred)
    : ValueControl (title, p, std::move (f)), fromCentre (isCentred)
{
}

float SettingBar::dragged (juce::Point<float> distance) const { return distance.x / travel(); }
juce::Rectangle<float> SettingBar::numberArea() const { return getLocalBounds().toFloat().withWidth (left - 14.0f).withSizeKeepingCentre (left - 14.0f, 26.0f); }

void SettingBar::paint (juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat();
    if (isInUse())
        drawNumber (g, textFont (15.0f), juce::Justification::centredLeft);
    else
        drawText (g, getTitle(), textFont (15.0f, 0.06f), colour::ink, area, juce::Justification::centredLeft);
    const auto line = [&] (float from, float to, juce::Colour c)
    {
        g.setColour (c);
        g.fillRoundedRectangle (left + from * travel() - 0.5f * thickness, area.getCentreY() - 0.5f * thickness, (to - from) * travel() + thickness, thickness, 0.5f * thickness);
    };
    const float value = proportion(), start = fromCentre ? 0.5f : 0.0f, far = fromCentre ? 2.0f * std::abs (value - 0.5f) : value;
    line (0.0f, 1.0f, colour::ring);
    if (far > 0.004f)
        line (juce::jmin (start, value), juce::jmax (start, value), valueColour (far));
    if (fromCentre)
    {
        g.setColour (colour::strongLine);
        g.fillRect (left + 0.5f * travel() - 0.7f, area.getCentreY() - 6.0f, 1.4f, 12.0f);
    }
    drawFocus (g, *this, area.expanded (2.0f, 0.0f).reduced (0.0f, 2.0f), 4.0f);
}

} // namespace nebula::ui
