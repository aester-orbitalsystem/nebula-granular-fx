#include "AdvView.h"

#include "Formats.h"

namespace nebula::ui
{

namespace
{
// Moves most of the way in the time given.
void glide (float& value, float wanted, float seconds, float time)
{
    value += (1.0f - std::exp (-3.0f * seconds / time)) * (wanted - value);
}

// Evenly spread, without a pattern that the eye would see.
float scattered (int number)
{
    const float turns = 0.618034f * static_cast<float> (number) + 0.1f;
    return turns - std::floor (turns);
}

// Quick to light up, then a slow fade.
float glowAt (float age, float fade) { return juce::jmin (1.0f, age / 0.06f) * std::exp (-juce::jmax (0.0f, age - 0.06f) / fade); }
}

void Sparks::advance (const Reading& now)
{
    sinceLast += now.seconds;
    for (auto& spark : sparks)
        spark.age += now.seconds;
    std::erase_if (sparks, [this] (const Spark& s) { return s.age >= life; });
    if (now.grains.empty() || sinceLast < pause)
        return;
    sinceLast = 0.0f;
    sparks.push_back ({ now.grains.back(), 0.0f, count++ });
}

GrainPanel::GrainPanel (NebulaProcessor& p)
    : sizeRange (p.parameter (id::size)),
      shape ("SHAPE", p.parameter (id::shape), inSignedPercent, centred (panelKnob)),
      size ("SIZE", p.parameter (id::size), inMs, panelKnob),
      density ("DENSITY", p.parameter (id::density), asOverlap, panelKnob),
      spread ("SPREAD", p.parameter (id::spread), inPercent, panelKnob),
      jitter ("JITTER", p.parameter (id::jitter), inPercent, panelKnob),
      reverse ("REVERSE", p.parameter (id::reverse), inPercent, panelKnob)
{
    setTitle ("GRAIN ENGINE");
    size.setSyncedParameter (p.parameter (id::sizeNote));
    density.setSyncedParameter (p.parameter (id::densityNote));
    shape.setModTarget (ModTarget::shape);
    size.setModTarget (ModTarget::size);
    density.setModTarget (ModTarget::density);
    spread.setModTarget (ModTarget::spread);
    jitter.setModTarget (ModTarget::jitter);
    reverse.setModTarget (ModTarget::reverse);
    for (auto* knob : { &shape, &size, &density, &spread, &jitter, &reverse })
        addAndMakeVisible (knob);
}

void GrainPanel::setSynced (bool synced)
{
    size.setSynced (synced);
    density.setSynced (synced);
}

void GrainPanel::showModulation (const Modulation& modulation, const MovedTargets& moved)
{
    for (auto* knob : { &shape, &size, &density, &spread, &jitter, &reverse })
        knob->showModulation (modulation, moved);
}

void GrainPanel::resized() { placeKnobs (*this, { &shape, &size, &density, &spread, &jitter, &reverse }); }

juce::Rectangle<float> GrainPanel::picture() const { return { 206.0f, 24.0f, static_cast<float> (getWidth()) - 234.0f, 80.0f }; }

float GrainPanel::widthOf (float ms) const
{
    const auto& r = sizeRange.getNormalisableRange();
    return picture().getWidth() * (0.15f + 0.65f * sizeRange.convertTo0to1 (juce::jlimit (r.start, r.end, ms)));
}

void GrainPanel::advance (const Reading& now)
{
    const auto before = std::tuple { shownMs, shownPeak, shownOverlap, level };
    const bool hadSparks = ! sparks.all().empty();
    sparks.advance (now);
    if (shownMs <= 0.0f)
        shownMs = now.grainMs;
    glide (shownMs, now.grainMs, now.seconds, 0.08f);
    glide (shownPeak, windowPeak (now.shape, now.grainMs), now.seconds, 0.08f);
    glide (shownOverlap, now.overlap, now.seconds, 0.08f);
    glide (level, now.level, now.seconds, now.level > level ? 0.03f : 0.3f);
    const auto after = std::tuple { shownMs, shownPeak, shownOverlap, level };
    const bool still = std::abs (std::get<0> (after) - std::get<0> (before)) < 0.01f && std::abs (std::get<1> (after) - std::get<1> (before)) < 0.0005f
                    && std::abs (std::get<2> (after) - std::get<2> (before)) < 0.002f && std::abs (level - std::get<3> (before)) < 0.0005f;
    if (! still || hadSparks || ! sparks.all().empty())
        repaint (picture().expanded (2.0f, 4.0f).getSmallestIntegerContainer());
}

void GrainPanel::paint (juce::Graphics& g)
{
    drawPanel (g, *this);
    const auto area = picture();
    g.setColour (colour::line);
    g.fillRect (area.withTop (area.getBottom() - 0.5f).withHeight (1.0f));
    if (shownMs <= 0.0f)
        return;

    const auto window = [&] (float from, float width, float peak, float height)
    {
        Grain grain;
        grain.peak = peak;
        juce::Path path;
        path.startNewSubPath (from, area.getBottom());
        constexpr int points = 80;
        for (int i = 1; i <= points; ++i)
        {
            const float x = static_cast<float> (i) / points;
            path.lineTo (from + width * x, area.getBottom() - height * area.getHeight() * (i == points ? 0.0f : grain.window (x)));
        }
        return path;
    };
    const float width = widthOf (shownMs);
    const float middle = area.getCentreX() - 0.5f * width;

    // Every spark takes the next free place around the grain in the middle. The places are as far apart as the
    // starts are, and none reaches past the picture.
    const float apart = width / std::pow (juce::jmax (0.2f, shownOverlap), 0.65f);
    const int each = juce::jlimit (0, 8, static_cast<int> (0.5f * (area.getWidth() - width) / apart));
    if (each > 0 && level > 0.002f)
        for (const auto& spark : sparks.all())
        {
            const int turn = spark.number % (2 * each);
            const float from = middle + apart * static_cast<float> (turn < each ? turn - each : turn - each + 1);
            const float own = juce::jmin (widthOf (1000.0f * spark.grain.seconds), area.getRight() - from);
            g.setColour ((spark.grain.backwards ? colour::ringLow : colour::accent).withAlpha (0.38f * glowAt (spark.age, 0.35f)));
            g.strokePath (window (from, own, windowPeak (2.0f * shape.proportion() - 1.0f, 1000.0 * spark.grain.seconds), level * spark.grain.level),
                          juce::PathStrokeType { 1.3f, juce::PathStrokeType::curved });
        }

    const auto grain = window (middle, width, shownPeak, 1.0f);
    g.setColour (colour::accent.withAlpha (0.06f + 0.22f * level));
    g.fillPath (grain);
    g.setColour (colour::accent);
    g.strokePath (grain, juce::PathStrokeType { 2.4f, juce::PathStrokeType::curved });
}

PositionPanel::PositionPanel (NebulaProcessor& p, MenuLook& menuLook)
    : scale (p.parameter (id::position)),
      position ("POSITION", p.parameter (id::position), inMs, panelKnob),
      range ("RANGE", p.parameter (id::range), inMs, panelKnob),
      roam ("ROAM", p.parameter (id::roam), inPercent, panelKnob),
      stretch ("STRETCH", p.parameter (id::stretch), inPercent, panelKnob),
      stretchTime ("RETURN", p.parameter (id::stretchTime), inMs, panelKnob),
      memory ("MEMORY", p.parameter (id::memory), inPercent, panelKnob),
      freeze ("FREEZE", p.parameter (id::freezeMode), menuLook),
      freezeStart ("START", p.parameter (id::freezeStart), menuLook),
      freezeLength ("LENGTH", p.parameter (id::freezeLength), menuLook)
{
    setTitle ("POSITION");
    position.setSyncedParameter (p.parameter (id::positionNote));
    range.setSyncedParameter (p.parameter (id::rangeNote));
    stretchTime.setSyncedParameter (p.parameter (id::stretchTimeNote));
    position.setModTarget (ModTarget::position);
    roam.setModTarget (ModTarget::roam);
    range.setModTarget (ModTarget::range);
    stretch.setModTarget (ModTarget::stretch);
    stretchTime.setModTarget (ModTarget::returns);
    memory.setModTarget (ModTarget::memory);
    for (auto* knob : { &position, &range, &roam, &stretch, &stretchTime, &memory })
        addAndMakeVisible (knob);
    for (auto* box : { &freeze, &freezeStart, &freezeLength })
        addAndMakeVisible (box);
    // A held moment has no length.
    freeze.onChange = [this]
    {
        const bool loops = freeze.value() > 0.5f;
        freezeLength.setEnabled (loops);
        freezeLength.setAlpha (loops ? 1.0f : 0.35f);
        repaint();
    };
    freeze.onChange();
}

void PositionPanel::setSynced (bool shouldBeSynced)
{
    synced = shouldBeSynced;
    for (auto* knob : { &position, &range, &stretchTime })
        knob->setSynced (synced);
}

void PositionPanel::showModulation (const Modulation& modulation, const MovedTargets& moved)
{
    for (auto* knob : { &position, &roam, &stretch, &stretchTime, &memory })
        knob->showModulation (modulation, moved);
}

void PositionPanel::resized()
{
    placeKnobs (*this, { &position, &range, &roam, &stretch, &stretchTime, &memory });
    freeze.setBounds (28, 78, 134, 34);
    freezeStart.setBounds (172, 78, 98, 34);
    freezeLength.setBounds (280, 78, 110, 34);
}

juce::Rectangle<float> PositionPanel::picture() const { return { 414.0f, 30.0f, static_cast<float> (getWidth()) - 442.0f, 82.0f }; }

// The past is on the left and now on the right, as in the nebula.
float PositionPanel::placeOf (float seconds) const
{
    const auto area = picture();
    return area.getRight() - area.getWidth() * scale.convertTo0to1 (juce::jlimit (0.0f, scale.getNormalisableRange().end, 1000.0f * seconds));
}

void PositionPanel::advance (const Reading& now, bool rangeIsMoved)
{
    // The engine knows what TEXTURE and the LFOs add.
    range.showLive (rangeIsMoved ? placeOfSeconds (range.parameter(), synced, now.zone.length, now.zone.secondsPerQuarter) : -1.0f);
    const bool hadSparks = ! sparks.all().empty();
    sparks.advance (now);
    const bool moved = std::abs (now.zone.start - zone.start) > 0.0005f || std::abs (now.zone.length - zone.length) > 0.0005f;
    zone = now.zone;
    peaks = now.peaks;
    if (now.hasNewPeaks || moved || hadSparks || ! sparks.all().empty())
        repaint (picture().expanded (8.0f).getSmallestIntegerContainer());
}

void PositionPanel::paint (juce::Graphics& g)
{
    drawPanel (g, *this);
    for (const auto* box : { &freeze, &freezeStart, &freezeLength })
        drawBoxName (g, *box);
    const auto area = picture();
    const float middle = area.getCentreY();
    const float right = placeOf (zone.start), left = placeOf (zone.start + zone.length);
    g.setColour (colour::accentFill.withAlpha (0.55f));
    g.fillRoundedRectangle (juce::Rectangle<float>::leftTopRightBottom (left - 4.0f, area.getY() - 4.0f, right + 4.0f, area.getBottom() + 4.0f), 6.0f);

    // Where a line is on the scale, and how much time it stands for.
    const auto secondsAt = [&] (float x) { return 0.001f * scale.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, (area.getRight() - x) / area.getWidth())); };
    const auto lines = static_cast<int> (area.getWidth() / 4.0f);
    for (int i = 0; i < lines; ++i)
    {
        const float x = area.getRight() - 4.0f * static_cast<float> (i) - 2.0f;
        const auto first = juce::jlimit (0, VisualFeed::numPeaks - 1, static_cast<int> (secondsAt (x + 2.0f) * VisualFeed::peaksPerSecond));
        const auto last = juce::jlimit (first + 1, VisualFeed::numPeaks, static_cast<int> (std::ceil (secondsAt (x - 2.0f) * VisualFeed::peaksPerSecond)));
        const float loudest = *std::max_element (peaks.begin() + first, peaks.begin() + last);
        const float height = juce::jmax (1.0f, 0.5f * area.getHeight() * std::pow (juce::jmin (1.0f, loudest), 0.6f));
        g.setColour (x >= left - 4.0f && x <= right + 4.0f ? colour::accent : colour::strongLine);
        g.fillRoundedRectangle (x - 1.0f, middle - height, 2.0f, 2.0f * height, 1.0f);
    }

    g.setColour (colour::ink);
    g.fillRoundedRectangle (right - 1.0f, area.getY() - 4.0f, 2.0f, area.getHeight() + 8.0f, 1.0f);
    for (const auto& spark : sparks.all())
    {
        g.setColour (colour::ink.withAlpha (glowAt (spark.age, 0.3f)));
        g.fillEllipse (juce::Rectangle<float> { 6.0f, 6.0f }.withCentre ({ placeOf (spark.grain.delaySeconds), middle + 0.7f * area.getHeight() * (scattered (spark.number) - 0.5f) }));
    }
}

