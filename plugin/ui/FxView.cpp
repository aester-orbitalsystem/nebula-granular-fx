#include "FxView.h"

#include "Formats.h"
#include "Hints.h"

namespace nebula::ui
{

namespace
{
const juce::Rectangle<float> spectralPicture { 170.0f, 22.0f, SpectralPanel::width - 198.0f, 128.0f };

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
      auroraWidth ("WIDTH", p.parameter (id::auroraWidth), inPercent, panelKnob),
      auroraRate ("RATE", p.parameter (id::auroraRate), inPercent, panelKnob),
      sift (*this, "SIFT", p.parameter (id::siftOn), { &siftAmount, &siftTilt }, false),
      smear (*this, "SMEAR", p.parameter (id::smearOn), { &smearAmount, &smearLength }, false),
      aurora (*this, "AURORA", p.parameter (id::auroraOn), { &auroraWidth, &auroraRate }, false)
{
    setTitle ("SPECTRAL");
    smearLength.setSyncedParameter (p.parameter (id::smearLengthNote));
    siftAmount.setModTarget (ModTarget::siftAmount);
    siftTilt.setModTarget (ModTarget::siftTilt);
    smearAmount.setModTarget (ModTarget::smearAmount);
    smearLength.setModTarget (ModTarget::smearLength);
    auroraWidth.setModTarget (ModTarget::auroraWidth);
    auroraRate.setModTarget (ModTarget::auroraRate);
    addAndMakeVisible (size);
    sift.onChange = [this] { size.setAlpha (sift.isOn() ? 1.0f : link::asleep); };
    sift.onChange();
}

void SpectralPanel::setSynced (bool synced)
{
    sift.setSynced (synced);
    smear.setSynced (synced);
    aurora.setSynced (synced);
}

void SpectralPanel::showModulation (const Modulation& modulation, const MovedTargets& moved)
{
    sift.showModulation (modulation, moved);
    smear.showModulation (modulation, moved);
    aurora.showModulation (modulation, moved);
}

namespace
{
constexpr float spectralCell = 86.0f, spectralGap = 32.0f;
float leftOf (int group) { return 28.0f + static_cast<float> (group) * (2.0f * spectralCell + spectralGap); }
}

void SpectralPanel::resized()
{
    size.setBounds (28, 92, 106, 34);
    int group = 0;
    for (auto* effect : { &sift, &smear, &aurora })
    {
        const float left = leftOf (group++);
        effect->button.setBounds (juce::roundToInt (left) - 10, 156, juce::roundToInt (2.0f * spectralCell) + 20, 40);
        effect->placeKnobs (left, spectralCell);
    }
}

void SpectralPanel::advance (const FxNow& now, float seconds)
{
    filaments.advance (now.levels, aurora.isOn() ? Filaments::Aurora { now.auroraWidth, now.auroraRate } : Filaments::Aurora {}, seconds);
    repaint (spectralPicture.expanded (Filaments::glowRoom).getSmallestIntegerContainer());
}

void SpectralPanel::paint (juce::Graphics& g)
{
    drawPanel (g, *this);
    drawBoxName (g, size);
    g.setColour (colour::line);
    for (const int group : { 1, 2 })
        g.fillRect (leftOf (group) - 0.5f * spectralGap, 170.0f, 1.0f, 134.0f);
    filaments.draw (g, spectralPicture, sift.isOn() || smear.isOn() || aurora.isOn());   // grey while the sound is untouched
}

EffectPanel::EffectPanel (NebulaProcessor& p, const LfoLinks& l, const juce::String& name, const juce::ParameterID& onId)
    : Component (name), links (l), on (p.parameter (onId)), tile (*this), smallSwitch (name, on)
{
    tile.setTitle (name);
    tile.setComponentID (name.toLowerCase());
    tile.setHelpText (hintFor (onId.getParamID()));
    tile.setMouseClickGrabsKeyboardFocus (false);
    tile.onClick = [this] { juce::NullCheckedInvocation::invoke (onOpen); };
    content.setInterceptsMouseClicks (false, true);
    for (auto* part : std::initializer_list<juce::Component*> { &content, &tile, &smallSwitch })
        addAndMakeVisible (part);
}

void EffectPanel::add (std::vector<Knob*> knobs)
{
    for (const auto* knob : knobs)
        if (knob->modTarget() != ModTarget::off)
            targets.push_back (knob->modTarget());
    const auto cell = (openWidth - 36.0f) / static_cast<float> (knobs.size());
    effect = std::make_unique<Effect> (content, getName(), on, std::move (knobs), true);
    effect->onChange = [this]
    {
        content.repaint();
        tile.repaint();
    };
    effect->button.setBounds (8, 10, juce::roundToInt (openWidth) - 16, 40);
    effect->placeKnobs (18.0f, cell);
    showOpened();
}

juce::Colour EffectPanel::colourOf (Look look)
{
    return look == Look::on ? colour::accent : look == Look::off ? colour::muted.withAlpha (0.6f) : colour::muted;
}

void EffectPanel::repaintPicture()
{
    if (content.isVisible())
        content.repaint (picture().expanded (6.0f).getSmallestIntegerContainer());
    if (tile.isVisible())
        tile.repaint();
}

void EffectPanel::open (bool shouldOpen, bool atOnce)
{
    opening.go (shouldOpen);
    if (atOnce)
        opening.finish();
    showOpened();
}

void EffectPanel::fade (float seconds)
{
    opening.advance (seconds);
    showOpened();
}

void EffectPanel::showOpened()
{
    const float part = 2.0f * opened() - 1.0f;   // the narrow one goes out before the open one appears
    content.setVisible (part > 0.0f);
    content.setAlpha (juce::jmax (0.0f, part));
    for (auto* waits : std::initializer_list<juce::Component*> { &tile, &smallSwitch })
    {
        waits->setVisible (part < 0.0f);
        waits->setAlpha (juce::jmax (0.0f, -part));
    }
}

void EffectPanel::showLinks()
{
    std::array<bool, numLfos> now {};
    for (int lfo = 0; lfo < numLfos; ++lfo)
        now[static_cast<std::size_t> (lfo)] = std::any_of (targets.begin(), targets.end(), [&] (ModTarget t) { return links.amount ({ lfo, t }).has_value(); });
    if (std::exchange (linked, now) != now)
        tile.repaint();
}

void EffectPanel::setHeld (float amount, juce::Colour c)
{
    heldColour = c;
    if (! juce::exactlyEqual (std::exchange (held, amount), amount))
        tile.repaint();
}

void EffectPanel::resized()
{
    content.setBounds (0, 0, juce::roundToInt (openWidth), getHeight());
    tile.setBounds (getLocalBounds());
    smallSwitch.setBounds (juce::Rectangle<int> { 52, 36 }.withCentre ({ getWidth() / 2, 62 }));
}

void EffectPanel::paint (juce::Graphics& g) { drawPanel (g, *this); }   // without a title, because the switch shows it

void EffectPanel::Tile::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    const auto area = getLocalBounds().toFloat();
    const float middle = area.getCentreX();
    const bool isOn = panel.effect->isOn();
    if (highlighted)
    {
        g.setColour (colour::strongLine);
        g.drawRoundedRectangle (area.reduced (0.5f), panelCorner, 1.0f);
    }
    if (panel.held > 0.0f)
    {
        g.setColour (panel.heldColour);
        g.fillRect (middle - 27.0f, 35.8f, 54.0f * panel.held, 2.4f);
    }
    drawText (g, getName(), mediumFont (14.0f, 0.09f), isOn || highlighted ? colour::ink : colour::muted, area.withHeight (20.0f).translated (0.0f, 15.0f));
    {
        const juce::Graphics::ScopedSaveState saved (g);
        const juce::Rectangle<float> picture { 180.0f, 50.0f };
        g.addTransform (juce::AffineTransform::rotation (-juce::MathConstants<float>::halfPi).translated (middle - 25.0f, 100.0f + picture.getWidth()));
        g.beginTransparencyLayer (isOn ? (highlighted ? 1.0f : 0.85f) : (highlighted ? 0.75f : 0.5f));
        panel.drawPicture (g, picture, isOn ? Look::on : Look::waiting);
        g.endTransparencyLayer();
    }
    const auto count = static_cast<float> (std::count (panel.linked.begin(), panel.linked.end(), true));
    float x = middle - 11.0f * (count - 1.0f);
    for (int lfo = 0; lfo < numLfos; ++lfo)
        if (panel.linked[static_cast<std::size_t> (lfo)])
        {
            drawDot (g, { x, area.getBottom() - 23.0f }, lfo, 8.0f);
            x += 22.0f;
        }
    drawFocus (g, *this, area.reduced (2.0f), panelCorner);
}

RecastPanel::RecastPanel (NebulaProcessor& p, const LfoLinks& l, MenuLook& menuLook)
    : EffectPanel (p, l, "RECAST", id::recastOn),
      matter ("MATTER", p.parameter (id::recastMatter), menuLook),
      amount ("AMOUNT", p.parameter (id::recastAmount), inPercent, panelKnob),
      notes ("NOTES", p.parameter (id::recastNotes), inWhole, panelKnob),
      bright ("BRIGHT", p.parameter (id::recastBright), inPercent, panelKnob)
{
    amount.setModTarget (ModTarget::recastAmount);
    notes.setModTarget (ModTarget::recastNotes);
    bright.setModTarget (ModTarget::recastBright);
    content.addAndMakeVisible (matter);
    matter.setBounds (28, 62, 114, 34);
    add ({ &amount, &notes, &bright });
}

void RecastPanel::advance (const FxNow& now, float seconds)
{
    share = now.recastAmount;
    numLines = juce::jlimit (1, fx::mostNotes, juce::roundToInt (now.recastNotes));
    brightness = now.recastBright;
    time = std::fmod (time + 2.2f * seconds, juce::MathConstants<float>::twoPi);
    std::array<Line, fx::mostNotes> playing;
    for (std::size_t i = 0; i < playing.size(); ++i)
        playing[i] = { now.recastPitch[i], now.recastLevel[i] };
    const auto end = std::partition (playing.begin(), playing.end(), [] (const Line& l) { return l.level > 0.0f; });
    std::sort (playing.begin(), end, [] (const Line& a, const Line& b) { return a.pitch < b.pitch; });
    const float step = 1.0f - std::exp (-seconds / 0.08f);
    for (std::size_t i = 0; i < lines.size(); ++i)
    {
        lines[i].level += step * (playing[i].level - lines[i].level);
        if (playing[i].level > 0.0f)
            lines[i].pitch += step * (playing[i].pitch - lines[i].pitch);
    }
    repaintPicture();
}

void RecastPanel::drawPicture (juce::Graphics& g, juce::Rectangle<float> area, Look look) const
{
    const auto wave = [this, kind = static_cast<Matter> (juce::roundToInt (matter.value()))] (float t)
    {
        if (kind == Matter::sine)
            return std::sin (t);
        if (kind == Matter::organ)
            return 0.8f * (0.8f * std::sin (t) + (0.3f + 0.4f * brightness) * std::sin (2.0f * t) + 0.5f * brightness * std::sin (4.0f * t));
        const int partials = juce::roundToInt (2.0f + 12.0f * brightness);
        float sum = 0.0f;
        for (int k = 1; k <= partials; ++k)
            sum += std::sin (static_cast<float> (k) * t) / static_cast<float> (k) * (1.0f - static_cast<float> (k) / static_cast<float> (partials + 3));
        return 0.75f * sum;
    };
    for (int i = 0; i < numLines; ++i)
    {
        const auto& note = lines[static_cast<std::size_t> (i)];
        const float up = numLines > 1 ? static_cast<float> (i) / static_cast<float> (numLines - 1) : 0.4f;
        const float middle = numLines > 1 ? area.getBottom() - 9.0f - (area.getHeight() - 18.0f) * up : area.getCentreY();
        const float high = juce::jmin (15.0f, 0.44f * area.getHeight() / static_cast<float> (numLines)) * (0.3f + 0.7f * note.level);
        const float waves = 4.0f + 7.0f * juce::jlimit (0.0f, 1.0f, (note.pitch - 36.0f) / 60.0f);
        juce::Path line;
        const int points = juce::roundToInt (area.getWidth() / 1.2f);
        for (int q = 0; q <= points; ++q)
        {
            const float x = area.getWidth() * static_cast<float> (q) / static_cast<float> (points);
            const float ends = juce::jmin (1.0f, x / 18.0f, (area.getWidth() - x) / 18.0f);
            const juce::Point at { area.getX() + x, middle - high * ends * wave (juce::MathConstants<float>::twoPi * waves * x / area.getWidth() - time) };
            q == 0 ? line.startNewSubPath (at) : line.lineTo (at);
        }
        const auto light = Filaments::colourOf (up, 0.55f * note.level);
        const auto c = look == Look::on ? juce::Colour::fromFloatRGBA (light[0] / 255.0f, light[1] / 255.0f, light[2] / 255.0f, 1.0f) : colourOf (look);
        g.setColour (c.withMultipliedAlpha ((look == Look::off ? 0.5f : 0.12f + 0.88f * share) * (0.35f + 0.65f * note.level)));
        g.strokePath (line, juce::PathStrokeType { 1.8f, juce::PathStrokeType::curved });
    }
}

namespace
{
// What lies under a line, down to the bottom of the picture.
void drawFilled (juce::Graphics& g, const juce::Path& line, juce::Rectangle<float> area, juce::Colour c, float filling)
{
    auto below = line;
    below.lineTo (area.getBottomRight());
    below.lineTo (area.getBottomLeft());
    below.closeSubPath();
    g.setColour (c.withMultipliedAlpha (filling));
    g.fillPath (below);
    g.setColour (c);
    g.strokePath (line, juce::PathStrokeType { 2.0f, juce::PathStrokeType::curved });
}
}

CombPanel::CombPanel (NebulaProcessor& p, const LfoLinks& l)
    : EffectPanel (p, l, "COMB", id::combOn),
      ringRange (p.parameter (id::combRing)),
      freq ("FREQ", p.parameter (id::combFreq), asFrequency, panelKnob),
      ring ("RING", p.parameter (id::combRing), inMs, panelKnob),
      amount ("AMOUNT", p.parameter (id::combAmount), inPercent, panelKnob)
{
    ring.setSyncedParameter (p.parameter (id::combRingNote));
    freq.setModTarget (ModTarget::combFreq);
    ring.setModTarget (ModTarget::combRing);
    amount.setModTarget (ModTarget::combAmount);
    add ({ &freq, &ring, &amount });
}

void CombPanel::advance (const FxNow& now, float)
{
    const auto& range = ringRange.getNormalisableRange();
    const bool changed[] { moves (hz, now.combHz, 0.002f * hz), moves (depth, now.combAmount, 0.002f),
                           moves (ringing, ringRange.convertTo0to1 (juce::jlimit (range.start, range.end, 1000.0f * now.combSeconds)), 0.002f) };
    if (changed[0] || changed[1] || changed[2])
        repaintPicture();
}

void CombPanel::drawPicture (juce::Graphics& g, juce::Rectangle<float> area, Look look) const
{
    const float amountNow = look == Look::off ? 0.0f : depth;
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
    drawFilled (g, line, area, colourOf (look), look == Look::off ? 0.12f : 0.2f);
}

SpiralPanel::SpiralPanel (NebulaProcessor& p, const LfoLinks& l)
    : EffectPanel (p, l, "SPIRAL", id::spiralOn),
      rate ("RATE", p.parameter (id::spiralRate), inSignedPercent, centred (panelKnob)),
      amount ("AMOUNT", p.parameter (id::spiralAmount), inPercent, panelKnob)
{
    rate.setSyncedParameter (p.parameter (id::spiralRateNote));
    rate.setModTarget (ModTarget::spiralRate);
    amount.setModTarget (ModTarget::spiralAmount);
    add ({ &rate, &amount });
}

void SpiralPanel::advance (const FxNow& now, float)
{
    const bool changed[] { moves (place, now.spiralPlace, 0.0005f), moves (depth, now.spiralAmount, 0.002f) };
    if (changed[0] || changed[1])
        repaintPicture();
}

void SpiralPanel::drawPicture (juce::Graphics& g, juce::Rectangle<float> area, Look look) const
{
    constexpr int octaves = 7;
    const float deep = look == Look::off ? 0.0f : std::pow (depth, 0.8f);
    juce::Path line;
    const int points = juce::roundToInt (area.getWidth() / 1.5f);
    for (int i = 0; i <= points; ++i)
    {
        const float x = static_cast<float> (i) / static_cast<float> (points);
        float dip = 0.0f;
        for (int k = 0; k < octaves; ++k)
        {
            const float centre = (static_cast<float> (k) + place) / octaves;
            dip += std::exp (-juce::square ((x - centre) / 0.036f)) * std::pow (std::sin (juce::MathConstants<float>::pi * centre), 0.6f);
        }
        const juce::Point at { area.getX() + x * area.getWidth(), area.getY() + 6.0f + (area.getHeight() - 14.0f) * juce::jmin (1.0f, dip) * deep };
        i == 0 ? line.startNewSubPath (at) : line.lineTo (at);
    }
    drawFilled (g, line, area, colourOf (look), look == Look::off ? 0.12f : 0.2f);
}

SinkPanel::SinkPanel (NebulaProcessor& p, const LfoLinks& l)
    : EffectPanel (p, l, "SINK", id::sinkOn),
      tailRange (p.parameter (id::sinkTail)),
      cycle ("CYCLE", p.parameter (id::sinkCycle), {}, panelKnob),
      depth ("DEPTH", p.parameter (id::sinkDepth), asDepth, panelKnob),
      tail ("TAIL", p.parameter (id::sinkTail), inMs, panelKnob)
{
    tail.setSyncedParameter (p.parameter (id::sinkTailNote));
    depth.setModTarget (ModTarget::sinkDepth);
    tail.setModTarget (ModTarget::sinkTail);
    cycle.onChange = [this] { repaintPicture(); };
    add ({ &cycle, &depth, &tail });
}

void SinkPanel::advance (const FxNow& now, float)
{
    const auto& range = tailRange.getNormalisableRange();
    const bool changed[] { moves (place, now.sinkCycle, 0.0005f), moves (semitones, now.sinkSemitones, 0.01f),
                           moves (trail, tailRange.convertTo0to1 (juce::jlimit (range.start, range.end, 1000.0f * now.sinkSeconds)), 0.002f) };
    if (changed[0] || changed[1] || changed[2])
        repaintPicture();
}

void SinkPanel::drawPicture (juce::Graphics& g, juce::Rectangle<float> area, Look look) const
{
    const bool isFlat = look == Look::off;
    const float visible = isFlat ? 0.6f : 1.0f;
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
    const float deep = isFlat ? 0.0f : juce::jlimit (0.0f, 1.0f, semitones / 12.0f);
    const float reach = deep > 0.0f ? 0.12f + 0.88f * std::pow (deep, 0.6f) : 0.0f;
    const auto heightOf = [&] (float sunk) { return area.getY() + 10.0f + (area.getHeight() - 20.0f) * sunk * reach; };
    // The softer paths are the tail, which sinks later.
    for (int echo = isFlat ? 0 : 4; echo >= 0; --echo)
    {
        const auto e = static_cast<float> (echo);
        juce::Path path;
        for (int i = 0; i <= 80; ++i)
        {
            const float x = static_cast<float> (i) / 80.0f;
            const juce::Point at { area.getX() + x * area.getWidth(), heightOf (pathAt (x - 0.045f * e * (0.3f + trail)) * (1.0f - 0.1f * e)) + 2.2f * e * deep };
            i == 0 ? path.startNewSubPath (at) : path.lineTo (at);
        }
        g.setColour (colourOf (look).withMultipliedAlpha (echo == 0 ? 1.0f : (0.5f - 0.1f * e) * (0.35f + 0.65f * trail)));
        g.strokePath (path, juce::PathStrokeType { echo == 0 ? 2.4f : 1.4f, juce::PathStrokeType::curved });
    }
    if (isFlat)
        return;
    g.setColour (look == Look::on ? colour::ink : colour::muted);
    g.fillEllipse (juce::Rectangle<float> { 9.0f, 9.0f }.withCentre ({ area.getX() + place * area.getWidth(), heightOf (pathAt (place)) }));
}

FxView::FxView (NebulaProcessor& p, MenuLook& menuLook, LfoLinks& links)
    : processor (p), recast (p, links, menuLook), spectral (p, menuLook), comb (p, links), spiral (p, links), sink (p, links), modulation (p, menuLook, links, true)
{
    addAndMakeVisible (spectral);
    for (auto* effect : effects)
    {
        addAndMakeVisible (effect);
        effect->onOpen = [this, effect] { open (*effect); };
    }
    showOpenPanel (true);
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
    if (opening.isMoving())
    {
        opening.advance (seconds);
        showFade();
    }
    if (std::none_of (effects.begin(), effects.end(), [] (const auto* e) { return e->isMoving(); }))
        return;
    for (auto* effect : effects)
        effect->fade (seconds);
    layOutPanels();
}

void FxView::open (const EffectPanel& wanted)
{
    processor.fxPanel = static_cast<int> (std::find (effects.begin(), effects.end(), &wanted) - effects.begin());
    showOpenPanel (! isShowing());
}

void FxView::showOpenPanel (bool atOnce)
{
    openPanel = processor.fxPanel;
    // A newer version may have saved one that is not here.
    const int shown = openPanel >= 0 && openPanel < static_cast<int> (effects.size()) ? openPanel : 2;
    for (int i = 0; i < static_cast<int> (effects.size()); ++i)
        effects[static_cast<std::size_t> (i)]->open (i == shown, atOnce);
    layOutPanels();
}

EffectPanel* FxView::waitingAt (juce::Point<float> place) const
{
    for (auto* effect : effects)
        if (effect->opened() <= 0.0f && effect->getBounds().toFloat().contains (place))
            return effect;
    return nullptr;
}

void FxView::showHeld (const juce::Component* over, float amount, juce::Colour c)
{
    for (auto* effect : effects)
        effect->setHeld (effect == over ? amount : 0.0f, c);
}

void FxView::setSynced (bool synced)
{
    spectral.setSynced (synced);
    for (auto* effect : effects)
        effect->setSynced (synced);
    modulation.setSynced (synced);
}

void FxView::showModulation (const Modulation& m, const MovedTargets& moved)
{
    spectral.showModulation (m, moved);
    for (auto* effect : effects)
        effect->showModulation (m, moved);
}

void FxView::showLinks()
{
    modulation.showLinks();
    for (auto* effect : effects)
        effect->showLinks();
    if (openPanel != processor.fxPanel)   // a project was loaded
        showOpenPanel (true);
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
        now.recastAmount = settings.recast.amount;
        now.recastNotes = static_cast<float> (settings.recast.notes);
        now.recastBright = settings.recast.bright;
        now.recastLevel = {};
        now.auroraWidth = settings.aurora.width;
        now.auroraRate = settings.aurora.rate;
        now.spiralAmount = settings.spiral.amount;
        now.combHz = settings.comb.hz;
        now.combSeconds = inSeconds (settings.comb.ringNote, settings.comb.ringMs);
        now.combAmount = settings.comb.amount;
        now.sinkSemitones = settings.sink.semitones;
        now.sinkSeconds = inSeconds (settings.sink.tailNote, settings.sink.tailMs);
    }
    spectral.advance (now, seconds);
    for (auto* effect : effects)
        effect->advance (now, seconds);
    if (isOpen)
        modulation.showCycles (feed.algorithm().lfoCycles);
}

