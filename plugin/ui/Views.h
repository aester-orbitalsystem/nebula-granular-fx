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

    ChevronButton previous { "Previous preset", false }, next { "Next preset", true };
    PresetNameButton preset;
    SaveButton save;
    NavButton sync, main { "MAIN" }, adv { "ADV" };
    SettingsButton settings;

private:
    void showHint (const juce::String&);

    NebulaProcessor& processor;
    juce::String hint;
};

class MainView final : public juce::Component
{
public:
    explicit MainView (NebulaProcessor&);
    void setSynced (bool);
    void showModulation (const Modulation&, const MovedTargets&);
    void resized() override;
    void paint (juce::Graphics&) override;

private:
    juce::OwnedArray<Knob> knobs;
    FreezeButton freeze;
    MixSlider mix;
};

} // namespace nebula::ui