ModulationPanel::Lfo::Lfo (NebulaProcessor& p, int number, MenuLook& menuLook, LfoLinks& links)
    : shape ("SHAPE", p.parameter (id::lfo (number, "Shape")), menuLook),
      targets (links, number - 1),
      rate ("RATE", p.parameter (id::lfo (number, "Rate")), inHz, panelKnob),
      depth ("DEPTH", p.parameter (id::lfo (number, "Depth")), inSignedPercent, centred (panelKnob)),
      phase ("PHASE", p.parameter (id::lfo (number, "Phase")), inDegrees, panelKnob)
{
    rate.setSyncedParameter (p.parameter (id::lfo (number, "RateNote")));
    depth.setResetValue (1.0f);
}

ModulationPanel::ModulationPanel (NebulaProcessor& p, MenuLook& menuLook, LfoLinks& l)
    : links (l), tabs (l), lfos { Lfo { p, 1, menuLook, l }, Lfo { p, 2, menuLook, l } }, list (l)
{
    setTitle ("MODULATION");
    addAndMakeVisible (tabs);
    addChildComponent (list);
    for (auto& lfo : lfos)
    {
        for (auto* part : lfo.parts())
            addChildComponent (part);
        lfo.shape.onChange = lfo.depth.onChange = lfo.phase.onChange = [this] { repaint(); };
        lfo.targets.onClick = [this] { showList (true); };
    }
    list.onClose = [this] { showList (false); };
    tabs.onChange = [this] { showChosen(); };
    showChosen();
}

