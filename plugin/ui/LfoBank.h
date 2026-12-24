#pragma once

#include "Controls.h"
#include "NebulaProcessor.h"

namespace nebula::ui
{

// The shape of one LFO, which two parameters hold together.
class ShapeChoice
{
public:
    ShapeChoice (NebulaProcessor&, int number);
    LfoShape shape() const;
    void choose (LfoShape);
    void step (int by);   // through the bank, in the order it shows
    juce::RangedAudioParameter& parameter() const { return bank; }

    std::function<void()> onChange;

    static LfoShape inBank (int place);   // the living ones first
    static juce::String hintOf (LfoShape);

private:
    juce::RangedAudioParameter &first, &bank;
    juce::ParameterAttachment firstAttachment, bankAttachment;
};

// The name of the shape over its light. Opens and closes the bank.
class ShapeName final : public PushButton
{
public:
    ShapeName (const ShapeChoice&, int number);
    void preview (std::optional<LfoShape>);   // the one under the mouse in the bank
    void setOpen (bool);
    void mouseDown (const juce::MouseEvent&) override;
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    const ShapeChoice& choice;
    const int lfo;
    std::optional<LfoShape> previewed;
    bool open = false;
};

// Every shape, as a drawing. A click loads one and leaves the bank open; a click on the one that is loaded closes it.
class ShapeBank final : public juce::Component
{
public:
    ShapeBank (ShapeChoice&, int number, bool isWide);
    void advance (float seconds);   // the living ones move
    juce::Rectangle<float> cell (LfoShape) const;

    std::function<void()> onClose;
    std::function<void (std::optional<LfoShape>)> onHover;

    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void visibilityChanged() override;
    void paint (juce::Graphics&) override;

private:
    std::optional<LfoShape> shapeAt (juce::Point<float>) const;
    void setHovered (std::optional<LfoShape>);

    ShapeChoice& choice;
    const int lfo;
    const float livingHeight, rowHeight;
    std::optional<LfoShape> hovered;
    double time = 0.0;
};

// A setting as a short bar beside its name, which gives way to the value while it is in use. No LFO reaches it.
class SettingBar final : public ValueControl
{
public:
    SettingBar (const juce::String& title, juce::RangedAudioParameter&, Format, bool isCentred = false);
    void paint (juce::Graphics&) override;
    juce::Rectangle<float> numberArea() const override;

protected:
    float dragged (juce::Point<float> distance) const override;

private:
    static constexpr float left = 84.0f, right = 4.0f, thickness = 7.0f;
    float travel() const { return juce::jmax (1.0f, static_cast<float> (getWidth()) - left - right); }
    const bool fromCentre;
};

} // namespace nebula::ui
