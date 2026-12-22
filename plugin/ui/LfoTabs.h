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
    void choose (int lfo) { tabs[static_cast<std::size_t> (lfo)].setToggleState (true, juce::sendNotificationSync); }
    std::function<void()> onChange;
    void resized() override;

private:
    class Tab final : public juce::Button
    {
    public:
        Tab (LfoLinks&, int lfo);
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseEnter (const juce::MouseEvent&) override;
        void mouseExit (const juce::MouseEvent&) override;
        void paintButton (juce::Graphics&, bool highlighted, bool down) override;

    private:
        LfoLinks& links;
        const int lfo;
        juce::Point<float> pressed;
        bool canCarry = false;
    };
    std::array<Tab, numLfos> tabs;
};

// The wire and the dot from the tab to the mouse. It covers the window and lets every click through.
class CarriedLfo final : public juce::Component
{
public:
    explicit CarriedLfo (const LfoLinks&);
    void follow (bool isInAdv);   // the wire is only drawn in the view it started from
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
    explicit TargetList (LfoLinks&);
    void setLfo (int);
    void showLinks (const juce::String& algorithmInUse);
    std::function<void()> onClose;

    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void paint (juce::Graphics&) override;

    static constexpr int rows = 5, rowHeight = 38;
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
    int lfo = 0, first = 0;
    std::vector<ModTarget> targets;
    std::vector<float> amounts;
    juce::String algorithm;
    Place hovered, press, pressBefore;
    float exact = 0.0f, lastX = 0.0f, wheel = 0.0f;
    bool dragging = false, moved = false;
};

} // namespace nebula::ui
