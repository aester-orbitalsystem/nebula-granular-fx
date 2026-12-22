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

// Shows the current choice of a parameter and opens a menu of the others.
class ChoiceBox final : public juce::Button
{
public:
    ChoiceBox (const juce::String& title, juce::RangedAudioParameter&, juce::LookAndFeel& menuLook);

    std::function<void()> onChange;
    float value() const { return parameter.convertFrom0to1 (parameter.getValue()); }

    using juce::Button::clicked;
    void clicked (const juce::ModifierKeys&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    juce::RangedAudioParameter& parameter;
    juce::LookAndFeel& look;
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
