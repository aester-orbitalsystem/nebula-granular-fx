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

using MovedTargets = std::array<bool, numModTargets>;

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

// What the grains are made of: their window, direction, memory and stretch, and what FREEZE does with them. One row across ADV.
class GrainPanel final : public juce::Component
{
public:
    GrainPanel (NebulaProcessor&, juce::LookAndFeel& menuLook);
    void setSynced (bool synced) { stretchTime.setSynced (synced); }
    void showModulation (const Modulation&, const MovedTargets&);
    void resized() override;
    void paint (juce::Graphics&) override;

private:
    Knob shape, reverse, memory, stretch, stretchTime;
    ChoiceBox freeze;
};

// The ORBITAL algorithm in use and its settings.
class AlgorithmPanel final : public juce::Component
{
public:
    AlgorithmPanel (NebulaProcessor&, juce::LookAndFeel& menuLook);
    void setSynced (bool);
    void showModulation (const Modulation&, const MovedTargets&);
    void showSatellites (const orbit::Places&);
    void showImages (const afterimage::Pictures&);
    void resized() override;
    void paint (juce::Graphics&) override;

private:
    void drawCurrents (juce::Graphics&, juce::Rectangle<float>) const;
    void drawOrbits (juce::Graphics&, juce::Rectangle<float>) const;
    void drawHalo (juce::Graphics&, juce::Rectangle<float>) const;
    void drawWaves (juce::Graphics&, juce::Rectangle<float>) const;
    void drawImages (juce::Graphics&, juce::Rectangle<float>) const;
    Algorithm chosen() const { return static_cast<Algorithm> (juce::roundToInt (type.value())); }

    ChoiceBox type;
    ToggleBox reverse;
    Knob reach, rate, wander;                 // DRIFT
    ChoiceBox resonance, play;                // ORBIT
    Knob radius, orbitRate, gap;
    Knob glow, diffuse, bloom, tint;          // HALO
    Knob flow, tideRate, swell, waves;        // TIDE
    Knob expose, afterRate, linger, blur;     // AFTERIMAGE
    afterimage::Pictures images {};
    orbit::Places satellites {};
    bool synced = false;
};

// For now ADV holds only what exists in the engine: the grains, the algorithm and the two LFOs.
class AdvView final : public juce::Component
{
public:
    AdvView (NebulaProcessor&, juce::LookAndFeel& menuLook);
    void setSynced (bool);
    void showModulation (const Modulation& m, const MovedTargets& moved) { grain.showModulation (m, moved); algorithm.showModulation (m, moved); }
    void showSatellites (const orbit::Places& places) { algorithm.showSatellites (places); }
    void showImages (const afterimage::Pictures& images) { algorithm.showImages (images); }
    void resized() override;

private:
    GrainPanel grain;
    AlgorithmPanel algorithm;
    LfoPanel first, second;
};

} // namespace nebula::ui
