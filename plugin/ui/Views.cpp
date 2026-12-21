#include "Views.h"

namespace nebula::ui
{

namespace
{
juce::String inMs (float v)
{
    return v < 10.0f ? juce::String (v, 1) + " ms" : v < 999.5f ? juce::String (juce::roundToInt (v)) + " ms" : juce::String (v / 1000.0f, 2) + " s";
}
juce::String asOverlap (float v)
{
    return juce::String::fromUTF8 ("\xc3\x97 ") + (v < 9.95f ? juce::String (v, 1) : juce::String (juce::roundToInt (v)));
}
juce::String signedValue (float v) { return (v > 0.0f ? "+" : "") + juce::String (juce::roundToInt (v)); }
juce::String inSemitones (float v) { return signedValue (v) + " st"; }
juce::String inPercent (float v) { return juce::String (juce::roundToInt (v)) + " %"; }
juce::String inSignedPercent (float v) { return signedValue (v) + " %"; }
juce::String inHz (float v) { return juce::String (v, v < 9.995f ? 2 : 1) + " Hz"; }
juce::String inDegrees (float v) { return juce::String (juce::roundToInt (v)) + juce::String::fromUTF8 ("\xc2\xb0"); }

constexpr Knob::Style lfoKnob { .diameter = 104.0f, .stroke = 3.6f, .valueSize = 15.0f, .gap = 14.0f, .nameSize = 13.0f, .valueAlwaysVisible = true };

Knob::Style centred (Knob::Style s)
{
    s.fromCentre = true;
    return s;
}
}

Header::Header (NebulaProcessor& p) : sync ("SYNC", &p.parameter (id::sync)), processor (p)
{
    for (auto* button : std::initializer_list<PushButton*> { &sync, &main, &adv, &settings })
        addAndMakeVisible (button);
    sync.onHover = [this] (bool over)
    {
        if (! over)
            return showHint ({});
        const double tempo = processor.hostTempo();
        const auto bpm = juce::String (tempo > 0.0 ? tempo : 120.0, 2).trimCharactersAtEnd ("0").trimCharactersAtEnd (".");
        showHint (sync.getToggleState() ? "Following the host at " + bpm + " BPM" : juce::String { "Lock SIZE, DENSITY and POSITION to the tempo" });
    };
    main.onHover = [this] (bool over) { showHint (over ? "Essential controls" : ""); };
    adv.onHover = [this] (bool over) { showHint (over ? "Modulation" : ""); };
}

void Header::showHint (const juce::String& text)
{
    if (std::exchange (hint, text) != text)
        repaint();
}

void Header::resized()
{
    auto area = getLocalBounds().withTrimmedLeft (44).withTrimmedRight (38);
    const auto place = [&] (juce::Component& c, int width, int gap)
    {
        c.setBounds (area.removeFromRight (width).withSizeKeepingCentre (width, 44));
        area.removeFromRight (gap);
    };
    place (settings, 44, 37);
    place (adv, adv.bestWidth(), 8);
    place (main, main.bestWidth(), 37);
    place (sync, sync.bestWidth(), 0);
}

void Header::paint (juce::Graphics& g)
{
    const float middle = 0.5f * static_cast<float> (getHeight());
    const auto logo = juce::AffineTransform::scale (56.0f / 90.0f).translated (44.0f, middle - 23.0f * 56.0f / 90.0f);
    g.setColour (colour::ink);
    g.strokePath (juce::Drawable::parseSVGPath ("M27 40 C12 47 0 45 5 35 C12 21 47 3 72 2 C89 2 88 11 70 22"), juce::PathStrokeType { 2.0f }, logo);
    g.fillPath (juce::Drawable::parseSVGPath ("M46 9 C46.6 17.5 47.6 19.6 57 21 C47.6 22 46.4 24.4 44.5 37 C43.9 24.6 42.6 22.6 33 22.6 C42.2 20.8 44 18.4 46 9Z"), logo);

    const auto left = juce::Justification::centredLeft;
    const auto brand = textFont (17.0f, 0.06f);
    drawText (g, "ORBITAL", brand, colour::ink, { 110.0f, middle - 20.0f, 100.0f, 20.0f }, left);
    drawText (g, "SYSTEM", brand, colour::ink, { 110.0f, middle, 100.0f, 20.0f }, left);
    drawText (g, "Nebula", titleFont (36.0f), colour::ink, { 259.0f, middle - 28.0f, 180.0f, 34.0f }, left);
    drawText (g, "GRANULAR FX", textFont (12.0f, 0.26f), colour::ink, { 260.0f, middle + 9.0f, 180.0f, 15.0f }, left);

    g.setColour (colour::strongLine);
    g.fillRect (226.0f, middle - 23.0f, 1.0f, 46.0f);
    for (const int x : { settings.getX() - 19, main.getX() - 19 })
        g.fillRect (static_cast<float> (x), middle - 16.0f, 1.0f, 32.0f);

    drawText (g, hint, textFont (13.0f), colour::muted, getLocalBounds().toFloat().withRight (static_cast<float> (sync.getX()) - 16.0f).withLeft (440.0f),
              juce::Justification::centredRight);
}

MainView::MainView (NebulaProcessor& p) : freeze (p.parameter (id::freeze)), mix (p.parameter (id::mix))
{
    const auto add = [&] (const char* name, const juce::ParameterID& parameter, ValueControl::Format format)
    {
        auto* knob = knobs.add (new Knob (name, p.parameter (parameter), std::move (format), {}));
        addAndMakeVisible (knob);
        return knob;
    };
    add ("SIZE", id::size, inMs)->setSyncedParameter (p.parameter (id::sizeNote));
    add ("DENSITY", id::density, asOverlap)->setSyncedParameter (p.parameter (id::densityNote));
    add ("POSITION", id::position, inMs)->setSyncedParameter (p.parameter (id::positionNote));
    add ("PITCH", id::pitch, inSemitones);
    add ("TEXTURE", id::texture, inPercent);
    addAndMakeVisible (freeze);
    addAndMakeVisible (mix);
    mix.onChange = [this] { repaint (1198, 600, 110, 84); };
}

void MainView::setSynced (bool synced)
{
    for (auto* knob : knobs)
        knob->setSynced (synced);
}

void MainView::resized()
{
    // Names are wider than some rings, so each knob gets more room than its ring.
    constexpr int width = 140;
    for (int i = 0; i < knobs.size(); ++i)
        knobs[i]->setBounds (juce::roundToInt (236.0f + 242.5f * static_cast<float> (i)) - width / 2, 432, width, knobs[i]->height());
    freeze.setBounds (150, 618, 150, 48);
    mix.setBounds (312, 630, 886, 24);
}

void MainView::paint (juce::Graphics& g)
{
    drawText (g, mix.isInUse() ? mix.text() : juce::String { "MIX" }, textFont (16.0f, 0.09f), colour::ink, { 1198.0f, 618.0f, 92.0f, 48.0f },
              juce::Justification::centredRight);
}

LfoPanel::LfoPanel (NebulaProcessor& p, int number, juce::LookAndFeel& menuLook)
    : target ("TARGET", p.parameter (id::lfo (number, "Target")), menuLook),
      shape ("SHAPE", p.parameter (id::lfo (number, "Shape")), menuLook),
      rate ("RATE", p.parameter (id::lfo (number, "Rate")), inHz, lfoKnob),
      depth ("DEPTH", p.parameter (id::lfo (number, "Depth")), inSignedPercent, centred (lfoKnob)),
      phase ("PHASE", p.parameter (id::lfo (number, "Phase")), inDegrees, lfoKnob)
{
    setTitle ("LFO " + juce::String (number));
    rate.setSyncedParameter (p.parameter (id::lfo (number, "RateNote")));
    for (auto* c : std::initializer_list<juce::Component*> { &target, &shape, &rate, &depth, &phase })
        addAndMakeVisible (c);
    target.onChange = shape.onChange = depth.onChange = phase.onChange = [this] { repaint(); };
}

void LfoPanel::setSynced (bool synced) { rate.setSynced (synced); }

void LfoPanel::resized()
{
    auto area = getLocalBounds().reduced (28, 24);
    auto knobs = area.removeFromBottom (rate.height());
    const int third = knobs.getWidth() / 3;
    for (auto* knob : { &rate, &depth, &phase })
        knob->setBounds (knobs.removeFromLeft (third));
    area.removeFromBottom (34);
    auto boxes = area.removeFromBottom (36);
    target.setBounds (boxes.removeFromLeft ((boxes.getWidth() - 20) / 2));
    shape.setBounds (boxes.withTrimmedLeft (20));
}

void LfoPanel::paint (juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat();
    g.setColour (colour::panel);
    g.fillRoundedRectangle (area, 10.0f);
    g.setColour (colour::line);
    g.drawRoundedRectangle (area.reduced (0.5f), 10.0f, 1.0f);
    drawText (g, getTitle(), mediumFont (16.0f, 0.16f), colour::ink, { 28.0f, 22.0f, 200.0f, 22.0f }, juce::Justification::centredLeft);

    for (const auto* box : { &target, &shape })
        drawText (g, box->getTitle(), textFont (12.0f, 0.1f), colour::muted, box->getBounds().toFloat().translated (0.0f, -24.0f).withHeight (18.0f),
                  juce::Justification::centredLeft);
    drawCurve (g, area.reduced (28.0f, 0.0f).withTop (64.0f).withBottom (static_cast<float> (target.getY()) - 48.0f));
}

// Two cycles, as the engine computes them. Off is dimmed, because nothing moves.
void LfoPanel::drawCurve (juce::Graphics& g, juce::Rectangle<float> area) const
{
    g.setColour (colour::line);
    g.fillRect (area.withSizeKeepingCentre (area.getWidth(), 1.0f));

    const auto shapeNow = static_cast<LfoShape> (juce::roundToInt (shape.value()));
    const float depthNow = 2.0f * depth.proportion() - 1.0f;
    juce::Path curve;
    const int points = juce::roundToInt (area.getWidth());
    for (int i = 0; i <= points; ++i)
    {
        const float x = static_cast<float> (i) / static_cast<float> (points);
        const float y = area.getCentreY() - 0.48f * area.getHeight() * depthNow * lfoValue (shapeNow, 2.0 * x + phase.proportion());
        if (i == 0)
            curve.startNewSubPath (area.getX(), y);
        else
            curve.lineTo (area.getX() + x * area.getWidth(), y);
    }
    g.setColour (colour::accent.withAlpha (juce::roundToInt (target.value()) == static_cast<int> (ModTarget::off) ? 0.3f : 1.0f));
    g.strokePath (curve, juce::PathStrokeType { 2.0f, juce::PathStrokeType::curved });
}

AdvView::AdvView (NebulaProcessor& p, juce::LookAndFeel& menuLook) : first (p, 1, menuLook), second (p, 2, menuLook)
{
    addAndMakeVisible (first);
    addAndMakeVisible (second);
}

void AdvView::setSynced (bool synced)
{
    first.setSynced (synced);
    second.setSynced (synced);
}

void AdvView::resized()
{
    auto area = getLocalBounds().withTrimmedLeft (36).withTrimmedRight (36).withTrimmedTop (92).withTrimmedBottom (30);
    first.setBounds (area.removeFromLeft ((area.getWidth() - 14) / 2));
    second.setBounds (area.withTrimmedLeft (14));
}

} // namespace nebula::ui