std::vector<juce::Rectangle<float>> FxView::panels() const
{
    std::vector<juce::Rectangle<float>> places;
    for (const auto* panel : std::initializer_list<const juce::Component*> { &recast, &spectral, &comb, &spiral, &sink, &modulation })
        places.push_back (panel->getBounds().toFloat());
    return places;
}

void FxView::layOutPanels()
{
    constexpr float gap = 14.0f, whole = 1256.0f;
    const auto others = static_cast<float> (effects.size());
    const float waiting = (whole - SpectralPanel::width - EffectPanel::openWidth - others * gap) / (others - 1.0f);
    float x = 92.0f;
    for (auto* panel : std::initializer_list<juce::Component*> { &recast, &spectral, &comb, &spiral, &sink })
    {
        const auto* effect = dynamic_cast<const EffectPanel*> (panel);
        const float width = effect == nullptr ? SpectralPanel::width : waiting + (EffectPanel::openWidth - waiting) * effect->opened();
        panel->setBounds (juce::Rectangle<float>::leftTopRightBottom (x, 362.0f, x + width, 362.0f + EffectPanel::height).toNearestIntEdges());
        x += width + gap;
    }
    juce::NullCheckedInvocation::invoke (onMove);
}

void FxView::resized()
{
    layOutPanels();
    modulation.setBounds (696, 92, 652, 256);
    modulation.tabs.setBounds (1136, 109, 184, 34);
}

} // namespace nebula::ui
