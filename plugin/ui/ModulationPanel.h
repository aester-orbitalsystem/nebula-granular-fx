#pragma once

#include "LfoBank.h"
#include "LfoDisplay.h"
#include "LfoTabs.h"
#include "Panel.h"

namespace nebula::ui
{

// Both LFOs, one at a time: its light, and under it its settings, the bank of shapes or the list of targets. In FX it
// is wide, with the light on the right.
class ModulationPanel final : public juce::Component
{
public:
    ModulationPanel (NebulaProcessor&, MenuLook& menuLook, LfoLinks&, bool isWide = false);
    void setSynced (bool);
    void showLinks();
    void showList (bool);
    void showBank (bool);
    bool isBankOpen() const { return part == Part::bank; }
    // A click anywhere in the window. One outside the panel closes the bank.
    void clickedOn (const juce::Component&);
    void advance (const AlgorithmNow&, float seconds);   // about 30 times a second
    void resized() override;
    void paint (juce::Graphics&) override;

    LfoTabs tabs;   // FX takes them out of the panel, because they stay when it closes
    std::function<void (int)> onChoose;

private:
    enum class Part { settings, bank, list };
    struct Lfo
    {
        Lfo (NebulaProcessor&, int number, LfoLinks&, bool isWide);
        std::array<juce::Component*, 6> settings() { return { &rate, &depth, &lean, &wild, &smooth, &start }; }

        ShapeChoice shape;
        ShapeName name;
        ShapeBank bank;
        TargetsButton targets;
        Knob rate, depth;
        SettingBar lean, wild, smooth, start;   // a living LFO has WILD in the place of LEAN
    };
    Lfo& chosen() { return lfos[static_cast<std::size_t> (tabs.chosen())]; }
    void show (Part);
    void showChosen();

    NebulaProcessor& processor;
    LfoLinks& links;
    const bool wide;
    Part part = Part::settings;
    std::array<Lfo, numLfos> lfos;
    LfoDisplay display;
    ChevronButton previous { "previous shape", false }, next { "next shape", true };
    TargetList list;
};

} // namespace nebula::ui
