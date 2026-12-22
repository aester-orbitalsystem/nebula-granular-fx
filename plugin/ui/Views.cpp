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
juce::String inWaves (float v) { return juce::String (v, 1); }

constexpr Knob::Style panelKnob { .diameter = 104.0f, .valueSize = 17.0f, .gap = 14.0f, .nameSize = 15.0f, .valueAlwaysVisible = true };
// For four in a row.
constexpr Knob::Style smallKnob { .diameter = 82.0f, .valueSize = 15.0f, .gap = 14.0f, .nameSize = 14.0f, .valueAlwaysVisible = true };

Knob::Style centred (Knob::Style s)
{
    s.fromCentre = true;
    return s;
}

// The panels in ADV share one layout: a title, a picture, a row of boxes and a row of knobs.
void layOutPanel (juce::Rectangle<int> panel, std::initializer_list<juce::Component*> boxes, std::initializer_list<Knob*> knobs)
{
    auto area = panel.reduced (28, 24);
    auto row = area.removeFromBottom ((*knobs.begin())->height());
    const int width = row.getWidth() / static_cast<int> (knobs.size());
    for (auto* knob : knobs)
        knob->setBounds (row.removeFromLeft (width));
    area.removeFromBottom (26);
    auto boxRow = area.removeFromBottom (36);
    const int count = static_cast<int> (boxes.size());
    const int gap = count > 2 ? 12 : 20;
    const int boxWidth = (boxRow.getWidth() - (count - 1) * gap) / count;
    for (auto* box : boxes)
    {
        box->setBounds (boxRow.removeFromLeft (boxWidth));
        boxRow.removeFromLeft (gap);
    }
}

void drawPanel (juce::Graphics& g, const juce::Component& panel)
{
    const auto area = panel.getLocalBounds().toFloat();
    g.setColour (colour::panel);
    g.fillRoundedRectangle (area, 10.0f);
    g.setColour (colour::line);
    g.drawRoundedRectangle (area.reduced (0.5f), 10.0f, 1.0f);
    drawText (g, panel.getTitle(), mediumFont (16.0f, 0.16f), colour::ink, { 28.0f, 22.0f, 200.0f, 22.0f }, juce::Justification::centredLeft);
}

void drawBoxName (juce::Graphics& g, const juce::Component& box)
{
    drawText (g, box.getTitle(), textFont (15.0f, 0.1f), colour::muted, box.getBounds().toFloat().translated (0.0f, -26.0f).withHeight (20.0f),
              juce::Justification::centredLeft);
}

juce::Rectangle<float> pictureArea (const juce::Component& panel, const juce::Component& box)
{
    return panel.getLocalBounds().toFloat().reduced (28.0f, 0.0f).withTop (60.0f).withBottom (static_cast<float> (box.getY()) - 40.0f);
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
    adv.onHover = [this] (bool over) { showHint (over ? "Algorithm and modulation" : ""); };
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

    drawText (g, hint, textFont (15.0f), colour::muted, getLocalBounds().toFloat().withRight (static_cast<float> (sync.getX()) - 16.0f).withLeft (440.0f),
              juce::Justification::centredRight);
}

MainView::MainView (NebulaProcessor& p) : freeze (p.parameter (id::freeze)), mix (p.parameter (id::mix))
{
    const auto add = [&] (const char* name, const juce::ParameterID& parameter, ValueControl::Format format, ModTarget target = ModTarget::off)
    {
        auto* knob = knobs.add (new Knob (name, p.parameter (parameter), std::move (format), {}));
        knob->setModTarget (target);
        addAndMakeVisible (knob);
        return knob;
    };
    add ("SIZE", id::size, inMs, ModTarget::size)->setSyncedParameter (p.parameter (id::sizeNote));
    add ("DENSITY", id::density, asOverlap, ModTarget::density)->setSyncedParameter (p.parameter (id::densityNote));
    add ("POSITION", id::position, inMs, ModTarget::position)->setSyncedParameter (p.parameter (id::positionNote));
    add ("PITCH", id::pitch, inSemitones);
    add ("TEXTURE", id::texture, inPercent, ModTarget::texture);
    mix.setModTarget (ModTarget::mix);
    addAndMakeVisible (freeze);
    addAndMakeVisible (mix);
    mix.onChange = [this] { repaint (1198, 600, 110, 84); };
}

