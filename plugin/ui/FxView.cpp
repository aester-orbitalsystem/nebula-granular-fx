#include "FxView.h"

#include "Formats.h"

namespace nebula::ui
{

namespace
{
constexpr float offPicture = 0.6f;   // how visible the picture of an effect is while it is off
const juce::Rectangle<float> smallPicture { 28.0f, 68.0f, 244.0f, 90.0f }, spectralPicture { 170.0f, 22.0f, 430.0f, 128.0f };

bool moves (float& shown, float now, float least)
{
    if (std::abs (now - shown) < least)
        return false;
    shown = now;
    return true;
}
}

Effect::Effect (juce::Component& panel, const juce::String& name, juce::RangedAudioParameter& on, std::vector<Knob*> all, bool isTitle)
    : button (name, on, isTitle), knobs (std::move (all))
{
    panel.addAndMakeVisible (button);
    for (auto* knob : knobs)
        panel.addAndMakeVisible (knob);
    button.onStateChange = [this]
    {
        for (auto* knob : knobs)
            knob->setAsleep (! isOn());
        juce::NullCheckedInvocation::invoke (onChange);
    };
    button.onStateChange();
}

void Effect::setSynced (bool synced)
{
    for (auto* knob : knobs)
        knob->setSynced (synced);
}

void Effect::showModulation (const Modulation& modulation, const MovedTargets& moved)
{
    for (auto* knob : knobs)
        knob->showModulation (modulation, moved);
}

void Effect::placeKnobs (float left, float cell)
{
    for (auto* knob : knobs)
    {
        knob->setBounds (juce::Rectangle<float> { left - 4.0f, 200.0f - link::room, cell + 8.0f, static_cast<float> (knob->height()) }.toNearestInt());
        left += cell;
    }
}

SpectralPanel::SpectralPanel (NebulaProcessor& p, MenuLook& menuLook)
    : size ("FFT", p.parameter (id::siftSize), menuLook),
      siftAmount ("AMOUNT", p.parameter (id::siftAmount), inPercent, panelKnob),
      siftTilt ("TILT", p.parameter (id::siftTilt), inSignedPercent, centred (panelKnob)),
      smearAmount ("AMOUNT", p.parameter (id::smearAmount), inPercent, panelKnob),
      smearLength ("LENGTH", p.parameter (id::smearLength), inMs, panelKnob),
      sift (*this, "SIFT", p.parameter (id::siftOn), { &siftAmount, &siftTilt }, false),
      smear (*this, "SMEAR", p.parameter (id::smearOn), { &smearAmount, &smearLength }, false)
{
    setTitle ("SPECTRAL");
    smearLength.setSyncedParameter (p.parameter (id::smearLengthNote));
    siftAmount.setModTarget (ModTarget::siftAmount);
    siftTilt.setModTarget (ModTarget::siftTilt);
    smearAmount.setModTarget (ModTarget::smearAmount);
    smearLength.setModTarget (ModTarget::smearLength);
    addAndMakeVisible (size);
    sift.onChange = [this] { size.setAlpha (sift.isOn() ? 1.0f : link::asleep); };
    sift.onChange();
}

void SpectralPanel::setSynced (bool synced)
{
    sift.setSynced (synced);
    smear.setSynced (synced);
}

void SpectralPanel::showModulation (const Modulation& modulation, const MovedTargets& moved)
{
    sift.showModulation (modulation, moved);
    smear.showModulation (modulation, moved);
}

namespace
{
constexpr float spectralCell = 134.0f, spectralGap = 36.0f;
constexpr float smearLeft = 28.0f + 2.0f * spectralCell + spectralGap;
}

void SpectralPanel::resized()
{
    size.setBounds (28, 92, 106, 34);
    sift.button.setBounds (18, 156, juce::roundToInt (2.0f * spectralCell) + 20, 40);
    smear.button.setBounds (juce::roundToInt (smearLeft) - 10, 156, juce::roundToInt (2.0f * spectralCell) + 20, 40);
    sift.placeKnobs (28.0f, spectralCell);
    smear.placeKnobs (smearLeft, spectralCell);
}

void SpectralPanel::advance (const FxNow& now, float seconds)
{
    filaments.advance (now.levels, seconds);
    repaint (spectralPicture.expanded (Filaments::glowRoom).getSmallestIntegerContainer());
}

void SpectralPanel::paint (juce::Graphics& g)
{
    drawPanel (g, *this);
    drawBoxName (g, size);
    g.setColour (colour::line);
    g.fillRect (smearLeft - 0.5f * spectralGap, 170.0f, 1.0f, 134.0f);
    filaments.draw (g, spectralPicture, sift.isOn() || smear.isOn());   // grey while the sound is untouched
}

CombPanel::CombPanel (NebulaProcessor& p)
    : ringRange (p.parameter (id::combRing)),
      freq ("FREQ", p.parameter (id::combFreq), asFrequency, panelKnob),
      ring ("RING", p.parameter (id::combRing), inMs, panelKnob),
      amount ("AMOUNT", p.parameter (id::combAmount), inPercent, panelKnob),
      effect (*this, "COMB", p.parameter (id::combOn), { &freq, &ring, &amount }, true)
{
    ring.setSyncedParameter (p.parameter (id::combRingNote));
    freq.setModTarget (ModTarget::combFreq);
    ring.setModTarget (ModTarget::combRing);
    amount.setModTarget (ModTarget::combAmount);
    effect.onChange = [this] { repaint(); };
}

void CombPanel::setSynced (bool synced) { effect.setSynced (synced); }
void CombPanel::showModulation (const Modulation& modulation, const MovedTargets& moved) { effect.showModulation (modulation, moved); }

void CombPanel::advance (const FxNow& now)
{
    const auto& range = ringRange.getNormalisableRange();
    const bool changed[] { moves (hz, now.combHz, 0.002f * hz), moves (depth, now.combAmount, 0.002f),
                           moves (ringing, ringRange.convertTo0to1 (juce::jlimit (range.start, range.end, 1000.0f * now.combSeconds)), 0.002f) };
    if (changed[0] || changed[1] || changed[2])
        repaint (smallPicture.expanded (4.0f).getSmallestIntegerContainer());
}

void CombPanel::resized()
{
    effect.button.setBounds (8, 10, getWidth() - 16, 40);
    effect.placeKnobs (18.0f, 88.0f);
}

void CombPanel::paint (juce::Graphics& g)
{
    drawPanel (g, *this);   // without a title, because the switch shows it
    const bool on = effect.isOn();
    const auto& area = smallPicture;
    const float amountNow = on ? depth : 0.0f;   // off, the sound is untouched
    const float apart = 0.036f * std::pow (hz / 20.0f, 0.45f), sharp = 1.5f + 26.0f * ringing;
    juce::Path line;
    const int points = juce::roundToInt (area.getWidth() / 0.6f);
    for (int i = 0; i <= points; ++i)
    {
        const float x = static_cast<float> (i) / static_cast<float> (points);
        const float tooth = std::pow (0.5f + 0.5f * std::cos (juce::MathConstants<float>::twoPi * x / apart), sharp);
        const float level = (0.62f - 0.38f * x) * (1.0f - amountNow) + amountNow * (0.04f + 0.94f * tooth * (1.0f - 0.45f * x));
        const juce::Point at { area.getX() + x * area.getWidth(), area.getBottom() - level * area.getHeight() };
        i == 0 ? line.startNewSubPath (at) : line.lineTo (at);
    }
    auto below = line;
    below.lineTo (area.getBottomRight());
    below.lineTo (area.getBottomLeft());
    below.closeSubPath();
    const auto colourNow = on ? colour::accent : colour::muted.withAlpha (offPicture);
    g.setColour (colourNow.withMultipliedAlpha (on ? 0.2f : 0.12f));
    g.fillPath (below);
    g.setColour (colourNow);
    g.strokePath (line, juce::PathStrokeType { 2.0f, juce::PathStrokeType::curved });
}

SinkPanel::SinkPanel (NebulaProcessor& p)
    : tailRange (p.parameter (id::sinkTail)),
      cycle ("CYCLE", p.parameter (id::sinkCycle), {}, panelKnob),
      depth ("DEPTH", p.parameter (id::sinkDepth), asDepth, panelKnob),
      tail ("TAIL", p.parameter (id::sinkTail), inMs, panelKnob),
      effect (*this, "SINK", p.parameter (id::sinkOn), { &cycle, &depth, &tail }, true)
{
    tail.setSyncedParameter (p.parameter (id::sinkTailNote));
    depth.setModTarget (ModTarget::sinkDepth);
    tail.setModTarget (ModTarget::sinkTail);
    effect.onChange = cycle.onChange = [this] { repaint(); };
}

void SinkPanel::setSynced (bool synced) { effect.setSynced (synced); }
void SinkPanel::showModulation (const Modulation& modulation, const MovedTargets& moved) { effect.showModulation (modulation, moved); }

void SinkPanel::advance (const FxNow& now)
{
    const auto& range = tailRange.getNormalisableRange();
    const bool changed[] { moves (place, now.sinkCycle, 0.0005f) && effect.isOn(), moves (semitones, now.sinkSemitones, 0.01f),
                           moves (trail, tailRange.convertTo0to1 (juce::jlimit (range.start, range.end, 1000.0f * now.sinkSeconds)), 0.002f) };
    if (changed[0] || changed[1] || changed[2])
        repaint (smallPicture.expanded (6.0f).getSmallestIntegerContainer());
}

void SinkPanel::resized()
{
    effect.button.setBounds (8, 10, getWidth() - 16, 40);
    effect.placeKnobs (18.0f, 88.0f);
}

void SinkPanel::paint (juce::Graphics& g)
{
    drawPanel (g, *this);   // without a title, because the switch shows it
    const bool on = effect.isOn();
    const auto& area = smallPicture;
    const float visible = on ? 1.0f : offPicture;
    const int bars = cycle.text().getIntValue();
    g.setColour (colour::strongLine.withMultipliedAlpha (visible));
    for (int i = 0; i <= bars; ++i)
        g.fillRect (area.getX() + area.getWidth() * static_cast<float> (i) / static_cast<float> (bars) - 0.6f, area.getBottom() - 6.0f, 1.2f, 6.0f);
    g.setColour (colour::line.withMultipliedAlpha (visible));
    g.fillRect (area.getX(), area.getY() + 9.5f, area.getWidth(), 1.0f);

    // It falls for 40 % of the cycle.
    const auto pathAt = [] (float x)
    {
        x -= std::floor (x);
        const float pi = juce::MathConstants<float>::pi;
        return x < 0.4f ? 0.5f - 0.5f * std::cos (pi * x / 0.4f) : 0.5f + 0.5f * std::cos (pi * (x - 0.4f) / 0.6f);
    };
    const float deep = on ? juce::jlimit (0.0f, 1.0f, semitones / 12.0f) : 0.0f;
    const float reach = deep > 0.0f ? 0.12f + 0.88f * std::pow (deep, 0.6f) : 0.0f;
    const auto heightOf = [&] (float sunk) { return area.getY() + 10.0f + (area.getHeight() - 20.0f) * sunk * reach; };
    // The softer paths are the tail, which sinks later.
    for (int echo = on ? 4 : 0; echo >= 0; --echo)
    {
        const auto e = static_cast<float> (echo);
        juce::Path path;
        for (int i = 0; i <= 80; ++i)
        {
            const float x = static_cast<float> (i) / 80.0f;
            const juce::Point at { area.getX() + x * area.getWidth(), heightOf (pathAt (x - 0.045f * e * (0.3f + trail)) * (1.0f - 0.1f * e)) + 2.2f * e * deep };
            i == 0 ? path.startNewSubPath (at) : path.lineTo (at);
        }
        g.setColour ((on ? colour::accent : colour::muted).withMultipliedAlpha (visible * (echo == 0 ? 1.0f : (0.5f - 0.1f * e) * (0.35f + 0.65f * trail))));
        g.strokePath (path, juce::PathStrokeType { echo == 0 ? 2.4f : 1.4f, juce::PathStrokeType::curved });
    }
    if (! on)
        return;
    g.setColour (colour::ink);
    g.fillEllipse (juce::Rectangle<float> { 9.0f, 9.0f }.withCentre ({ area.getX() + place * area.getWidth(), heightOf (pathAt (place)) }));
}

FxView::FxView (NebulaProcessor& p, MenuLook& menuLook, LfoLinks& links)
    : processor (p), spectral (p, menuLook), comb (p), sink (p), modulation (p, menuLook, links, true)
{
    for (auto* panel : std::initializer_list<juce::Component*> { &spectral, &comb, &sink })
        addAndMakeVisible (panel);
    addChildComponent (modulation);
    addAndMakeVisible (modulation.tabs);
    modulation.tabs.setView (View::fx);
    modulation.tabs.onClick = [this] (int lfo) { openModulation (! isOpen || lastChosen != lfo); };
    openModulation (false);
}

FxView::~FxView() { processor.visualFeed().closeFx(); }

void FxView::visibilityChanged()
{
    if (isVisible())
        processor.visualFeed().openFx();
    else
        processor.visualFeed().closeFx();
}

void FxView::openModulation (bool shouldOpen)
{
    isOpen = shouldOpen;
    lastChosen = modulation.tabs.chosen();
    if (! isOpen)
        modulation.showList (false);
    for (int i = 0; i < numLfos; ++i)
        modulation.tabs.setHint (i, "Drag LFO " + juce::String (i + 1) + " onto a knob, or click to " + (isOpen && i == lastChosen ? "close" : "open") + " its settings");
    opening.go (isOpen);
    if (! isShowing())
        opening.finish();
    showFade();
}

void FxView::showFade()
{
    modulation.setVisible (opening.over() > 0.0f);
    modulation.setAlpha (opening.over());
    modulation.setInterceptsMouseClicks (isOpen, isOpen);
    juce::NullCheckedInvocation::invoke (onFade);
}

void FxView::fade (float seconds)
{
    if (! opening.isMoving())
        return;
    opening.advance (seconds);
    showFade();
}

void FxView::setSynced (bool synced)
{
    spectral.setSynced (synced);
    comb.setSynced (synced);
    sink.setSynced (synced);
    modulation.setSynced (synced);
}

void FxView::showModulation (const Modulation& m, const MovedTargets& moved)
{
    spectral.showModulation (m, moved);
    comb.showModulation (m, moved);
    sink.showModulation (m, moved);
}

void FxView::showLinks()
{
    modulation.showLinks();
    if (isOpen && modulation.tabs.chosen() != lastChosen)   // an LFO was dropped, and its settings show
        openModulation (true);
}

void FxView::advance (float seconds)
{
    const auto& feed = processor.visualFeed();
    const auto processed = feed.timesProcessed();
    secondsWithoutSound = std::exchange (lastProcessed, processed) != processed ? 0.0f : secondsWithoutSound + seconds;
    auto now = feed.fx();
    if (secondsWithoutSound >= 0.2f || processed == 0)
    {
        // The host has stopped calling the plugin, so the pictures follow the knobs.
        const auto settings = processor.settings();
        const auto inSeconds = [&] (NoteLength note, float ms) { return settings.sync ? static_cast<float> (note.inQuarters (4.0)) * feed.zone().secondsPerQuarter : 0.001f * ms; };
        now.levels = fx::noBands;
        now.combHz = settings.comb.hz;
        now.combSeconds = inSeconds (settings.comb.ringNote, settings.comb.ringMs);
        now.combAmount = settings.comb.amount;
        now.sinkSemitones = settings.sink.semitones;
        now.sinkSeconds = inSeconds (settings.sink.tailNote, settings.sink.tailMs);
    }
    spectral.advance (now, seconds);
    comb.advance (now);
    sink.advance (now);
    if (isOpen)
        modulation.showCycles (feed.algorithm().lfoCycles);
}

std::vector<juce::Rectangle<float>> FxView::panels() const
{
    std::vector<juce::Rectangle<float>> places;
    for (const auto* panel : std::initializer_list<const juce::Component*> { &spectral, &comb, &sink, &modulation })
        places.push_back (panel->getBounds().toFloat());
    return places;
}

void FxView::resized()
{
    spectral.setBounds (92, 362, 628, 328);
    comb.setBounds (734, 362, 300, 328);
    sink.setBounds (1048, 362, 300, 328);
    modulation.setBounds (696, 92, 652, 256);
    modulation.tabs.setBounds (1136, 109, 184, 34);
}

} // namespace nebula::ui