void ModulationPanel::showChosen()
{
    for (int i = 0; i < numLfos; ++i)
        for (auto* part : lfos[static_cast<std::size_t> (i)].parts())
            part->setVisible (i == tabs.chosen() && ! list.isVisible());
    list.setLfo (tabs.chosen());
    repaint();
}

void ModulationPanel::showList (bool shouldShow)
{
    list.setVisible (shouldShow);
    showChosen();
}

void ModulationPanel::showLinks (const juce::String& algorithmInUse)
{
    std::array<bool, numLfos> moving {};
    for (int i = 0; i < numLfos; ++i)
    {
        moving[static_cast<std::size_t> (i)] = ! links.targetsOf (i).empty();
        lfos[static_cast<std::size_t> (i)].targets.showCount();
    }
    if (std::exchange (isMoving, moving) != moving)
        repaint();
    if (list.isVisible())
        list.showLinks (algorithmInUse);
}

void ModulationPanel::showCycles (const std::array<float, numLfos>& now)
{
    const auto shown = static_cast<std::size_t> (tabs.chosen());
    const bool isSame = std::abs (cycles[shown] - now[shown]) < 0.002f;
    cycles = now;
    if (! isSame && ! list.isVisible())
        repaint (pictureArea (*this, true).expanded (6.0f).getSmallestIntegerContainer());
}

