#pragma once

#include "AlgorithmPicture.h"
#include "Panel.h"

namespace nebula::ui
{

// The ORBITAL algorithm in use and its settings.
class AlgorithmPanel final : public juce::Component
{
public:
    AlgorithmPanel (NebulaProcessor&, MenuLook& menuLook, const Reading&);
    void setSynced (bool);
    void showModulation (const Modulation&, const MovedTargets&);
    void advance();
    void resized() override;
    void paint (juce::Graphics&) override;

private:
    Algorithm chosen() const { return static_cast<Algorithm> (juce::roundToInt (type.value())); }

    ChoiceBox type;
    ToggleBox reverse;
    Knob reach, rate, wander;                 // DRIFT
    ChoiceBox resonance, play;                // ORBIT
    Knob radius, orbitRate, gap;
    Knob glow, diffuse, bloom, tint;          // HALO
    Knob flow, tideRate, swell, waves;        // TIDE
    Knob expose, afterRate, linger, blur;     // AFTERIMAGE
    AlgorithmPicture picture;
    bool synced = false;
};

} // namespace nebula::ui
