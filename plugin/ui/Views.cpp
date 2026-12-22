#include "Views.h"

#include "Formats.h"

namespace nebula::ui
{

Header::Header (NebulaProcessor& p) : sync ("SYNC", &p.parameter (id::sync)), processor (p)
{
    for (auto* button : std::initializer_list<PushButton*> { &previous, &preset, &next, &save, &sync, &main, &adv, &settings })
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
    adv.onHover = [this] (bool over) { showHint (over ? "Every setting of the grains, the algorithm and the output" : ""); };
}

void Header::showHint (const juce::String& text)
{
    if (std::exchange (hint, text) == text)
        return;
    layOutPresets();
    repaint();
}

// A hint too long for the line below the preset's name takes the whole place of the presets for a moment.
bool Header::isHintLong() const
{
    return juce::GlyphArrangement::getStringWidth (hintFont(), hint) > static_cast<float> (preset.getWidth()) - 24.0f;
}

void Header::layOutPresets()
{
    const bool isLong = isHintLong();
    preset.setHint (isLong ? juce::String {} : hint);
    for (auto* button : std::initializer_list<PushButton*> { &previous, &preset, &next, &save })
        button->setVisible (presetsShown && ! isLong);
}

juce::Rectangle<float> Header::hintArea() const
{
    return getLocalBounds().toFloat().withRight (static_cast<float> (sync.getX()) - 16.0f).withLeft (440.0f);
}

void Header::showPresets (bool shouldShow)
{
    presetsShown = shouldShow;
    layOutPresets();
    repaint();
}

void Header::setPreset (const juce::String& name, const juce::String& artist, bool changed)
{
    preset.setPreset (name, name.isEmpty() ? juce::String {} : artist.isEmpty() ? juce::String { "FACTORY" } : artist, changed);
    save.setChanged (changed);
}

void Header::setSaving (bool saving) { save.setToggleState (saving, juce::dontSendNotification); }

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
    const int middle = getHeight() / 2;
    previous.setBounds (juce::Rectangle<int> { 44, 44 }.withCentre ({ 520, middle }));
    next.setBounds (juce::Rectangle<int> { 44, 44 }.withCentre ({ 880, middle }));
    preset.setBounds (535, 0, 330, getHeight());
    save.setBounds (juce::Rectangle<int> { 72, 44 }.withCentre ({ 944, middle }));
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

    if (! presetsShown)
        drawText (g, hint, hintFont(), colour::muted, hintArea(), juce::Justification::centredRight);
    else if (isHintLong())
        drawText (g, hint, hintFont(), colour::muted, hintArea().withSizeKeepingCentre (560.0f, 40.0f).withCentre (preset.getBounds().toFloat().getCentre()));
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
        knobs[i]->setBounds (juce::roundToInt (236.0f + 242.5f * static_cast<float> (i)) - width / 2, 432 - static_cast<int> (link::room), width, knobs[i]->height());
    freeze.setBounds (150, 618, 150, 48);
    mix.setBounds (302, 612, 888 + MixSlider::nameWidth, 60);
}

} // namespace nebula::ui
