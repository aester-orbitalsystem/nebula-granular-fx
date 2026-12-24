#pragma once

#include "AlgorithmPanel.h"
#include "ModulationPanel.h"

namespace nebula::ui
{

// At most so many grains a second get into a picture, and each one fades.
class Sparks
{
public:
    struct Spark { GrainEvent grain; float age = 0.0f; int number = 0; float loudness = 0.0f; };   // loudness is that of the sound when it started

    Sparks (float perSecond, float lifetime) : pause (1.0f / perSecond), life (lifetime) {}
    void advance (const Reading&);
    const std::vector<Spark>& all() const { return sparks; }

private:
    float pause, life;
    float sinceLast = 1.0f;
    int count = 0;
    std::vector<Spark> sparks;
};

// The window of the grains, and beside it those that are starting.
class GrainPanel final : public juce::Component
{
public:
    GrainPanel (NebulaProcessor&, const Reading&);
    void setSynced (bool);
    void showTexture (float amount);   // what it adds to SPREAD and JITTER
    void showModulation (const Modulation&, const MovedTargets&);
    void advance();
    void resized() override;
    void paint (juce::Graphics&) override;

private:
    juce::Rectangle<float> picture() const;
    float widthOf (float ms) const;
    using LightAt = std::function<std::array<float, 3> (float along, float window)>;   // the tint, the level and the opacity
    void drawWindow (float from, float width, float peak, float height, float inside, const LightAt&, const Light::Widths&);

    const Reading& now;
    juce::RangedAudioParameter& sizeRange;
    Knob shape, size, density, spread, jitter, reverse;
    SoftControl softShape { shape };
    Sparks sparks { 12.0f, 0.9f };
    float shownMs = 0.0f, shownPeak = 0.5f, shownOverlap = 8.0f, level = 0.0f;
    float run = 0.0f;   // of the light along the grain in the middle
    Light light;
};

// The last four seconds on the scale of POSITION, the part that the grains read, and where they start.
class PositionPanel final : public juce::Component
{
public:
    PositionPanel (NebulaProcessor&, MenuLook& menuLook, const Reading&);
    void setSynced (bool);
    void showTexture (double range, double added, double secondsPerQuarter);   // what it adds to RANGE, in seconds
    void showModulation (const Modulation&, const MovedTargets&);
    void advance (bool rangeIsMoved);
    void resized() override;
    void paint (juce::Graphics&) override;

private:
    juce::Rectangle<float> picture() const;
    float placeOf (float seconds) const;

    const Reading& now;
    juce::RangedAudioParameter& scale;
    Knob position, range, roam, stretch, stretchTime, memory;
    ChoiceBox freeze, freezeStart, freezeLength;
    Sparks sparks { 20.0f, 0.55f };
    SoftValue zoneStart, zoneLength;
    bool synced = false;
    Light light;
};

// The grains in the room. The listener is the star at the bottom, and each grain is a light where it is heard.
class SpatialPanel final : public juce::Component
{
public:
    SpatialPanel (NebulaProcessor&, const Reading&);
    void showModulation (const Modulation&, const MovedTargets&);
    void advance();
    void resized() override;
    void paint (juce::Graphics&) override;

private:
    Knob width, pan, monoLow;
    NameSwitch cleanLow;
    NumberText cleanLowHz;
    const Reading& now;
    SoftControl softWidth { width }, softPan { pan }, softMono { monoLow }, softClean { cleanLowHz };
    SoftValue cleanIsOn;
    Sparks sparks { 30.0f, 0.95f };
    Light light;
};

class AdvView final : public juce::Component
{
public:
    AdvView (NebulaProcessor&, MenuLook& menuLook, LfoLinks&);
    ~AdvView() override;
    void setSynced (bool);
    void showModulation (const Modulation&, const MovedTargets&);
    void showLinks();
    ModulationPanel& lfos() { return modulation; }
    void advance (float seconds);   // moves the pictures; call about 30 times a second while visible
    void advanceLfos (float seconds);   // these are quicker: call it at every frame
    void resized() override;
    void visibilityChanged() override;
    std::vector<juce::Rectangle<float>> panels() const;   // the places that are glass

private:
    NebulaProcessor& processor;
    Reading reading;
    double elapsed = 0.0;
    GrainPanel grain;
    PositionPanel position;
    AlgorithmPanel algorithm;
    ModulationPanel modulation;
    SpatialPanel spatial;
    bool rangeIsMoved = false;
    unsigned lastProcessed = 0;
    float secondsWithoutSound = 1.0f;
};

} // namespace nebula::ui
