#pragma once

#include "Panel.h"

namespace nebula::ui
{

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
    juce::Rectangle<float> picture() const;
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

} // namespace nebula::ui
