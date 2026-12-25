#pragma once

#include "Panel.h"
#include "Presets.h"

namespace nebula::ui
{

// Logo, name, the current preset, SYNC, MAIN, ADV, FX and settings.
class Header final : public juce::Component
{
public:
    explicit Header (NebulaProcessor&);
    void resized() override;
    void paint (juce::Graphics&) override;

    // The preset is shown in MAIN only. Hints then take the place of the line below its name.
    void showPresets (bool);
    void setPreset (const Preset&, bool changed);
    void setSaving (bool);
    void setGoesBack (bool);   // the left arrow takes back a throw of RANDOM
    void setOpacity (float controls, float logo);

    AboutButton about;
    ChevronButton previous { "Previous preset", false }, next { "Next preset", true };
    PresetNameButton preset;
    SaveButton save;
    NavButton sync, main { "MAIN" }, adv { "ADV" }, fx { "FX" };
    std::array<NavButton*, 3> views() { return { &main, &adv, &fx }; }   // in the order of View
    SettingsButton settings;

    // One line beside SYNC, or nothing. In MAIN it goes below the preset's name.
    void showHint (const juce::String&);
    const juce::String& shownHint() const { return hint; }
    bool isShowingOwnHint() const { return about.isOver() || (canGoBack && previous.isOver()) || sync.isOver() || main.isOver() || adv.isOver() || fx.isOver(); }
    juce::Rectangle<float> hintArea() const;   // in ADV and FX
    static juce::Font hintFont() { return textFont (15.0f); }

private:
    bool isHintLong() const;
    void layOutPresets();

    NebulaProcessor& processor;
    juce::String hint;
    bool presetsShown = true;
    bool canGoBack = false;
    float opacity = 1.0f;   // of everything but the logo
};

// Sound comes in on the left and goes out on the right, in ADV and in FX.
class SideLevels final : public juce::Component
{
public:
    explicit SideLevels (NebulaProcessor&);
    void resized() override;

private:
    LevelBar in, out;
};

// PANIC and BYPASS, in the same place in every view.
class Corners final : public juce::Component
{
public:
    explicit Corners (NebulaProcessor&);
    void resized() override;

    CornerButton panic, bypass;
};

class MainView final : public juce::Component
{
public:
    explicit MainView (NebulaProcessor&);
    void setSynced (bool);
    void showModulation (const Modulation&, const MovedTargets&);
    void resized() override;

    DieButton random;

private:
    juce::OwnedArray<Knob> knobs;
    CornerButton freeze;
    MixSlider mix;
};

} // namespace nebula::ui