void ModulationPanel::setSynced (bool synced)
{
    for (auto& lfo : lfos)
        lfo.rate.setSynced (synced);
}

void ModulationPanel::resized()
{
    tabs.setBounds (getWidth() - 212, 17, 184, 34);
    list.setBounds (getLocalBounds().withTrimmedTop (66));
    for (auto& lfo : lfos)
    {
        placeSideBox (*this, lfo.shape, 1);
        placeSideBox (*this, lfo.targets, 2);
        placeKnobs (*this, { &lfo.rate, &lfo.depth, &lfo.phase });
    }
}

void ModulationPanel::paint (juce::Graphics& g)
{
    drawPanel (g, *this);
    if (list.isVisible())
        return;
    const auto& chosen = lfos[static_cast<std::size_t> (tabs.chosen())];
    drawBoxName (g, chosen.shape);
    drawBoxName (g, chosen.targets);
    const auto area = pictureArea (*this, true);
    g.setColour (colour::line);
    g.fillRect (area.withSizeKeepingCentre (area.getWidth(), 1.0f));
    drawCurve (g, 1 - tabs.chosen(), false);
    drawCurve (g, tabs.chosen(), true);
}

// Two cycles, as the engine computes them. An LFO that moves nothing is dimmed.
void ModulationPanel::drawCurve (juce::Graphics& g, int index, bool inFront) const
{
    const auto& lfo = lfos[static_cast<std::size_t> (index)];
    const auto area = pictureArea (*this, true);
    const auto shape = static_cast<LfoShape> (juce::roundToInt (lfo.shape.value()));
    const float depth = 2.0f * lfo.depth.proportion() - 1.0f;
    juce::Path curve;
    const int points = juce::roundToInt (area.getWidth());
    for (int i = 0; i <= points; ++i)
    {
        const float x = static_cast<float> (i) / static_cast<float> (points);
        const juce::Point at { area.getX() + x * area.getWidth(),
                               area.getCentreY() - 0.48f * area.getHeight() * depth * lfoValue (shape, 2.0 * x + lfo.phase.proportion()) };
        i == 0 ? curve.startNewSubPath (at) : curve.lineTo (at);
    }
    const bool isOff = ! isMoving[static_cast<std::size_t> (index)];
    if (isOff && ! inFront)
        return;
    g.setColour (link::colourOf (index).withAlpha (inFront ? (isOff ? 0.4f : 1.0f) : 0.28f));
    g.strokePath (curve, juce::PathStrokeType { inFront ? 2.0f : 1.5f, juce::PathStrokeType::curved });
    if (! inFront)
        return;
    const float now = cycles[static_cast<std::size_t> (index)];
    g.setColour (colour::ink.withAlpha (isOff ? 0.4f : 1.0f));
    g.fillEllipse (juce::Rectangle<float> { 8.0f, 8.0f }.withCentre ({ area.getX() + 0.5f * now * area.getWidth(),
                                                                       area.getCentreY() - 0.48f * area.getHeight() * depth * lfoValue (shape, now + lfo.phase.proportion()) }));
}

