#pragma once

#include "Panel.h"

namespace nebula::ui
{

// Logo, name, SYNC, MAIN, ADV and settings.
class Header final : public juce::Component
{
public:
    explicit Header (NebulaProcessor&);
    void resized() override;
    void paint (juce::Graphics&) override;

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
