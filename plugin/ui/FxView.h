#pragma once

#include "Filaments.h"
#include "ModulationPanel.h"

namespace nebula::ui
{

// One effect: its switch, and its knobs, which are dimmed while it is off.
class Effect
{
public:
    Effect (juce::Component& panel, const juce::String& name, juce::RangedAudioParameter& on, std::vector<Knob*> knobs, bool isTitle);
    bool isOn() const { return button.getToggleState(); }
    void setSynced (bool);
    void showModulation (const Modulation&, const MovedTargets&);
    // The knobs' centres are at y 240, in cells of this width.
    void placeKnobs (float left, float cell);

    std::function<void()> onChange;
    EffectSwitch button;

private:
    std::vector<Knob*> knobs;
};

// SIFT and SMEAR, which share one picture.
class SpectralPanel final : public juce::Component
{
public:
    SpectralPanel (NebulaProcessor&, MenuLook& menuLook);
    void setSynced (bool);
    void showModulation (const Modulation&, const MovedTargets&);
    void advance (const FxNow&, float seconds);
    void resized() override;
    void paint (juce::Graphics&) override;

private:
    Filaments filaments;
    ChoiceBox size;
    Knob siftAmount, siftTilt, smearAmount, smearLength;
    Effect sift, smear;
};

// The teeth of the comb: FREQ sets them apart, RING sharpens them and AMOUNT makes them deeper.
class CombPanel final : public juce::Component
{
public:
    explicit CombPanel (NebulaProcessor&);
    void setSynced (bool);
    void showModulation (const Modulation&, const MovedTargets&);
    void advance (const FxNow&);
    void resized() override;
    void paint (juce::Graphics&) override;

private:
    juce::RangedAudioParameter& ringRange;
    Knob freq, ring, amount;
    Effect effect;
    float hz = 87.0f, ringing = 0.5f, depth = 0.6f;   // shown
};

// The path of the pitch over one cycle, with a line for each bar.
class SinkPanel final : public juce::Component
{
public:
    explicit SinkPanel (NebulaProcessor&);
    void setSynced (bool);
    void showModulation (const Modulation&, const MovedTargets&);
    void advance (const FxNow&);
    void resized() override;
    void paint (juce::Graphics&) override;

private:
    juce::RangedAudioParameter& tailRange;
    Knob cycle, depth, tail;
    Effect effect;
    float place = 0.0f, semitones = 3.0f, trail = 0.5f;   // shown
};

// The effects after the grains, below the open nebula. There is room for more on the left of MODULATION.
class FxView final : public juce::Component
{
public:
    FxView (NebulaProcessor&, MenuLook& menuLook, LfoLinks&);
    ~FxView() override;
    void setSynced (bool);
    void showModulation (const Modulation&, const MovedTargets&);
    void showLinks();
    void advance (float seconds);   // moves the pictures; call about 30 times a second while visible
    void fade (float seconds);      // MODULATION, which opens in place
    ModulationPanel& lfos() { return modulation; }
    void resized() override;
    void visibilityChanged() override;

    std::vector<juce::Rectangle<float>> panels() const;   // the places that are glass, MODULATION last
    float modulationShown() const { return opening.over(); }
    std::function<void()> onFade;

private:
    void openModulation (bool);
    void showFade();

    NebulaProcessor& processor;
    SpectralPanel spectral;
    CombPanel comb;
    SinkPanel sink;
    ModulationPanel modulation;
    ViewFade opening;
    bool isOpen = false;
    int lastChosen = 0;
    unsigned lastProcessed = 0;
    float secondsWithoutSound = 1.0f;
};

} // namespace nebula::ui
