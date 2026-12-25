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

const juce::Rectangle<float> spatialPicture { 20.0f, 44.0f, 368.0f, 146.0f };
float number (int i) { return static_cast<float> (i); }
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
    sparks.push_back ({ now.grains.back(), 0.0f, count++, now.level });
}

GrainPanel::GrainPanel (NebulaProcessor& p, const Reading& reading)
    : LockablePanel (p.locks, "GRAIN ENGINE"), now (reading), sizeRange (p.parameter (id::size)),
      shape ("SHAPE", p.parameter (id::shape), inSignedPercent, centred (panelKnob)),
      size ("SIZE", p.parameter (id::size), inMs, panelKnob),
      density ("DENSITY", p.parameter (id::density), asOverlap, panelKnob),
      spread ("SPREAD", p.parameter (id::spread), inPercent, panelKnob),
      jitter ("JITTER", p.parameter (id::jitter), inPercent, panelKnob),
      reverse ("REVERSE", p.parameter (id::reverse), inPercent, panelKnob)
{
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

juce::Rectangle<float> GrainPanel::picture() const { return { 220.0f, 18.0f, static_cast<float> (getWidth() - 220 - grid::padding), 96.0f }; }

float GrainPanel::widthOf (float ms) const
{
    const auto& r = sizeRange.getNormalisableRange();
    return (picture().getWidth() - 16.0f) * (0.15f + 0.65f * sizeRange.convertTo0to1 (juce::jlimit (r.start, r.end, ms)));
}

void GrainPanel::advance()
{
    sparks.advance (now);
    softShape.advance (now.seconds);
    if (shownMs <= 0.0f)
        shownMs = now.grainMs;
    glide (shownMs, now.grainMs, now.seconds, 0.08f);
    glide (shownPeak, windowPeak (softShape.value() / 100.0f, now.grainMs), now.seconds, 0.08f);
    glide (shownOverlap, now.overlap, now.seconds, 0.08f);
    glide (level, now.level, now.seconds, now.level > level ? 0.03f : 0.3f);
    run = std::fmod (run + now.seconds / 0.9f, 1.5f);
    repaint (picture().expanded (Light::room).getSmallestIntegerContainer());
}

// One of the threads that fill a grain. They get lower towards the inside, from 0 at the outline.
void GrainPanel::drawWindow (float from, float width, float peak, float height, float inside, const LightAt& lightAt, const Light::Widths& widths)
{
    constexpr int pieces = 44;
    Grain grain;
    grain.peak = peak;
    light.addThread (pieces, widths, [&] (int i)
    {
        // As many points before the peak as after it, so a sharp attack stays sharp.
        const float part = 2.0f * number (i) / pieces, along = part < 1.0f ? part * peak : peak + (part - 1.0f) * (1.0f - peak);
        const float window = i == 0 || i == pieces ? 0.0f : grain.window (along);
        const juce::Point at { from + width * (0.5f + (along - 0.5f) * (1.0f - 0.16f * inside)),
                               picture().getHeight() - 6.0f - height * window * (1.0f - 0.8f * inside) + 1.1f * inside * std::sin (9.0f * along - 0.8f * now.time + 9.0f * inside) };
        const auto [tint, shine, opacity] = lightAt (along, window);
        return Light::point (at, tint, shine, opacity);
    });
}

void GrainPanel::paint (juce::Graphics& g)
{
    LockablePanel::paint (g);
    const auto area = picture();
    const float bottom = area.getHeight() - 6.0f, tall = area.getHeight() - 18.0f;
    light.open (g, area.getWidth(), area.getHeight());
    light.addThread (40, Light::usualWidths, [&] (int i)
    {
        const float e = number (i) / 40.0f;
        return Light::point ({ 4.0f + (area.getWidth() - 8.0f) * e, bottom }, 0.5f, 0.12f, 0.5f * std::sin (juce::MathConstants<float>::pi * e));
    });
    if (shownMs > 0.0f)
    {
        const float width = widthOf (shownMs), middle = 0.5f * (area.getWidth() - width);

        // Every spark takes the next free place around the grain in the middle. The places are as far apart as the
        // starts are, and none reaches past the picture.
        const float apart = width / std::pow (juce::jmax (0.2f, shownOverlap), 0.65f), room = area.getWidth() - 16.0f;
        const int each = juce::jlimit (0, 8, static_cast<int> (0.5f * (room - width) / apart));
        if (each > 0)
            for (const auto& spark : sparks.all())
            {
                const int turn = spark.number % (2 * each);
                const float from = middle + apart * number (turn < each ? turn - each : turn - each + 1);
                const float own = juce::jmin (widthOf (1000.0f * spark.grain.seconds), area.getWidth() - 8.0f - from);
                const float height = tall * juce::jmin (1.0f, 1.2f * spark.loudness) * spark.grain.level;
                const float fade = juce::jmin (1.0f, spark.age / 0.05f) * std::pow (1.0f - spark.age / 0.9f, 1.5f) * now.presence;
                const float peak = windowPeak (softShape.value() / 100.0f, 1000.0 * spark.grain.seconds);
                for (int k = 0; k < 3; ++k)
                    drawWindow (from, own, peak, height * (1.0f - 0.1f * number (k)), 0.0f, [&] (float along, float) -> std::array<float, 3>
                    {
                        const float played = spark.grain.backwards ? 1.0f - along : along;
                        const float passing = std::exp (-juce::square ((played - spark.age / 0.5f) / 0.2f));
                        return { spark.grain.backwards ? 0.05f : 0.62f, 0.15f + 0.5f * passing, fade * (0.5f - 0.15f * number (k)) };
                    }, Light::usualWidths);
            }

        // The grain itself, with threads inside it, and a light that runs along it as it plays.
        for (int k = 0; k < 9; ++k)
        {
            const float inside = number (k) / 9.0f, loud = juce::jmax (now.overall, 0.6f * level) * now.presence;
            drawWindow (middle, width, shownPeak, tall, inside, [&] (float along, float window) -> std::array<float, 3>
            {
                const float passing = std::exp (-juce::square ((along - run + 0.2f) / 0.16f));
                return { 0.35f + 0.4f * window, juce::jlimit (0.0f, 1.0f, (k > 0 ? 0.12f : 0.46f) + (0.18f + 0.2f * (1.0f - inside)) * passing * loud + 0.12f * loud),
                         k > 0 ? (1.0f - inside) * (0.25f + 0.45f * loud) : 0.9f };
            }, k > 0 ? Light::usualWidths : Light::Widths { 1.6f, 3.0f, 7.0f });
        }
    }
    light.draw (g, area);
}

PositionPanel::PositionPanel (NebulaProcessor& p, const Reading& reading)
    : LockablePanel (p.locks, "POSITION"), now (reading), scale (p.parameter (id::position)),
      position ("POSITION", p.parameter (id::position), inMs, panelKnob),
      range ("RANGE", p.parameter (id::range), inMs, panelKnob),
      roam ("ROAM", p.parameter (id::roam), inPercent, panelKnob),
      stretch ("STRETCH", p.parameter (id::stretch), inPercent, panelKnob),
      stretchTime ("RETURN", p.parameter (id::stretchTime), inMs, panelKnob),
      memory ("MEMORY", p.parameter (id::memory), inPercent, panelKnob),
      freeze ("FREEZE", p.parameter (id::freezeMode)),
      freezeStart ("START", p.parameter (id::freezeStart)),
      freezeLength ("LENGTH", p.parameter (id::freezeLength))
{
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
    // From the first ring to the fourth. The picture has the place above the last two.
    freeze.setBounds (grid::padding, grid::secondBox, 140, grid::boxHeight);
    freezeStart.setBounds (freeze.getRight() + grid::gap, grid::secondBox, 108, grid::boxHeight);
    freezeLength.setBounds (freezeStart.getRight() + grid::gap, grid::secondBox, 108, grid::boxHeight);
}

juce::Rectangle<float> PositionPanel::picture() const { return { 420.0f, 20.0f, static_cast<float> (getWidth() - 420 - grid::padding), 96.0f }; }

// The past is on the left and now on the right, as in the nebula. Counted from the left of the picture.
float PositionPanel::placeOf (float seconds) const
{
    const float width = picture().getWidth();
    return width - 8.0f - (width - 16.0f) * scale.convertTo0to1 (juce::jlimit (0.0f, scale.getNormalisableRange().end, 1000.0f * seconds));
}

void PositionPanel::advance (bool rangeIsMoved)
{
    // The engine knows what TEXTURE and the LFOs add.
    range.showLive (rangeIsMoved ? placeOfSeconds (range.parameter(), synced, now.zone.length, now.zone.secondsPerQuarter) : -1.0f);
    sparks.advance (now);
    // Shorter than for the other pictures, because LFOs and ROAM are already in these.
    zoneStart.advance (now.zone.start, now.seconds, 0.04f);
    zoneLength.advance (now.zone.length, now.seconds, 0.04f);
    repaint (picture().expanded (Light::room).getSmallestIntegerContainer());
}

void PositionPanel::paint (juce::Graphics& g)
{
    LockablePanel::paint (g);
    for (const auto* box : { &freeze, &freezeStart, &freezeLength })
        drawBoxName (g, *box);
    const auto area = picture();
    const float middle = 0.5f * area.getHeight(), right = placeOf (zoneStart.now()), left = juce::jmin (right - 6.0f, placeOf (zoneStart.now() + zoneLength.now()));
    constexpr float tall = 38.0f;
    const auto lit = juce::Rectangle<float>::leftTopRightBottom (juce::jmax (-6.0f, left - 14.0f), middle - tall - 4.0f, right, middle + tall + 4.0f) + area.getPosition();
    const juce::Colour violet { 0xff9664f0 };
    juce::ColourGradient veil (violet.withAlpha (0.0f), lit.getX(), 0.0f, violet.withAlpha (0.3f), lit.getRight(), 0.0f, false);
    veil.addColour (0.3, violet.withAlpha (0.17f));
    g.setGradientFill (veil);
    g.fillRect (lit);

    light.open (g, area.getWidth(), area.getHeight());
    // Where a line is on the scale, and how much time it stands for.
    const auto secondsAt = [&] (float x) { return 0.001f * scale.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, (area.getWidth() - 8.0f - x) / (area.getWidth() - 16.0f))); };
    const auto lines = static_cast<int> ((area.getWidth() - 16.0f) / 4.0f);
    for (int i = 0; i < lines; ++i)
    {
        const float x = area.getWidth() - 8.0f - 4.0f * number (i) - 3.0f;
        const auto first = juce::jlimit (0, VisualFeed::numPeaks - 1, static_cast<int> (secondsAt (x + 2.0f) * VisualFeed::peaksPerSecond));
        const auto last = juce::jlimit (first + 1, VisualFeed::numPeaks, static_cast<int> (std::ceil (secondsAt (x - 2.0f) * VisualFeed::peaksPerSecond)));
        const float loudest = std::pow (juce::jmin (1.0f, *std::max_element (now.peaks.begin() + first, now.peaks.begin() + last)), 0.6f);
        const float isRead = juce::jlimit (0.0f, 1.0f, (x - left + 7.0f) / 7.0f) * juce::jlimit (0.0f, 1.0f, (right + 5.0f - x) / 5.0f);
        light.addThread (8, { 1.6f, 2.4f, 4.5f }, [&] (int k)
        {
            const float up = 0.25f * number (k) - 1.0f, inner = 1.0f - std::abs (up);
            return Light::point ({ x, middle + juce::jmax (1.0f, tall * loudest) * up }, 0.3f + 0.45f * isRead * inner,
                                 (0.2f + 0.42f * isRead * (0.35f + 0.65f * loudest) * (0.3f + 0.7f * now.presence)) * (0.45f + 0.55f * inner), (0.5f + 0.5f * isRead) * (0.45f + 0.55f * inner));
        });
    }
    light.addThread (16, { 1.6f, 2.6f, 5.0f }, [&] (int k)
    {
        const float e = number (k) / 16.0f;
        return Light::point ({ right, middle + (tall + 4.0f) * (2.0f * e - 1.0f) }, 0.6f, 0.8f, 0.26f + 0.42f * std::sin (juce::MathConstants<float>::pi * e));
    });
    // A grain moves on a little while it goes out.
    for (const auto& spark : sparks.all())
    {
        const float fade = juce::jmin (1.0f, spark.age / 0.04f) * std::pow (1.0f - spark.age / 0.55f, 1.6f) * juce::jmin (1.0f, 2.0f * spark.loudness);
        const float from = placeOf (spark.grain.delaySeconds), moved = 14.0f * spark.age, y = middle + (scattered (spark.number) - 0.5f) * tall * 1.4f;
        light.addThread (5, Light::usualWidths, [&] (int k) { return Light::point ({ from + moved * number (k) / 5.0f, y }, 0.55f, 0.5f, 0.8f * fade * number (k) / 5.0f); });
        light.addLamp ({ from + moved, y }, 8.0f, { 190.0f, 124.0f, 255.0f }, 0.5f * fade);
        light.addLamp ({ from + moved, y }, 3.0f, { 240.0f, 230.0f, 255.0f }, 0.95f * fade);
    }
    light.draw (g, area);
}

