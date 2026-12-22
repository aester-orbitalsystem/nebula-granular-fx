#pragma once

#include "LfoTabs.h"
#include "Panel.h"

namespace nebula::ui
{

// Both LFOs, one at a time. In FX it is wide, with the list of targets in place of the curve only.
class ModulationPanel final : public juce::Component
{
public:
    ModulationPanel (NebulaProcessor&, MenuLook& menuLook, LfoLinks&, bool isWide = false);
    void setSynced (bool);
    void showLinks();
    void showList (bool);
    void showCycles (const std::array<float, numLfos>&);   // where the LFOs are, from 0 to 1
    void resized() override;
    void paint (juce::Graphics&) override;

    LfoTabs tabs;   // FX takes them out of the panel, because they stay when it closes
    std::function<void (int)> onChoose;

private:
    struct Lfo
    {
        Lfo (NebulaProcessor&, int number, MenuLook&, LfoLinks&);
        std::array<juce::Component*, 5> parts() { return { &shape, &targets, &rate, &depth, &phase }; }

        ChoiceBox shape;
        TargetsButton targets;
        Knob rate, depth, phase;
    };
    juce::Rectangle<float> curveArea() const;
    void drawCurve (juce::Graphics&, int lfo, bool inFront) const;
    void showChosen();

    LfoLinks& links;
    const bool wide;
    std::array<Lfo, numLfos> lfos;
    std::array<float, numLfos> cycles {};
    std::array<bool, numLfos> isMoving {};   // whether each one moves anything
    TargetList list;
};

} // namespace nebula::ui
