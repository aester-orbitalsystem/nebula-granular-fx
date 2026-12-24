#include "AlgorithmPanel.h"

#include "Formats.h"

namespace nebula::ui
{

AlgorithmPanel::AlgorithmPanel (NebulaProcessor& p, MenuLook& menuLook, const Reading& reading)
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
      blur ("BLUR", p.parameter (id::afterBlur), inPercent, panelKnob),
      picture (reading, { reach, wander, radius, glow, diffuse, bloom, tint, flow, swell, waves, expose })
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

void AlgorithmPanel::advance()
{
    const auto before = picture.shown();
    picture.advance (chosen(), synced);
    if (picture.shown() != before)
        repaint();
    else if (picture.shown() != Algorithm::off)
        repaint (AlgorithmPicture::areaOf (picture.shown()).expanded (Light::room).getSmallestIntegerContainer());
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

void AlgorithmPanel::paint (juce::Graphics& g)
{
    drawPanel (g, *this);
    if (chosen() == Algorithm::orbit)
    {
        drawBoxName (g, resonance);
        drawBoxName (g, play);
    }
    if (chosen() == Algorithm::off && picture.shown() == Algorithm::off)
        drawText (g, "The granulator plays alone", textFont (15.0f), colour::muted, getLocalBounds().toFloat());
    picture.draw (g);
}

} // namespace nebula::ui