SpatialPanel::SpatialPanel (NebulaProcessor& p)
    : width ("WIDTH", p.parameter (id::width), inPercent, panelKnob),
      pan ("PAN", p.parameter (id::pan), asPan, centred (panelKnob)),
      monoLow ("MONO LOW", p.parameter (id::monoLow), asCutoff, panelKnob)
{
    setTitle ("SPATIAL");
    width.setModTarget (ModTarget::width);
    pan.setModTarget (ModTarget::pan);
    monoLow.setModTarget (ModTarget::monoLow);
    for (auto* knob : { &width, &pan, &monoLow })
        addAndMakeVisible (knob);
}

void SpatialPanel::showModulation (const Modulation& modulation, const MovedTargets& moved)
{
    width.showModulation (modulation, moved);
    pan.showModulation (modulation, moved);
    monoLow.showModulation (modulation, moved);
}

void SpatialPanel::resized() { placeKnobs (*this, { &width, &pan, &monoLow }); }

void SpatialPanel::advance (const Reading& now)
{
    const auto before = std::pair { shownWidth, shownPan };
    const bool hadSparks = ! sparks.all().empty();
    sparks.advance (now);
    glide (shownWidth, now.width, now.seconds, 0.08f);
    glide (shownPan, now.pan, now.seconds, 0.08f);
    if (hadSparks || ! sparks.all().empty() || std::abs (shownWidth - before.first) + std::abs (shownPan - before.second) > 0.0005f)
        repaint (0, 50, getWidth(), 130);
}