void GrainPanel::showTexture (float amount)
{
    const auto show = [&] (Knob& knob, const char* hint)
    {
        const float before = knob.proportion(), after = juce::jmin (1.0f, before + amount);
        const bool adds = after - before > 0.004f;
        knob.showAdded (adds ? after : -1.0f, adds ? hint + juce::String (". TEXTURE adds ") + inPercent (100.0f * (after - before)) : juce::String {});
    };
    show (spread, "Scatters the grains from left to right");
    show (jitter, "Makes the grains uneven");
}

void PositionPanel::showTexture (double own, double seconds, double secondsPerQuarter)
{
    const auto& p = range.parameter();
    const bool adds = seconds >= 0.0005;
    range.showAdded (adds ? placeOfSeconds (p, synced, own + seconds, secondsPerQuarter) : -1.0f,
                     adds ? "Picks from a wider stretch of the past. TEXTURE adds " + inMs (static_cast<float> (1000.0 * seconds)) : juce::String {});
}

SpatialPanel::SpatialPanel (NebulaProcessor& p, const Reading& reading)
    : LockablePanel (p.locks, "SPATIAL"), width ("WIDTH", p.parameter (id::width), inPercent, panelKnob),
      pan ("PAN", p.parameter (id::pan), asPan, centred (panelKnob)),
      monoLow ("MONO LOW", p.parameter (id::monoLow), asCutoff, panelKnob),
      cleanLow ("CLEAN LOW", p.parameter (id::cleanLowOn)), cleanLowHz ("CLEAN LOW FREQUENCY", p.parameter (id::cleanLow), asFrequency), now (reading)
{
    for (auto* c : std::initializer_list<juce::Component*> { &cleanLow, &cleanLowHz })
        addAndMakeVisible (c);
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

void SpatialPanel::resized()
{
    placeKnobs (*this, { &width, &pan, &monoLow });
    // On the line of the title.
    cleanLow.setBounds (208, grid::titleAxis - 13, 116, 26);
    cleanLowHz.setBounds (getWidth() - grid::padding - 60, grid::titleAxis - 13, 60, 26);
}

void SpatialPanel::advance()
{
    sparks.advance (now);
    for (auto* control : { &softWidth, &softPan, &softMono, &softClean })
        control->advance (now.seconds);
    cleanIsOn.advance (cleanLow.getToggleState() ? 1.0f : 0.0f, now.seconds, SoftControl::usual);
    cleanLowHz.setAlpha (cleanLow.getToggleState() ? 1.0f : 0.5f);
    repaint (spatialPicture.expanded (Light::room).getSmallestIntegerContainer());
}

void SpatialPanel::paint (juce::Graphics& g)
{
    LockablePanel::paint (g);
    const float w = spatialPicture.getWidth(), h = spatialPicture.getHeight(), deep = h - 18.0f;
    const juce::Point listener { 0.5f * w, h - 9.0f };
    const float axis = 2.0f * softPan.now() - 1.0f, half = juce::jmax (0.02f, 2.0f * softWidth.now() * (1.0f - std::abs (axis))), mono = softMono.now();
    const float dim = juce::jmin (1.0f, 0.2f + 2.0f * half);
    // side is -1 for the left speaker, 1 for the right one and up to 2 beyond them. far is 0 at the listener and 1 at the back.
    const auto placeAt = [&] (float side, float far) -> juce::Point<float>
    {
        const float bent = std::copysign (std::pow (juce::jmin (1.0f, 0.5f * std::abs (side)), 0.72f), side);
        return { listener.x + bent * (0.5f * w - 8.0f) * std::pow (far, 0.72f), listener.y - deep * far * (1.0f - 0.42f * bent * bent * far) };
    };
    constexpr int pieces = 26;
    light.open (g, w, h);

    // The two sides of the room, blue on the left and pink on the right, and a few threads between them.
    for (const float side : { -1.0f, 1.0f })
        for (int k = 0; k < 9; ++k)
        {
            const float out = 1.0f - 0.0375f * std::pow (number (k), 1.25f), shorter = 0.97f - 0.015f * number (k % 3);
            light.addThread (pieces, Light::usualWidths, [&] (int i)
            {
                const float far = number (i) / pieces, level = now.bands.softly ((3 * k + 4) % fx::numBands, 2.0f + 34.0f * far, 8.0f);
                return Light::point (placeAt (axis + side * half * (out + 0.02f * std::sin (5.0f * far - 0.55f * now.time + number (k)) * far), far * shorter), 0.42f + 0.16f * side,
                                     juce::jmin (1.0f, 0.2f + 0.6f * level), 1.05f * dim * (1.0f - number (k) / 9.5f) * juce::jmin (1.0f, 4.0f * far) * std::pow (1.0f - far, 0.45f));
            });
        }
    for (int k = 1; k < 16; ++k)
        light.addThread (16, Light::usualWidths, [&] (int i)
        {
            const float far = number (i) / 16.0f;
            return Light::point (placeAt (axis + 0.82f * half * (number (k) / 8.0f - 1.0f) + 0.03f * half * std::sin (4.0f * far + 2.0f * number (k) - 0.55f * now.time) * far, 0.94f * far),
                                 0.45f, 0.1f, 0.8f * dim * juce::jmin (1.0f, 3.0f * far) * (1.0f - far));
        });

    // The lows that CLEAN LOW leaves alone: still water at the listener's feet, held between the two sides of the room.
    // The grains and MONO LOW begin above it.
    const float clean = cleanIsOn.now(), shore = clean * (0.1f + 0.3f * softClean.now());
    if (clean > 0.01f)
    {
        // Where a side of the room crosses a height: placeAt solved for far.
        const auto wallAt = [&] (float side, float up)
        {
            const float bent = std::pow (juce::jmin (1.0f, 0.5f * std::abs (side)), 0.72f), curve = 0.42f * bent * bent;
            return placeAt (side, 2.0f * up / (1.0f + std::sqrt (1.0f - 4.0f * curve * up))).x;
        };
        for (int k = 1; k <= 8; ++k)
        {
            const float up = shore * number (k) / 8.0f, left = wallAt (axis - half, up), right = wallAt (axis + half, up);
            light.addThread (pieces, Light::usualWidths, [&] (int i)
            {
                const float across = number (i) / pieces, side = 2.0f * across - 1.0f;
                return Light::point ({ left + (right - left) * across, listener.y - deep * up }, 0.0f, 0.18f + 0.1f * number (k),
                                     clean * (k == 8 ? 0.5f : 0.3f) * (1.0f - side * side * side * side));
            });
        }
    }

    // The lows that MONO LOW keeps in the middle.
    if (const float beam = juce::jmin (1.0f, 12.0f * mono); beam > 0.01f)
        for (int k = 0; k < 7; ++k)
        {
            const float off = number (k - 3) / 3.0f;
            light.addThread (pieces, Light::usualWidths, [&] (int i)
            {
                const float far = number (i) / pieces;
                return Light::point (placeAt (axis + off * (0.015f + 0.075f * mono) * (1.0f + 0.3f * std::sin (5.0f * far - 0.8f * now.time + number (k))), far * (0.42f + 0.5f * mono)), 0.0f,
                                     juce::jmin (1.0f, 0.2f + 0.75f * now.bands.softly (k % 6, 2.0f + 20.0f * far, 6.0f)),
                                     beam * (0.46f + 0.34f * mono) * (shore > 0.0f ? juce::jlimit (0.0f, 1.0f, 12.0f * (far - shore)) : juce::jmin (1.0f, 6.0f * far)) * std::pow (1.0f - juce::jmax (0.0f, far - shore) / (1.0f - shore), 0.8f) * (1.0f - 0.5f * std::abs (off)));
            });
        }

    // A grain is a light at its own place, with a short thread back to the listener.
    for (const auto& spark : sparks.all())
    {
        const float level = juce::jmin (1.0f, 1.2f * spark.loudness * spark.grain.level);
        if (level < 0.06f)
            continue;
        const float lowest = juce::jmax (0.3f, shore + 0.08f), far = lowest + (0.93f - lowest) * scattered (spark.number), tint = 0.5f + 0.28f * (2.0f * scattered (3 * spark.number + 1) - 1.0f);
        const float fade = spark.age < 0.03f ? spark.age / 0.03f : std::pow (1.0f - (spark.age - 0.03f) / 0.92f, 1.7f);
        const float back = juce::jmin (far - juce::jmax (0.06f, shore), 0.8f * spark.age);
        light.addThread (10, { 1.0f, 2.4f, 5.0f }, [&] (int i)
        {
            const float e = number (i) / 10.0f;
            return Light::point (placeAt (spark.grain.pan, far - back * e), tint, fade * level * (1.0f - e), 0.55f * fade * std::pow (1.0f - e, 1.4f));
        });
        const auto at = placeAt (spark.grain.pan, far);
        light.addLamp (at, 9.0f + 8.0f * level, Light::colourOf (tint, 0.0f), fade * (0.26f + 0.4f * level) * (0.45f + 0.55f * dim));
        light.addLamp (at, 3.6f + 2.2f * level, Light::colourOf (tint, 0.72f), fade * (0.7f + 0.3f * level));
    }
    light.addLamp (listener, 15.0f + 6.0f * now.overall, { 150.0f, 104.0f, 255.0f }, 0.28f + 0.2f * now.overall);
    light.addLamp (listener, 4.4f, { 240.0f, 232.0f, 255.0f }, 0.85f);
    light.draw (g, spatialPicture);
}

AdvView::AdvView (NebulaProcessor& p, LfoLinks& links)
    : processor (p), grain (p, reading), position (p, reading),
      algorithm (p, reading), modulation (p, links), spatial (p, reading)
{
    for (auto* c : std::initializer_list<juce::Component*> { &grain, &position, &algorithm, &modulation, &spatial })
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
    // TEXTURE adds to SPREAD, JITTER and RANGE. An arc shows how much, and the marks of the LFOs show the sum.
    auto shown = m;
    const auto& moved = movedByLfo;
    const auto settings = processor.settings();
    const float texture = juce::jlimit (0.0f, 1.0f, settings.texture + m.texture);
    shown.spread += texture;
    shown.jitter += texture;
    grain.showTexture (texture);
    const double quarter = static_cast<double> (processor.visualFeed().zone().secondsPerQuarter);
    position.showTexture (settings.sync ? settings.rangeNote.inQuarters (4.0) * quarter : 0.001 * static_cast<double> (settings.rangeMs),
                          settings.sync ? textureStepsBack (texture) * settings.densityNote.inQuarters (4.0) * quarter : textureSeconds (texture), quarter);
    rangeIsMoved = moved[static_cast<std::size_t> (ModTarget::range)];
    grain.showModulation (shown, moved);
    position.showModulation (shown, moved);
    algorithm.showModulation (shown, moved);
    spatial.showModulation (shown, moved);
}

void AdvView::showLinks() { modulation.showLinks(); }

void AdvView::advance (float seconds)
{
    auto& feed = processor.visualFeed();
    const auto settings = processor.settings();
    const auto processed = feed.timesProcessed();
    secondsWithoutSound = std::exchange (lastProcessed, processed) != processed ? 0.0f : secondsWithoutSound + seconds;
    const bool running = secondsWithoutSound < 0.2f && processed > 0;
    reading.running = running;
    reading.seconds = seconds;
    elapsed = std::fmod (elapsed + seconds, 20.0 * juce::MathConstants<double>::twoPi);
    reading.time = static_cast<float> (elapsed);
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
    feed.readPeaks (reading.peaks);
    reading.grains.resize (VisualFeed::grainCapacity);
    reading.grains.resize (static_cast<std::size_t> (feed.readPlainGrains (reading.grains.data(), VisualFeed::grainCapacity)));

    const auto heard = feed.heard();
    reading.bands.advance (running ? heard.grains : fx::noBands, seconds);
    for (std::size_t i = 0; i < reading.satellites.size(); ++i)
        reading.satellites[i].advance (running ? heard.satellites[i] : fx::noBands, seconds);
    reading.overall = reading.bands.overall();
    reading.presence += (1.0f - std::exp (-2.5f * seconds)) * (juce::jmin (1.0f, 8.0f * reading.overall) - reading.presence);
    reading.algorithm = feed.algorithm();
    reading.images = feed.images();
    reading.forms = heard.images;

    grain.advance();
    position.advance (rangeIsMoved && running);
    spatial.advance();
    algorithm.advance();
}

void AdvView::advanceLfos (float seconds) { modulation.advance (processor.visualFeed().algorithm(), seconds); }

std::vector<juce::Rectangle<float>> AdvView::panels() const
{
    std::vector<juce::Rectangle<float>> places;
    for (const auto* panel : std::initializer_list<const juce::Component*> { &grain, &position, &algorithm, &modulation, &spatial })
        places.push_back (panel->getBounds().toFloat());
    return places;
}

void AdvView::resized()
{
    grain.setBounds (grid::columnX (0), grid::top, grid::columnsWidth (6), grid::upperHeight);
    position.setBounds (grid::columnX (6), grid::top, grid::columnsWidth (6), grid::upperHeight);
    int first = 0;
    for (auto* panel : std::initializer_list<juce::Component*> { &algorithm, &modulation, &spatial })
    {
        panel->setBounds (grid::columnX (first), grid::lowerY, grid::columnsWidth (4), grid::lowerHeight);
        first += 4;
    }
}

} // namespace nebula::ui
