#include "Views.h"

#include "Formats.h"

namespace nebula::ui
{

Header::Header (NebulaProcessor& p) : sync ("SYNC", &p.parameter (id::sync)), processor (p)
{
    for (auto* button : std::initializer_list<PushButton*> { &about, &previous, &preset, &next, &save, &sync, &main, &adv, &fx, &settings })
        addAndMakeVisible (button);
    sync.onHover = [this] (bool over)
    {
        if (! over)
            return showHint ({});
        const double tempo = processor.hostTempo();
        const auto bpm = juce::String (tempo > 0.0 ? tempo : 120.0, 2).trimCharactersAtEnd ("0").trimCharactersAtEnd (".");
        showHint (sync.getToggleState() ? "Following the host at " + bpm + " BPM" : juce::String { "Lock SIZE, DENSITY and POSITION to the tempo" });
    };
    about.onHover = [this] (bool over) { showHint (over ? about.hasNews() ? "A new version is available" : "Version, feedback and licences" : ""); };
    main.onHover = [this] (bool over) { showHint (over ? "Essential controls" : ""); };
    adv.onHover = [this] (bool over) { showHint (over ? "Every setting of the grains, the algorithm and the output" : ""); };
    fx.onHover = [this] (bool over) { showHint (over ? "Effects that the sound goes through after the grains" : ""); };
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
    return getLocalBounds().toFloat().withRight (static_cast<float> (sync.getX()) - 8.0f).withLeft (424.0f);
}

void Header::showPresets (bool shouldShow)
{
    presetsShown = shouldShow;
    layOutPresets();
    repaint();
}

void Header::setPreset (const juce::String& name, const juce::String& artist, bool changed)
{
    preset.setPreset (name, name.isEmpty() || (artist.isEmpty() && name == initPreset().name) ? juce::String {} : artist.isEmpty() ? juce::String { "FACTORY" } : artist, changed);
    save.setChanged (changed);
}

void Header::setSaving (bool saving) { save.setToggleState (saving, juce::dontSendNotification); }

void Header::setOpacity (float controls, float logo)
{
    about.setAlpha (logo);
    if (std::abs (std::exchange (opacity, controls) - controls) <= 0.0f)
        return;
    for (auto* child : getChildren())
        if (child != &about)
            child->setAlpha (controls);
    repaint();
}

void Header::resized()
{
    const int middle = getHeight() / 2;
    const auto place = [&] (juce::Component& c, int width, int centre) { c.setBounds (juce::Rectangle<int> { width, 44 }.withCentre ({ centre, middle })); };
    place (settings, 44, 1380);
    place (fx, fx.bestWidth(), 1289);
    place (adv, adv.bestWidth(), 1205);
    place (main, main.bestWidth(), 1112);
    main.joinTo (adv);
    adv.joinTo (fx);
    place (sync, sync.bestWidth(), 988);
    place (save, 72, 893);
    place (previous, 44, 479);
    place (next, 44, 831);
    preset.setBounds (490, 0, 330, getHeight());
    about.setBounds (AboutButton::area);
}

void Header::paint (juce::Graphics& g)
{
    const float middle = 0.5f * static_cast<float> (getHeight());
    g.setColour (colour::strongLine.withMultipliedAlpha (opacity));
    for (const float x : { 1050.0f, 1339.0f })
        g.fillRect (x, middle - 16.0f, 1.0f, 32.0f);

    if (! presetsShown)
        drawText (g, hint, hintFont(), colour::muted.withMultipliedAlpha (opacity), hintArea(), juce::Justification::centredRight);
    else if (isHintLong())
        drawText (g, hint, hintFont(), colour::muted.withMultipliedAlpha (opacity), hintArea().withSizeKeepingCentre (560.0f, 40.0f).withCentre (preset.getBounds().toFloat().getCentre()));
}

SideLevels::SideLevels (NebulaProcessor& p) : in ("IN", p.parameter (id::inLevel)), out ("OUT", p.parameter (id::outLevel))
{
    addAndMakeVisible (in);
    addAndMakeVisible (out);
}

void SideLevels::resized()
{
    in.setBounds (56 - LevelBar::width / 2, 88, LevelBar::width, LevelBar::height);
    out.setBounds (1384 - LevelBar::width / 2, 88, LevelBar::width, LevelBar::height);
}

Corners::Corners (NebulaProcessor& p)
    : panic ("PANIC", "M12 2.5V14.5M12 20.6v.2", 2.8f), bypass ("BYPASS", "M12 1.5V10.5M6 5.4a8.8 8.8 0 1 0 12 0", 1.9f, &p.parameter (id::bypass))
{
    panic.setHelpText ("Stops all sound at once and lets go of FREEZE. Your settings stay");
    addAndMakeVisible (panic);
    addAndMakeVisible (bypass);
}

void Corners::resized()
{
    panic.setBounds (56 - CornerButton::width / 2, 612, CornerButton::width, CornerButton::height);
    bypass.setBounds (1384 - CornerButton::width / 2, 612, CornerButton::width, CornerButton::height);
}

MainView::MainView (NebulaProcessor& p) : freeze (p.parameter (id::freeze)), mix (p.parameter (id::mix))
{
    const auto add = [&] (const char* name, const juce::ParameterID& parameter, ValueControl::Format format, ModTarget target = ModTarget::off, Knob::Style style = {})
    {
        auto* knob = knobs.add (new Knob (name, p.parameter (parameter), std::move (format), style));
        knob->setModTarget (target);
        addAndMakeVisible (knob);
        return knob;
    };
    add ("SIZE", id::size, inMs, ModTarget::size)->setSyncedParameter (p.parameter (id::sizeNote));
    add ("DENSITY", id::density, asOverlap, ModTarget::density)->setSyncedParameter (p.parameter (id::densityNote));
    add ("POSITION", id::position, inMs, ModTarget::position)->setSyncedParameter (p.parameter (id::positionNote));
    add ("PITCH", id::pitch, inSemitones);
    add ("TEXTURE", id::texture, inPercent, ModTarget::texture, { .isTexture = true });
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
