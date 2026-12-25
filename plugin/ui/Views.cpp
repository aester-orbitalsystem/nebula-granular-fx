#include "Views.h"

#include "Formats.h"
#include "Grid.h"
#include "RandomSound.h"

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
    previous.onHover = [this] (bool over) { if (canGoBack || ! over) showHint (over ? "Back to the previous sound" : ""); };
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
    return getLocalBounds().toFloat().withRight (static_cast<float> (sync.getX()) - 8.0f).withLeft (404.0f);
}

void Header::showPresets (bool shouldShow)
{
    presetsShown = shouldShow;
    layOutPresets();
    repaint();
}

void Header::setPreset (const Preset& p, bool changed)
{
    const bool isPlain = p.name.isEmpty() || p.isInit() || isRandomSound (p);
    preset.setPreset (p.name, isPlain ? juce::String {} : p.own ? juce::String { "USER" } : p.isFactory() ? juce::String { "FACTORY" } : p.artist, changed);
    save.setChanged (changed);
}

void Header::setGoesBack (bool goesBack) { canGoBack = goesBack; }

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

static constexpr int tabGap = 24;   // from a line to what is under a tab

void Header::resized()
{
    const int middle = getHeight() / 2;
    const auto place = [&] (juce::Component& c, int width, int centre) { c.setBounds (juce::Rectangle<int> { width, 44 }.withCentre ({ centre, middle })); };
    // From the right: the settings above OUT, a line at the edge of the panels, then the tabs. What is under a tab is 32 wider
    // than its name.
    place (settings, 44, grid::rightAxis);
    int edge = grid::right - tabGap;
    for (auto* button : { &fx, &adv, &main, &sync })
    {
        const int drawn = button->bestWidth() - 8;
        if (button == &sync)
            edge -= 2 * tabGap - 20;
        place (*button, button->bestWidth(), edge - drawn / 2);
        edge -= drawn + 20;
    }
    main.joinTo (adv);
    adv.joinTo (fx);
    place (save, 72, 878);
    place (previous, 44, 464);
    place (next, 44, 816);
    preset.setBounds (475, 0, 330, getHeight());
    about.setBounds (AboutButton::area);
}

void Header::paint (juce::Graphics& g)
{
    const float middle = 0.5f * static_cast<float> (getHeight());
    g.setColour (colour::strongLine.withMultipliedAlpha (opacity));
    for (const float x : { static_cast<float> (main.getX() + 4 - tabGap), static_cast<float> (grid::right - 1) })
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
    in.setBounds (grid::leftAxis - LevelBar::width / 2, grid::top - 4, LevelBar::width, LevelBar::height);
    out.setBounds (grid::rightAxis - LevelBar::width / 2, grid::top - 4, LevelBar::width, LevelBar::height);
}

// A button like PANIC, around an axis.
static void placeButton (juce::Component& button, int axis)
{
    button.setBounds (axis - CornerButton::width / 2, grid::buttonY - 6, CornerButton::width, CornerButton::height);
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
    placeButton (panic, grid::leftAxis);
    placeButton (bypass, grid::rightAxis);
}

MainView::MainView (NebulaProcessor& p) : freeze ("FREEZE", "M12 2v20M3.3 7l17.4 10M3.3 17L20.7 7M9 3.5l3 3 3-3M9 20.5l3-3 3 3M2.9 10.6L7 9.5 5.9 5.4M21.1 13.4L17 14.5l1.1 4.1M5.9 18.6L7 14.5l-4.1-1.1M18.1 5.4L17 9.5l4.1 1.1", 1.4f, &p.parameter (id::freeze)), mix (p.parameter (id::mix))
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
    addAndMakeVisible (random);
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
    constexpr int width = 140, apart = 240;
    for (int i = 0; i < knobs.size(); ++i)
        knobs[i]->setBounds (designWidth / 2 + (i - knobs.size() / 2) * apart - width / 2, 432 - static_cast<int> (link::room), width, knobs[i]->height());
    // RANDOM is below the first knob, FREEZE halfway from PANIC, and MIX as far from RANDOM and from BYPASS as they are from
    // each other.
    constexpr int randomAxis = designWidth / 2 - 2 * apart, freezeAxis = (grid::leftAxis + randomAxis) / 2, between = randomAxis - freezeAxis - grid::side;
    placeButton (freeze, freezeAxis);
    placeButton (random, randomAxis);
    const int from = randomAxis + grid::side / 2 + between - 6;   // the bar begins a little inside the control
    mix.setBounds (from, grid::buttonAxis - 30, grid::rightAxis - grid::side / 2 - between - from + 2, 60);   // letter spacing ends the name 2 early
}

} // namespace nebula::ui
