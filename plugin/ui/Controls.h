#pragma once

#include "ValueControl.h"

namespace nebula::ui
{

// A ring with its name below. MAIN shows the value only while the ring is in use.
class Knob final : public ValueControl
{
public:
    struct Style
    {
        float diameter = 104.0f, valueSize = 17.0f, gap = 22.0f, nameSize = 16.0f;
        bool valueAlwaysVisible = false;
        bool fromCentre = false;   // the arc starts at the middle, for values below and above zero
    };

    Knob (const juce::String& title, juce::RangedAudioParameter&, Format, Style);

    // The ring's area sits at the top, centred in the width given.
    int height() const;
    bool hitTest (int x, int y) override;
    void paint (juce::Graphics&) override;

private:
    juce::Rectangle<float> ring() const;

    Style style;
};

class MixSlider final : public ValueControl
{
public:
    explicit MixSlider (juce::RangedAudioParameter&);
    void paint (juce::Graphics&) override;

protected:
    float dragged (juce::Point<float> distance) const override;
    float clicked (juce::Point<float>) const override;

private:
    float travel() const;
};

// From white to violet along a control's travel.
juce::Colour valueColour (float travelled);

// IN or OUT: an upright bar with its name below, or its value while it is in use. A click alone never moves it,
// because a jump in level could be loud.
class LevelBar final : public ValueControl
{
public:
    LevelBar (const juce::String& title, juce::RangedAudioParameter&);
    bool hitTest (int x, int y) override;
    void paint (juce::Graphics&) override;

    static constexpr int width = 72, height = 610;

protected:
    float dragged (juce::Point<float> distance) const override;
};

// Two buttons in one box, to choose what a panel shows. Not a parameter.
class Tabs final : public juce::Component
{
public:
    Tabs (const juce::String& first, const juce::String& second);
    int chosen() const { return second.getToggleState() ? 1 : 0; }
    std::function<void()> onChange;
    void resized() override;

private:
    class Tab final : public juce::Button
    {
    public:
        explicit Tab (const juce::String& name) : Button (name) {}
        void paintButton (juce::Graphics&, bool highlighted, bool down) override;
    };
    Tab first, second;
};

// Shows the current choice of a parameter and opens a menu of the others.
class ChoiceBox final : public juce::Button
{
public:
    ChoiceBox (const juce::String& title, juce::RangedAudioParameter&, MenuLook& menuLook);

    std::function<void()> onChange;
    float value() const { return parameter.convertFrom0to1 (parameter.getValue()); }
    bool fits (const juce::String& choice) const;

    using juce::Button::clicked;
    void clicked (const juce::ModifierKeys&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    juce::Rectangle<float> textArea() const;

    juce::RangedAudioParameter& parameter;
    MenuLook& look;
    juce::ParameterAttachment attachment;
};

// A button for an on/off parameter, or a plain one without a parameter.
class PushButton : public juce::Button
{
public:
    explicit PushButton (const juce::String& name, juce::RangedAudioParameter* parameter = nullptr);
    void mouseDown (const juce::MouseEvent&) override;
    void buttonStateChanged() override;

    std::function<void (bool)> onHover;

private:
    juce::RangedAudioParameter* parameter;
    std::unique_ptr<juce::ButtonParameterAttachment> attachment;
};

// SYNC, MAIN and ADV in the header: underlined when on.
class NavButton final : public PushButton
{
public:
    using PushButton::PushButton;
    int bestWidth() const;
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
};

// An arrow to step through presets.
class ChevronButton final : public PushButton
{
public:
    ChevronButton (const juce::String& name, bool pointsRight) : PushButton (name), right (pointsRight) {}
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    bool right;
};

// The current preset's name over its artist, with a dot when a control was moved since. As tall as the header.
class PresetNameButton final : public PushButton
{
public:
    PresetNameButton() : PushButton ("Presets") {}
    void setPreset (const juce::String& name, const juce::String& line, bool changed);
    void setHint (const juce::String&);   // instead of the second line, unless empty
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    juce::String name, line, hint;
    bool changed = false;
};

// SAVE in the header: underlined while the form is open, brighter when there is something to save.
class SaveButton final : public PushButton
{
public:
    SaveButton() : PushButton ("SAVE") {}
    void setChanged (bool);
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    bool changed = false;
};

// A plain button in a box.
class BoxButton final : public PushButton
{
public:
    explicit BoxButton (const juce::String& name, bool isMain = false) : PushButton (name), main (isMain) {}
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    bool main;
};

class FreezeButton final : public PushButton
{
public:
    explicit FreezeButton (juce::RangedAudioParameter&);
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
};

// An on/off parameter as a box, to stand beside a ChoiceBox.
class ToggleBox final : public PushButton
{
public:
    ToggleBox (const juce::String& name, juce::RangedAudioParameter&);
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
};

class SettingsButton final : public PushButton
{
public:
    SettingsButton();
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
};

} // namespace nebula::ui
