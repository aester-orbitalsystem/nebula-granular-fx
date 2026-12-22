#pragma once

#include "Panel.h"

namespace nebula::ui
{

// Logo, name, the current preset, SYNC, MAIN, ADV and settings.
class Header final : public juce::Component
{
public:
    explicit Header (NebulaProcessor&);
    void resized() override;
    void paint (juce::Graphics&) override;

    // The preset is shown in MAIN only. Hints then take the place of the line below its name.
    void showPresets (bool);
    void setPreset (const juce::String& name, const juce::String& artist, bool changed);
    void setSaving (bool);
    void setOpacity (float controls, float logo);

    AboutButton about;
    ChevronButton previous { "Previous preset", false }, next { "Next preset", true };
    PresetNameButton preset;
    SaveButton save;
    NavButton sync, main { "MAIN" }, adv { "ADV" };
    SettingsButton settings;

    // One line beside SYNC, or nothing. In MAIN it goes below the preset's name.
    void showHint (const juce::String&);
    const juce::String& shownHint() const { return hint; }
    bool isShowingOwnHint() const { return about.isOver() || sync.isOver() || main.isOver() || adv.isOver(); }
    juce::Rectangle<float> hintArea() const;   // in ADV
    static juce::Font hintFont() { return textFont (15.0f); }

private:
    bool isHintLong() const;
    void layOutPresets();

    NebulaProcessor& processor;
    juce::String hint;
    bool presetsShown = true;
    float opacity = 1.0f;   // of everything but the logo
};

class MainView final : public juce::Component
{
public:
    explicit MainView (NebulaProcessor&);
    void setSynced (bool);
    void showModulation (const Modulation&, const MovedTargets&);
    void resized() override;

private:
    juce::OwnedArray<Knob> knobs;
    FreezeButton freeze;
    MixSlider mix;
};

} // namespace nebula::ui