void MainView::setSynced (bool synced)
{
    for (auto* knob : knobs)
        knob->setSynced (synced);
}

void MainView::showModulation (const Modulation& modulation, const MovedTargets& moved)
{
    for (auto* knob : knobs)
        knob->showModulation (modulation, moved);
    mix.showModulation (modulation, moved);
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
      rate ("RATE", p.parameter (id::lfo (number, "Rate")), inHz, panelKnob),
      depth ("DEPTH", p.parameter (id::lfo (number, "Depth")), inSignedPercent, centred (panelKnob)),
      phase ("PHASE", p.parameter (id::lfo (number, "Phase")), inDegrees, panelKnob)
{
    setTitle ("LFO " + juce::String (number));
    rate.setSyncedParameter (p.parameter (id::lfo (number, "RateNote")));
    for (auto* c : std::initializer_list<juce::Component*> { &target, &shape, &rate, &depth, &phase })
        addAndMakeVisible (c);
    target.onChange = shape.onChange = depth.onChange = phase.onChange = [this] { repaint(); };
}

void LfoPanel::setSynced (bool synced) { rate.setSynced (synced); }

void LfoPanel::resized() { layOutPanel (getLocalBounds(), { &target, &shape }, { &rate, &depth, &phase }); }

void LfoPanel::paint (juce::Graphics& g)
{
    drawPanel (g, *this);
    drawBoxName (g, target);
    drawBoxName (g, shape);
    drawCurve (g, pictureArea (*this, target));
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

GrainPanel::GrainPanel (NebulaProcessor& p, juce::LookAndFeel& menuLook)
    : shape ("SHAPE", p.parameter (id::shape), inSignedPercent, centred (panelKnob)),
      reverse ("REVERSE", p.parameter (id::reverse), inPercent, panelKnob),
      memory ("MEMORY", p.parameter (id::memory), inPercent, panelKnob),
      stretch ("STRETCH", p.parameter (id::stretch), inPercent, panelKnob),
      stretchTime ("RETURN", p.parameter (id::stretchTime), inMs, panelKnob),
      freeze ("FREEZE", p.parameter (id::freezeMode), menuLook)
{
    setTitle ("GRAIN");
    shape.setModTarget (ModTarget::shape);
    reverse.setModTarget (ModTarget::reverse);
    memory.setModTarget (ModTarget::memory);
    stretch.setModTarget (ModTarget::stretch);
    stretchTime.setSyncedParameter (p.parameter (id::stretchTimeNote));
    for (auto* knob : { &shape, &reverse, &memory, &stretch, &stretchTime })
        addAndMakeVisible (knob);
    addAndMakeVisible (freeze);
    shape.onChange = [this] { repaint(); };
}

void GrainPanel::showModulation (const Modulation& modulation, const MovedTargets& moved)
{
    for (auto* knob : { &shape, &reverse, &memory, &stretch })
        knob->showModulation (modulation, moved);
}

void GrainPanel::resized()
{
    auto row = getLocalBounds().withTrimmedLeft (300).withTrimmedRight (28).withSizeKeepingCentre (getWidth() - 328, shape.height());
    row.setX (300);
    freeze.setBounds (row.removeFromRight (150).withHeight (36).withY (getHeight() / 2 - 8));
    row.removeFromRight (16);
    const int width = row.getWidth() / 5;
    for (auto* knob : { &shape, &reverse, &memory, &stretch, &stretchTime })
        knob->setBounds (row.removeFromLeft (width));
}

// The picture is the window of a 120 ms grain.
void GrainPanel::paint (juce::Graphics& g)
{
    drawPanel (g, *this);
    drawBoxName (g, freeze);
    const juce::Rectangle<float> area { 28.0f, 62.0f, 240.0f, static_cast<float> (getHeight()) - 90.0f };
    g.setColour (colour::line);
    g.fillRect (area.withTop (area.getBottom() - 1.0f));
    Grain grain;
    grain.peak = windowPeak (2.0f * shape.proportion() - 1.0f, 120.0);
    juce::Path window;
    window.startNewSubPath (area.getBottomLeft());
    for (int i = 1; i <= 240; ++i)
        window.lineTo (area.getX() + static_cast<float> (i), area.getBottom() - area.getHeight() * grain.window (i / 240.0));
    g.setColour (colour::accent);
    g.strokePath (window, juce::PathStrokeType { 2.0f, juce::PathStrokeType::curved });
}

AlgorithmPanel::AlgorithmPanel (NebulaProcessor& p, juce::LookAndFeel& menuLook)
    : type ("TYPE", p.parameter (id::algorithm), menuLook),
      reverse ("REVERSE", p.parameter (id::driftReverse)),
      reach ("REACH", p.parameter (id::driftReach), inMs, panelKnob),
      rate ("RATE", p.parameter (id::driftRate), inHz, panelKnob),
      wander ("WANDER", p.parameter (id::driftWander), inPercent, panelKnob),
      resonance ("RESONANCE", p.parameter (id::orbitResonance), menuLook),
      play ("PLAY", p.parameter (id::orbitPlay), menuLook),
      radius ("RADIUS", p.parameter (id::orbitRadius), inPercent, panelKnob),
      orbitRate ("RATE", p.parameter (id::orbitRate), inHz, panelKnob),
      gap ("GAP", p.parameter (id::orbitGap), inMs, panelKnob),
      glow ("GLOW", p.parameter (id::haloGlow), inPercent, smallKnob),
      diffuse ("DIFFUSE", p.parameter (id::haloDiffuse), inPercent, smallKnob),
      bloom ("BLOOM", p.parameter (id::haloBloom), inMs, smallKnob),
      tint ("TINT", p.parameter (id::haloTint), inSignedPercent, centred (smallKnob)),
      flow ("FLOW", p.parameter (id::tideFlow), inMs, smallKnob),
      tideRate ("RATE", p.parameter (id::tideRate), inHz, smallKnob),
      swell ("SWELL", p.parameter (id::tideSwell), inPercent, smallKnob),
      waves ("WAVES", p.parameter (id::tideWaves), inWaves, smallKnob),
      expose ("EXPOSE", p.parameter (id::afterExpose), inPercent, smallKnob),
      afterRate ("RATE", p.parameter (id::afterRate), inHz, smallKnob),
      linger ("LINGER", p.parameter (id::afterLinger), inMs, smallKnob),
      blur ("BLUR", p.parameter (id::afterBlur), inPercent, smallKnob)
{
    setTitle ("ALGORITHM");
    reach.setSyncedParameter (p.parameter (id::driftReachNote));
    rate.setSyncedParameter (p.parameter (id::driftRateNote));
    orbitRate.setSyncedParameter (p.parameter (id::orbitRateNote));
    gap.setSyncedParameter (p.parameter (id::orbitGapNote));
    reach.setModTarget (ModTarget::reach);
    wander.setModTarget (ModTarget::wander);
    radius.setModTarget (ModTarget::radius);
    gap.setModTarget (ModTarget::gap);
    bloom.setSyncedParameter (p.parameter (id::haloBloomNote));
    glow.setModTarget (ModTarget::glow);
    diffuse.setModTarget (ModTarget::diffuse);
    tint.setModTarget (ModTarget::tint);
    flow.setSyncedParameter (p.parameter (id::tideFlowNote));
    tideRate.setSyncedParameter (p.parameter (id::tideRateNote));
    flow.setModTarget (ModTarget::flow);
    swell.setModTarget (ModTarget::swell);
    waves.setModTarget (ModTarget::waves);
    afterRate.setSyncedParameter (p.parameter (id::afterRateNote));
    linger.setSyncedParameter (p.parameter (id::afterLingerNote));
    expose.setModTarget (ModTarget::expose);
    blur.setModTarget (ModTarget::blur);
    addAndMakeVisible (type);
    for (auto* c : std::initializer_list<juce::Component*> { &reverse, &reach, &rate, &wander, &resonance, &play, &radius, &orbitRate, &gap, &glow, &diffuse, &bloom, &tint, &flow, &tideRate, &swell, &waves, &expose, &afterRate, &linger, &blur })
        addChildComponent (c);
    wander.onChange = reach.onChange = radius.onChange = glow.onChange = diffuse.onChange = tint.onChange = flow.onChange = swell.onChange = waves.onChange = expose.onChange = blur.onChange = [this] { repaint(); };
    type.onChange = [this]
    {
        for (auto* c : std::initializer_list<juce::Component*> { &reverse, &reach, &rate, &wander })
            c->setVisible (chosen() == Algorithm::drift);
        for (auto* c : std::initializer_list<juce::Component*> { &resonance, &play, &radius, &orbitRate, &gap })
            c->setVisible (chosen() == Algorithm::orbit);
        for (auto* knob : { &glow, &diffuse, &bloom, &tint })
            knob->setVisible (chosen() == Algorithm::halo);
        for (auto* knob : { &flow, &tideRate, &swell, &waves })
            knob->setVisible (chosen() == Algorithm::tide);
        for (auto* knob : { &expose, &afterRate, &linger, &blur })
            knob->setVisible (chosen() == Algorithm::afterimage);
        resized();
        repaint();
    };
    type.onChange();
    setSynced (false);
}

void AlgorithmPanel::setSynced (bool shouldBeSynced)
{
    synced = shouldBeSynced;
    for (auto* knob : { &reach, &rate, &orbitRate, &gap, &bloom, &flow, &tideRate, &afterRate, &linger })
        knob->setSynced (synced);
    // PLAY is about the lines of the grid, so it does nothing in FREE.
    play.setEnabled (synced);
    play.setAlpha (synced ? 1.0f : 0.35f);
    repaint();
}

void AlgorithmPanel::showModulation (const Modulation& modulation, const MovedTargets& moved)
{
    for (auto* knob : { &reach, &wander, &radius, &gap, &glow, &diffuse, &tint, &flow, &swell, &waves, &expose, &blur })
        knob->showModulation (modulation, moved);
}

void AlgorithmPanel::showSatellites (const orbit::Places& places)
{
    const auto same = [] (const orbit::Place& a, const orbit::Place& b) {
        return std::abs (a.pan - b.pan) < 0.002f && std::abs (a.distance - b.distance) < 0.002f;
    };
    if (std::equal (places.begin(), places.end(), satellites.begin(), same))
        return;
    satellites = places;
    if (chosen() == Algorithm::orbit)
        repaint (pictureArea (*this, type).expanded (8.0f).getSmallestIntegerContainer());
}

void AlgorithmPanel::showImages (const afterimage::Pictures& pictures)
{
    const auto same = [] (const auto& a, const auto& b) {
        return std::abs (a.level - b.level) < 0.004f && std::abs (a.pan - b.pan) < 0.004f && std::abs (a.blur - b.blur) < 0.004f;
    };
    if (std::equal (pictures.begin(), pictures.end(), images.begin(), same))
        return;
    images = pictures;
    if (chosen() == Algorithm::afterimage)
        repaint (pictureArea (*this, type).expanded (8.0f).getSmallestIntegerContainer());
}

void AlgorithmPanel::resized()
{
    if (chosen() == Algorithm::orbit)
        layOutPanel (getLocalBounds(), { &type, &resonance, &play }, { &radius, &orbitRate, &gap });
    else if (chosen() == Algorithm::halo)
        layOutPanel (getLocalBounds(), { &type }, { &glow, &diffuse, &bloom, &tint });
    else if (chosen() == Algorithm::tide)
        layOutPanel (getLocalBounds(), { &type }, { &flow, &tideRate, &swell, &waves });
    else if (chosen() == Algorithm::afterimage)
        layOutPanel (getLocalBounds(), { &type }, { &expose, &afterRate, &linger, &blur });
    else
        layOutPanel (getLocalBounds(), { &type, &reverse }, { &reach, &rate, &wander });
}

void AlgorithmPanel::paint (juce::Graphics& g)
{
    drawPanel (g, *this);
    drawBoxName (g, type);
    const auto area = pictureArea (*this, type);
    switch (chosen())
    {
        case Algorithm::drift: return drawCurrents (g, area);
        case Algorithm::orbit:
            drawBoxName (g, resonance);
            drawBoxName (g, play);
            return drawOrbits (g, area);
        case Algorithm::halo: return drawHalo (g, area);
        case Algorithm::tide: return drawWaves (g, area);
        case Algorithm::afterimage: return drawImages (g, area);
        case Algorithm::off: break;
    }
    drawText (g, "The granulator plays alone", textFont (15.0f), colour::muted, area);
}

// The three orbits from above, with the listener below the middle, and where the satellites are now.
void AlgorithmPanel::drawOrbits (juce::Graphics& g, juce::Rectangle<float> area) const
{
    const auto at = [&] (const orbit::Place& place) {
        return juce::Point { area.getCentreX() + 0.5f * area.getWidth() * place.pan, area.getBottom() - area.getHeight() * place.distance };
    };
    g.setColour (colour::strongLine);
    for (int i = 0; i < orbit::numSatellites; ++i)
    {
        const float size = radius.proportion() * orbit::sizeOf (i);
        g.drawEllipse (juce::Rectangle { at ({ -size, size }), at ({ size, 0.0f }) }, 1.2f);
    }
    // Before any sound has been processed, they wait where they start.
    const bool waiting = std::all_of (satellites.begin(), satellites.end(), [] (const auto& s) { return juce::exactlyEqual (s.pan, 0.0f) && juce::exactlyEqual (s.distance, 0.0f); });
    for (int i = 0; i < orbit::numSatellites; ++i)
    {
        const auto place = waiting ? orbit::placeAt (i, 0.0, Resonance::oneTwoFour, radius.proportion()) : satellites[static_cast<std::size_t> (i)];
        const float diameter = 13.0f - 6.0f * place.distance;
        g.setColour (colour::accent.withAlpha (1.0f - 0.5f * place.distance));
        g.fillEllipse (juce::Rectangle<float> { diameter, diameter }.withCentre (at (place)));
    }
}

// A note and its overtones. The lines are the grains, and the light around them is the halo.
void AlgorithmPanel::drawHalo (juce::Graphics& g, juce::Rectangle<float> area) const
{
    g.setColour (colour::line);
    g.fillRect (area.withTop (area.getBottom() - 1.0f));

    const float angle = 0.5f * juce::MathConstants<float>::pi * glow.proportion();
    const float tilt = 2.0f * tint.proportion() - 1.0f;
    const float side = area.getWidth() * (0.02f + 0.13f * diffuse.proportion());
    constexpr int partials = 5;
    for (int i = 0; i < partials; ++i)
    {
        const float along = static_cast<float> (i) / (partials - 1);
        const float x = area.getX() + area.getWidth() * (0.12f + 0.76f * along);
        const float line = area.getHeight() * (0.95f - 0.5f * along);
        const float light = juce::jlimit (0.0f, area.getHeight(), line * (1.0f + 0.7f * tilt * (2.0f * along - 1.0f)));
        juce::Path halo;
        halo.startNewSubPath (x - side, area.getBottom());
        halo.cubicTo (x - 0.4f * side, area.getBottom(), x - 0.4f * side, area.getBottom() - light, x, area.getBottom() - light);
        halo.cubicTo (x + 0.4f * side, area.getBottom() - light, x + 0.4f * side, area.getBottom(), x + side, area.getBottom());
        g.setColour (colour::accent.withAlpha (0.6f * std::sin (angle)));
        g.fillPath (halo);
        g.setColour (colour::ink.withAlpha (std::cos (angle)));
        g.fillRect (juce::Rectangle<float> { x - 0.8f, area.getBottom() - line, 1.6f, line });
    }
}

// One chord, from its lows at the bottom to its highs at the top. A region that the wave holds back lies
// further to the right, and one that rises is thicker.
void AlgorithmPanel::drawWaves (juce::Graphics& g, juce::Rectangle<float> area) const
{
    g.setColour (colour::line);
    g.fillRect (area.withWidth (1.0f));

    constexpr int regions = 13;
    const float across = waves.parameter().convertFrom0to1 (waves.proportion());
    const float length = 0.34f * area.getWidth();
    for (int i = 0; i < regions; ++i)
    {
        const float place = static_cast<float> (i) / (regions - 1);
        const float crest = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * across * place);
        const float x = area.getX() + 6.0f + (area.getWidth() - length - 6.0f) * flow.proportion() * crest;
        const float rise = swell.proportion() * (2.0f * crest - 1.0f);
        const float thickness = 3.0f + 2.0f * rise;
        const float y = area.getBottom() - thickness - (area.getHeight() - 6.0f) * place;
        g.setColour (colour::accent.withAlpha (0.65f + 0.35f * rise));
        g.fillRoundedRectangle (x, y, length, thickness, 0.5f * thickness);
    }
}

// Each image at its place between left and right: a tall line when it is new, then lower, wider and fainter.
void AlgorithmPanel::drawImages (juce::Graphics& g, juce::Rectangle<float> area) const
{
    g.setColour (colour::line);
    g.fillRect (area.withTop (area.getBottom() - 1.0f));

    // Before any sound has been processed, it shows what to expect.
    auto shown = images;
    if (std::none_of (shown.begin(), shown.end(), [] (const auto& i) { return i.level > 0.0f; }))
        for (std::size_t i = 0; i < shown.size(); ++i)
        {
            const float age = static_cast<float> (i) / static_cast<float> (shown.size());
            const float turns = 0.618034f * static_cast<float> (i) + 0.55f;
            shown[i] = { 1.7f * (turns - std::floor (turns)) - 0.85f, std::exp (-3.0f * age), age * blur.proportion() };
        }

    const float strength = std::sqrt (expose.proportion());
    for (const auto& image : shown)
    {
        if (image.level <= 0.0f)
            continue;
        // 40 dB from top to bottom.
        const float height = juce::jlimit (0.0f, 1.0f, 1.0f + std::log10 (image.level) / 2.0f);
        const float x = area.getCentreX() + 0.5f * area.getWidth() * image.pan;
        const float wide = 3.0f + 34.0f * image.blur, tall = juce::jmax (3.0f, height * (area.getHeight() - 4.0f));
        // A few layers make a soft edge.
        constexpr int layers = 5;
        for (int i = 0; i < layers; ++i)
        {
            const float part = static_cast<float> (i + 1) / layers;
            const float width = 2.0f + (wide - 2.0f) * part;
            g.setColour (colour::accent.withAlpha (strength * (0.25f + 0.75f * height) * (1.0f - 0.6f * image.blur) / layers * 1.6f));
            g.fillRoundedRectangle (x - 0.5f * width, area.getBottom() - tall, width, tall, 0.5f * width);
        }
    }
}

// Where the four currents read, over two cycles. The line at the top is POSITION, and lower is further back.
void AlgorithmPanel::drawCurrents (juce::Graphics& g, juce::Rectangle<float> area) const
{
    g.setColour (colour::line);
    g.fillRect (area.withHeight (1.0f));

    const float height = reach.proportion() * area.getHeight();
    const float spread = wander.proportion();
    const int points = juce::roundToInt (area.getWidth());
    for (int current = 0; current < drift::numCurrents; ++current)
    {
        juce::Path path;
        for (int i = 0; i <= points; ++i)
        {
            const float x = static_cast<float> (i) / static_cast<float> (points);
            const juce::Point at { area.getX() + x * area.getWidth(),
                                   area.getY() + height * static_cast<float> (drift::currentAt (current, 2.0 * x, spread, synced).place) };
            i == 0 ? path.startNewSubPath (at) : path.lineTo (at);
        }
        g.setColour (colour::accent.withAlpha (1.0f - 0.2f * static_cast<float> (current)));
        g.strokePath (path, juce::PathStrokeType { 2.0f, juce::PathStrokeType::curved });
    }
}

AdvView::AdvView (NebulaProcessor& p, juce::LookAndFeel& menuLook) : grain (p, menuLook), algorithm (p, menuLook), first (p, 1, menuLook), second (p, 2, menuLook)
{
    addAndMakeVisible (grain);
    addAndMakeVisible (algorithm);
    addAndMakeVisible (first);
    addAndMakeVisible (second);
}

void AdvView::setSynced (bool synced)
{
    grain.setSynced (synced);
    algorithm.setSynced (synced);
    first.setSynced (synced);
    second.setSynced (synced);
}

void AdvView::resized()
{
    constexpr int gap = 14;
    auto area = getLocalBounds().withTrimmedLeft (36).withTrimmedRight (36).withTrimmedTop (92).withTrimmedBottom (30);
    grain.setBounds (area.removeFromTop (180));
    area.removeFromTop (gap);
    const int width = (area.getWidth() - 2 * gap) / 3;
    algorithm.setBounds (area.removeFromLeft (width));
    second.setBounds (area.removeFromRight (width));
    first.setBounds (area.reduced (gap, 0));
}

} // namespace nebula::ui
