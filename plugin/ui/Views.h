#pragma once

#include "Controls.h"
#include "NebulaProcessor.h"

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
    void resized() override;
    void paint (juce::Graphics&) override;

private:
    juce::OwnedArray<Knob> knobs;
    FreezeButton freeze;
    MixSlider mix;
};

// One LFO: its curve and all its settings.
class LfoPanel final : public juce::Component
{
public:
    LfoPanel (NebulaProcessor&, int number, juce::LookAndFeel& menuLook);
    void setSynced (bool);
    void resized() override;
    void paint (juce::Graphics&) override;

private:
    void drawCurve (juce::Graphics&, juce::Rectangle<float>) const;

    ChoiceBox target, shape;
    Knob rate, depth, phase;
};

// For now ADV holds only what exists in the engine: the two LFOs.
class AdvView final : public juce::Component
{
public:
    AdvView (NebulaProcessor&, juce::LookAndFeel& menuLook);
    void setSynced (bool);
    void resized() override;

private:
    LfoPanel first, second;
};

} // namespace nebula::ui
