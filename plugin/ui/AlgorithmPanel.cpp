#include "AlgorithmPanel.h"

#include "Formats.h"

namespace nebula::ui
{

AlgorithmPanel::AlgorithmPanel (NebulaProcessor& p, MenuLook& menuLook)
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
      glow ("GLOW", p.parameter (id::haloGlow), inPercent, panelKnob),
      diffuse ("DIFFUSE", p.parameter (id::haloDiffuse), inPercent, panelKnob),
      bloom ("BLOOM", p.parameter (id::haloBloom), inMs, panelKnob),
      tint ("TINT", p.parameter (id::haloTint), inSignedPercent, centred (panelKnob)),
      flow ("FLOW", p.parameter (id::tideFlow), inMs, panelKnob),
      tideRate ("RATE", p.parameter (id::tideRate), inHz, panelKnob),
      swell ("SWELL", p.parameter (id::tideSwell), inPercent, panelKnob),
      waves ("WAVES", p.parameter (id::tideWaves), inWaves, panelKnob),
      expose ("EXPOSE", p.parameter (id::afterExpose), inPercent, panelKnob),
      afterRate ("RATE", p.parameter (id::afterRate), inHz, panelKnob),
      linger ("LINGER", p.parameter (id::afterLinger), inMs, panelKnob),
      blur ("BLUR", p.parameter (id::afterBlur), inPercent, panelKnob)
{
    setTitle ("ALGORITHM");
    reach.setSyncedParameter (p.parameter (id::driftReachNote));
    rate.setSyncedParameter (p.parameter (id::driftRateNote));
    orbitRate.setSyncedParameter (p.parameter (id::orbitRateNote));
    gap.setSyncedParameter (p.parameter (id::orbitGapNote));
    reach.setModTarget (ModTarget::reach);
    rate.setModTarget (ModTarget::driftRate);
    orbitRate.setModTarget (ModTarget::orbitRate);
    tideRate.setModTarget (ModTarget::tideRate);
    afterRate.setModTarget (ModTarget::imageRate);
    bloom.setModTarget (ModTarget::bloom);
    linger.setModTarget (ModTarget::linger);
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
    for (auto* knob : { &reach, &rate, &wander, &radius, &orbitRate, &gap, &glow, &diffuse, &bloom, &tint, &flow, &tideRate, &swell, &waves, &expose, &afterRate, &linger, &blur })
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
        repaint (picture().expanded (8.0f).getSmallestIntegerContainer());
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
        repaint (picture().expanded (8.0f).getSmallestIntegerContainer());
}

void AlgorithmPanel::resized()
{
    placeSideBox (*this, type, 0);
    placeSideBox (*this, resonance, 1);
    placeSideBox (*this, play, 2);
    placeSideBox (*this, reverse, 1);
    placeKnobs (*this, { &reach, &rate, &wander });
    placeKnobs (*this, { &radius, &orbitRate, &gap });
    placeKnobs (*this, { &glow, &diffuse, &bloom, &tint });
    placeKnobs (*this, { &flow, &tideRate, &swell, &waves });
    placeKnobs (*this, { &expose, &afterRate, &linger, &blur });
}

juce::Rectangle<float> AlgorithmPanel::picture() const
{
    return pictureArea (*this, chosen() == Algorithm::orbit || chosen() == Algorithm::drift);
}

void AlgorithmPanel::paint (juce::Graphics& g)
{
    drawPanel (g, *this);
    const auto area = picture();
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
    drawText (g, "The granulator plays alone", textFont (15.0f), colour::muted, getLocalBounds().toFloat());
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

} // namespace nebula::ui
