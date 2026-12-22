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

// SIFT, SMEAR and AURORA, which share one picture. It is always open.
class SpectralPanel final : public juce::Component
{
public:
    static constexpr float width = 636.0f;

    SpectralPanel (NebulaProcessor&, MenuLook& menuLook);
    void setSynced (bool);
    void showModulation (const Modulation&, const MovedTargets&);
    void advance (const FxNow&, float seconds);
    void resized() override;
    void paint (juce::Graphics&) override;

private:
    Filaments filaments;
    ChoiceBox size;
    Knob siftAmount, siftTilt, smearAmount, smearLength, auroraWidth, auroraRate;
    Effect sift, smear, aurora;
};

// An effect with a panel of its own. Until it is opened it waits as a narrow one, with its name, its switch and its
// picture turned upwards.
class EffectPanel : public juce::Component
{
public:
    static constexpr float openWidth = 296.0f, height = 328.0f;

    EffectPanel (NebulaProcessor&, const LfoLinks&, const juce::String& name, const juce::ParameterID& on);
    void setSynced (bool synced) { effect->setSynced (synced); }
    void showModulation (const Modulation& m, const MovedTargets& moved) { effect->showModulation (m, moved); }
    void showLinks();
    virtual void advance (const FxNow&, float seconds) = 0;

    void open (bool shouldOpen, bool atOnce);
    void fade (float seconds);
    bool isMoving() const { return opening.isMoving(); }
    float opened() const { return opening.over(); }
    void setHeld (float amount, juce::Colour);   // how long an LFO has been held over it, from 0 to 1 when it opens
    std::function<void()> onOpen;
    void resized() override;
    void paint (juce::Graphics&) override;

protected:
    // Off, the picture shows the sound untouched. Waiting, it shows its shape in grey.
    enum class Look { on, off, waiting };
    static juce::Colour colourOf (Look);

    void add (std::vector<Knob*>);
    void repaintPicture();
    virtual void drawPicture (juce::Graphics&, juce::Rectangle<float> area, Look) const = 0;
    virtual juce::Rectangle<float> picture() const { return { 28.0f, 68.0f, 240.0f, 90.0f }; }

    struct Content final : juce::Component
    {
        explicit Content (EffectPanel& p) : panel (p) {}
        void paint (juce::Graphics& g) override { panel.drawPicture (g, panel.picture(), panel.effect->isOn() ? Look::on : Look::off); }
        EffectPanel& panel;
    } content { *this };

private:
    struct Tile final : juce::Button
    {
        explicit Tile (EffectPanel& p) : Button (p.getName()), panel (p) {}
        void paintButton (juce::Graphics&, bool highlighted, bool down) override;
        EffectPanel& panel;
    };
    void showOpened();

    const LfoLinks& links;
    juce::RangedAudioParameter& on;
    Tile tile;
    SmallSwitch smallSwitch;
    std::unique_ptr<Effect> effect;
    std::vector<ModTarget> targets;
    std::array<bool, numLfos> linked {};
    ViewFade opening;
    float held = 0.0f;
    juce::Colour heldColour;
};

// A line for each note that RECAST plays, low ones at the bottom, drawn in its matter.
class RecastPanel final : public EffectPanel
{
public:
    RecastPanel (NebulaProcessor&, const LfoLinks&, MenuLook&);
    void advance (const FxNow&, float seconds) override;

private:
    void drawPicture (juce::Graphics&, juce::Rectangle<float>, Look) const override;
    juce::Rectangle<float> picture() const override { return { 28.0f, 104.0f, 240.0f, 72.0f }; }

    ChoiceBox matter;
    Knob amount, notes, bright;
    struct Line { float pitch = 60.0f, level = 0.0f; };
    std::array<Line, fx::mostNotes> lines {};   // shown
    int numLines = 5;
    float share = 1.0f, brightness = 0.55f, time = 0.0f;
};

// The teeth of the comb: FREQ sets them apart, RING sharpens them and AMOUNT makes them deeper.
class CombPanel final : public EffectPanel
{
public:
    CombPanel (NebulaProcessor&, const LfoLinks&);
    void advance (const FxNow&, float seconds) override;

private:
    void drawPicture (juce::Graphics&, juce::Rectangle<float>, Look) const override;

    juce::RangedAudioParameter& ringRange;
    Knob freq, ring, amount;
    float hz = 87.0f, ringing = 0.5f, depth = 0.6f;   // shown
};

// Seven dips, one per octave, that all move the same way. They are born and fade at the ends, so it never stops.
class SpiralPanel final : public EffectPanel
{
public:
    SpiralPanel (NebulaProcessor&, const LfoLinks&);
    void advance (const FxNow&, float seconds) override;

private:
    void drawPicture (juce::Graphics&, juce::Rectangle<float>, Look) const override;

    Knob rate, amount;
    float place = 0.0f, depth = 0.65f;   // shown
};

// The path of the pitch over one cycle, with a line for each bar.
class SinkPanel final : public EffectPanel
{
public:
    SinkPanel (NebulaProcessor&, const LfoLinks&);
    void advance (const FxNow&, float seconds) override;

private:
    void drawPicture (juce::Graphics&, juce::Rectangle<float>, Look) const override;

    juce::RangedAudioParameter& tailRange;
    Knob cycle, depth, tail;
    float place = 0.0f, semitones = 3.0f, trail = 0.5f;   // shown
};

// The effects after the grains, below the open nebula, from left to right as the sound goes through them. SPECTRAL is
// always open, and one of the others.
class FxView final : public juce::Component
{
public:
    FxView (NebulaProcessor&, MenuLook& menuLook, LfoLinks&);
    ~FxView() override;
    void setSynced (bool);
    void showModulation (const Modulation&, const MovedTargets&);
    void showLinks();
    void advance (float seconds);   // moves the pictures; call about 30 times a second while visible
    void fade (float seconds);      // what opens and closes
    ModulationPanel& lfos() { return modulation; }
    void resized() override;
    void visibilityChanged() override;

    std::vector<juce::Rectangle<float>> panels() const;   // the places that are glass, MODULATION last
    // An effect that waits, at a place where an LFO is held.
    EffectPanel* waitingAt (juce::Point<float>) const;
    void showHeld (const juce::Component*, float amount, juce::Colour);
    void open (const EffectPanel&);
    float modulationShown() const { return opening.over(); }
    std::function<void()> onFade, onMove;   // MODULATION comes or goes, and panels change places

private:
    void openModulation (bool);
    void showFade();
    void layOutPanels();
    void showOpenPanel (bool atOnce);

    NebulaProcessor& processor;
    RecastPanel recast;
    SpectralPanel spectral;
    CombPanel comb;
    SpiralPanel spiral;
    SinkPanel sink;
    const std::array<EffectPanel*, 4> effects { &recast, &comb, &spiral, &sink };   // projects store the index, so add new ones at the end
    int openPanel = -1;
    ModulationPanel modulation;
    ViewFade opening;
    bool isOpen = false;
    int lastChosen = 0;
    unsigned lastProcessed = 0;
    float secondsWithoutSound = 1.0f;
};

} // namespace nebula::ui
