#pragma once

#include "LfoLinks.h"

namespace nebula::ui
{

// LFO 1 and LFO 2. A click shows the settings of one. A drag takes the LFO to the controls that it should move.
class LfoTabs final : public juce::Component
{
public:
    explicit LfoTabs (LfoLinks&);
    int chosen() const { return tabs[1].getToggleState() ? 1 : 0; }
    void choose (int lfo);
    std::function<void()> onChange;
    std::function<void (int)> onClick;   // on either one, also the one that is chosen
    void setHint (int lfo, const juce::String& text) { tabs[static_cast<std::size_t> (lfo)].setHelpText (text); }
    void setView (View v) { view = v; }  // the one that the tabs are in
    void resized() override;

private:
    class Tab final : public juce::Button
    {
    public:
        Tab (LfoTabs&, LfoLinks&, int lfo);
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseEnter (const juce::MouseEvent&) override;
        void mouseExit (const juce::MouseEvent&) override;
        void paintButton (juce::Graphics&, bool highlighted, bool down) override;

    private:
        const LfoTabs& owner;
        LfoLinks& links;
        const int lfo;
        juce::Point<float> pressed;
        bool canCarry = false;
    };
    std::array<Tab, numLfos> tabs;
    View view = View::adv;
    bool isChoosing = false;
};

// The wire and the dot from the tab to the mouse. It covers the window and lets every click through.
class CarriedLfo final : public juce::Component
{
public:
    explicit CarriedLfo (const LfoLinks&);
    void follow (View now);   // the wire is only drawn in the view it started from
    void paint (juce::Graphics&) override;

private:
    juce::Path wire() const;

    const LfoLinks& links;
    bool showsWire = false;
    juce::Rectangle<float> covered;
};

// "3 KNOBS": how many controls an LFO moves. Opens the list.
class TargetsButton final : public juce::Button
{
public:
    TargetsButton (const LfoLinks&, int lfo);
    void showCount();
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    const LfoLinks& links;
    const int lfo;
    juce::String text;
};

// Every control that one LFO moves: its name, how far, and a cross to remove it.
class TargetList final : public juce::Component
{
public:
    // The narrow one stands beside the LFO's settings, so it needs no way back to them.
    TargetList (LfoLinks&, bool isNarrow);
    void setLfo (int);
    void showLinks();
    std::function<void()> onClose;

    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void paint (juce::Graphics&) override;

    static constexpr int rowHeight = 38;
    int rows() const { return narrow ? 4 : 5; }
    juce::Rectangle<float> bar (int row) const;
    juce::Rectangle<float> cross (int row) const;
    juce::Rectangle<float> back() const;

private:
    enum class Part { nothing, bar, cross, back };
    struct Place
    {
        Part part = Part::nothing;
        ModTarget target = ModTarget::off;
        bool operator== (const Place&) const = default;
    };
    Place placeAt (juce::Point<float>) const;
    void setHovered (Place);
    void scrollTo (int);

    LfoLinks& links;
    const bool narrow;
    int lfo = 0, first = 0;
    std::vector<ModTarget> targets;
    std::vector<float> amounts;
    std::vector<bool> awake;
    Place hovered, press, pressBefore;
    float exact = 0.0f, lastX = 0.0f, wheel = 0.0f;
    bool dragging = false, moved = false;
};

} // namespace nebula::ui