void SpatialPanel::paint (juce::Graphics& g)
{
    drawPanel (g, *this);
    const juce::Point centre { 0.5f * static_cast<float> (getWidth()), 170.0f };
    constexpr float radius = 108.0f;
    constexpr float speaker = 0.7f;    // the angle of a sound that is on one side only. WIDTH goes up to twice as far.
    constexpr float edge = 1.4f;

    const float half = juce::jmax (0.03f, speaker * shownWidth * (1.0f - std::abs (shownPan))), axis = speaker * shownPan;
    juce::Path fan;
    fan.addPieSegment (juce::Rectangle<float> { 2.0f * radius, 2.0f * radius }.withCentre (centre), juce::jmax (-edge, axis - half), juce::jmin (edge, axis + half), 0.0f);
    g.setColour (colour::accentFill.withAlpha (0.6f));
    g.fillPath (fan);

    juce::Path arcs;
    for (const float part : { 0.4f, 0.7f, 1.0f })
        arcs.addCentredArc (centre.x, centre.y, part * radius, part * radius, 0.0f, -edge, edge, true);
    g.setColour (colour::strongLine);
    g.strokePath (arcs, juce::PathStrokeType { 1.2f });

    for (const auto& spark : sparks.all())
    {
        const float angle = juce::jlimit (-edge, edge, speaker * spark.grain.pan);
        const float size = 4.0f + 4.0f * spark.grain.level;
        g.setColour (colour::accent.withAlpha (glowAt (spark.age, 0.35f)));
        g.fillEllipse (juce::Rectangle<float> { size, size }.withCentre (centre.getPointOnCircumference (radius * (0.3f + 0.65f * scattered (spark.number)), angle)));
    }
    g.setColour (colour::ink);
    g.fillEllipse (juce::Rectangle<float> { 7.0f, 7.0f }.withCentre (centre));
}

AdvView::AdvView (NebulaProcessor& p, MenuLook& menuLook, LfoLinks& links)
    : processor (p), in ("IN", p.parameter (id::inLevel)), out ("OUT", p.parameter (id::outLevel)), grain (p), position (p, menuLook),
      algorithm (p, menuLook), modulation (p, menuLook, links), spatial (p)
{
    for (auto* c : std::initializer_list<juce::Component*> { &in, &grain, &position, &algorithm, &modulation, &spatial, &out })
        addAndMakeVisible (c);
    reading.grains.reserve (VisualFeed::grainCapacity);
}

AdvView::~AdvView() { processor.visualFeed().closeGrains(); }

void AdvView::visibilityChanged()
{
    if (isVisible())
        processor.visualFeed().openGrains();
    else
        processor.visualFeed().closeGrains();
}

void AdvView::setSynced (bool synced)
{
    grain.setSynced (synced);
    position.setSynced (synced);
    algorithm.setSynced (synced);
    modulation.setSynced (synced);
}

