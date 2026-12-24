#pragma once

#include "AlgorithmPanel.h"
#include "ModulationPanel.h"

namespace nebula::ui
{

// What the engine does now, for the pictures in ADV. Once the host stops calling the plugin, it is worked out
// from the settings.
struct Reading
{
    float seconds = 0.0f;         // since the last one
    float grainMs = 0.0f;
    float overlap = 0.0f;
    float shape = 0.0f;
    float width = 1.0f, pan = 0.0f;
    float level = 0.0f;           // of the processed sound, from 0 for silence to 1
    ReadZone zone;
    bool hasNewPeaks = false;
    VisualFeed::Peaks peaks {};   // the newest first
    std::vector<GrainEvent> grains;
};

// At most so many grains a second get into a picture, and each one fades.
class Sparks
{
public:
    struct Spark { GrainEvent grain; float age = 0.0f; int number = 0; };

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
    explicit GrainPanel (NebulaProcessor&);
    void setSynced (bool);
    void showTexture (float amount);   // what it adds to SPREAD and JITTER
    void showModulation (const Modulation&, const MovedTargets&);
    void advance (const Reading&);
    void resized() override;
    void paint (juce::Graphics&) override;

private:
    juce::Rectangle<float> picture() const;
    float widthOf (float ms) const;

    juce::RangedAudioParameter& sizeRange;
    Knob shape, size, density, spread, jitter, reverse;
    Sparks sparks { 12.0f, 1.4f };
    float shownMs = 0.0f, shownPeak = 0.5f, shownOverlap = 8.0f, level = 0.0f;
};

// The last four seconds on the scale of POSITION, the part that the grains read, and where they start.
class PositionPanel final : public juce::Component
{
public:
    PositionPanel (NebulaProcessor&, MenuLook& menuLook);
    void setSynced (bool);
    void showTexture (double range, double added, double secondsPerQuarter);   // what it adds to RANGE, in seconds
    void showModulation (const Modulation&, const MovedTargets&);
    void advance (const Reading&, bool rangeIsMoved);
    void resized() override;
    void paint (juce::Graphics&) override;

private:
    juce::Rectangle<float> picture() const;
    float placeOf (float seconds) const;

    juce::RangedAudioParameter& scale;
    Knob position, range, roam, stretch, stretchTime, memory;
    ChoiceBox freeze, freezeStart, freezeLength;
    Sparks sparks { 12.0f, 0.9f };
    VisualFeed::Peaks peaks {};
    ReadZone zone;
    bool synced = false;
};

// The stereo image from above, with the listener at the bottom and each grain where it is heard.
class SpatialPanel final : public juce::Component
{
public:
    explicit SpatialPanel (NebulaProcessor&);
    void showModulation (const Modulation&, const MovedTargets&);
    void advance (const Reading&);
    void resized() override;
    void paint (juce::Graphics&) override;

private:
    Knob width, pan, monoLow;
    Sparks sparks { 15.0f, 1.2f };
    float shownWidth = 1.0f, shownPan = 0.0f;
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
    void resized() override;
    void visibilityChanged() override;
    std::vector<juce::Rectangle<float>> panels() const;   // the places that are glass

private:
    NebulaProcessor& processor;
    GrainPanel grain;
    PositionPanel position;
    AlgorithmPanel algorithm;
    ModulationPanel modulation;
    SpatialPanel spatial;
    Reading reading;
    Modulation shifts;
    bool rangeIsMoved = false;
    unsigned lastProcessed = 0, lastPeaks = 0;
    float secondsWithoutSound = 1.0f;
};

} // namespace nebula::ui