void AdvView::showModulation (const Modulation& m, const MovedTargets& movedByLfo)
{
    shifts = m;
    // TEXTURE adds to SPREAD, JITTER and RANGE, so their marks show the sum.
    auto shown = m;
    auto moved = movedByLfo;
    const float texture = juce::jlimit (0.0f, 1.0f, processor.settings().texture + m.texture);
    shown.spread += texture;
    shown.jitter += texture;
    for (const auto target : { ModTarget::spread, ModTarget::jitter, ModTarget::range })
        moved[static_cast<std::size_t> (target)] |= texture > 0.0f;
    rangeIsMoved = moved[static_cast<std::size_t> (ModTarget::range)];
    grain.showModulation (shown, moved);
    position.showModulation (shown, moved);
    algorithm.showModulation (shown, moved);
    spatial.showModulation (shown, moved);
}

void AdvView::showLinks() { modulation.showLinks (processor.parameter (id::algorithm).getCurrentValueAsText().toUpperCase()); }

void AdvView::advance (float seconds)
{
    auto& feed = processor.visualFeed();
    const auto settings = processor.settings();
    const auto processed = feed.timesProcessed();
    secondsWithoutSound = std::exchange (lastProcessed, processed) != processed ? 0.0f : secondsWithoutSound + seconds;
    const bool running = secondsWithoutSound < 0.2f && processed > 0;

    reading.seconds = seconds;
    reading.shape = juce::jlimit (-1.0f, 1.0f, settings.shape + shifts.shape);
    reading.width = juce::jlimit (0.0f, 2.0f, settings.width + shifts.width);
    reading.pan = juce::jlimit (-1.0f, 1.0f, settings.pan + shifts.pan);
    reading.zone = feed.zone();
    if (running)
    {
        reading.grainMs = feed.grainMs();
        reading.overlap = feed.grainOverlap();
        // From -54 dB to -6 dB.
        reading.level = juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (feed.level(), -100.0f) + 54.0f) / 48.0f);
    }
    else
    {
        const double quarter = reading.zone.secondsPerQuarter;
        const auto inSeconds = [&] (NoteLength note, float ms) { return settings.sync ? note.inQuarters (4.0) * quarter : 0.001 * ms; };
        const double length = juce::jlimit (0.005, 4.0, inSeconds (settings.sizeNote, settings.sizeMs));
        reading.grainMs = static_cast<float> (1000.0 * length);
        reading.overlap = settings.sync ? static_cast<float> (length / juce::jmax (0.001, inSeconds (settings.densityNote, 0.0f))) : settings.density;
        reading.zone.start = static_cast<float> (inSeconds (settings.positionNote, settings.positionMs));
        reading.zone.length = static_cast<float> (inSeconds (settings.rangeNote, settings.rangeMs));
        reading.level = 0.0f;
    }
    const auto peaks = feed.readPeaks (reading.peaks);
    reading.hasNewPeaks = std::exchange (lastPeaks, peaks) != peaks;
    reading.grains.resize (VisualFeed::grainCapacity);
    reading.grains.resize (static_cast<std::size_t> (feed.readPlainGrains (reading.grains.data(), VisualFeed::grainCapacity)));

    grain.advance (reading);
    position.advance (reading, rangeIsMoved && running);
    spatial.advance (reading);
    algorithm.showSatellites (feed.satellites());
    algorithm.showImages (feed.images());
    modulation.showCycles (feed.algorithm().lfoCycles);
}

std::vector<juce::Rectangle<float>> AdvView::panels() const
{
    std::vector<juce::Rectangle<float>> places;
    for (const auto* panel : std::initializer_list<const juce::Component*> { &grain, &position, &algorithm, &modulation, &spatial })
        places.push_back (panel->getBounds().toFloat());
    return places;
}

void AdvView::resized()
{
    in.setBounds (56 - LevelBar::width / 2, 88, LevelBar::width, LevelBar::height);
    out.setBounds (1384 - LevelBar::width / 2, 88, LevelBar::width, LevelBar::height);
    grain.setBounds (92, 92, 590, 256);
    position.setBounds (696, 92, 652, 256);
    algorithm.setBounds (92, 362, 409, 328);
    modulation.setBounds (515, 362, 409, 328);
    spatial.setBounds (938, 362, 410, 328);
}

} // namespace nebula::ui
