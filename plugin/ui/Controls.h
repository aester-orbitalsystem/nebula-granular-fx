#pragma once

#include "Locks.h"
#include "ValueControl.h"

namespace nebula::ui
{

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

// The name of a setting, or of a panel. A click locks it, so that RANDOM leaves it alone, and it turns violet. It only takes
// the click: who holds it draws the name, in this colour.
class NameLock final : public PushButton
{
public:
    NameLock (Locks&, const juce::StringArray& ids, const juce::String& name);
    bool isLocked() const { return locks.hasAll (ids); }
    juce::Colour colour() const;
    void showState();
    void paintButton (juce::Graphics&, bool, bool) override {}

private:
    Locks& locks;
    const juce::StringArray ids;
};

// A ring with its name below. MAIN shows the value only while the ring is in use.
class Knob final : public ValueControl
{
public:
    struct Style
    {
        float diameter = 104.0f, valueSize = 17.0f, gap = 22.0f, nameSize = 16.0f;
        bool valueAlwaysVisible = false;
        bool fromCentre = false;   // the arc starts at the middle, for values below and above zero
        bool isTexture = false;    // the arc has TEXTURE's own colour
    };

    Knob (const juce::String& title, juce::RangedAudioParameter&, Format, Style);

    // The ring's area sits at the top, centred in the width given.
    int height() const;
    bool hitTest (int x, int y) override;
    void paint (juce::Graphics&) override;
    juce::Rectangle<float> numberArea() const override;
    void resized() override;
    void setLocks (Locks&);   // its name then locks it, if RANDOM can move it

protected:
    std::optional<Grip> gripAt (juce::Point<float>) const override;
    float placeAt (juce::Point<float>) const override;

private:
    juce::Rectangle<float> ring() const;
    juce::Rectangle<float> nameArea() const;
    float arcRadius (int lfo) const;
    juce::Point<float> dotAt (int index, bool isRaised) const;   // counted from the left
    float dotRadius() const { return style.valueAlwaysVisible ? link::dot : link::dotOnMain; }

    Style style;
    std::unique_ptr<NameLock> nameLock;
};

// The bar, and beside it its name, or its value while it is in use.
class MixSlider final : public ValueControl
{
public:
    explicit MixSlider (juce::RangedAudioParameter&);
    bool hitTest (int x, int y) override;
    void paint (juce::Graphics&) override;
    juce::Rectangle<float> numberArea() const override;

    static constexpr int nameWidth = 100;  // on the right

protected:
    std::optional<Grip> gripAt (juce::Point<float>) const override;
    float placeAt (juce::Point<float>) const override;
    float dragged (juce::Point<float> distance) const override;
    float clicked (juce::Point<float>) const override;

private:
    float travel() const;
    float lineHeight (int lfo) const;
    juce::Point<float> dotAt (int index) const;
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
    juce::Rectangle<float> numberArea() const override;

    static constexpr int width = 72, height = 528;

protected:
    float dragged (juce::Point<float> distance) const override;
};

// Shows the current choice of a parameter and opens a menu of the others.
class ChoiceBox final : public juce::Button
{
public:
    ChoiceBox (const juce::String& title, juce::RangedAudioParameter&);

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
    juce::ParameterAttachment attachment;
};

// SYNC, MAIN and ADV in the header: underlined when on.
class NavButton final : public PushButton
{
public:
    using PushButton::PushButton;
    int bestWidth() const;
    void joinTo (NavButton& right);   // the mouse goes from one to the other with nothing between them; they look the same
    void setMark (bool);   // a dot beside the name: something in that view is on
    void setHeld (float amount, juce::Colour);   // how long an LFO has been held over it, from 0 to 1 when it opens
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    int joinedLeft = 0, joinedRight = 0;   // the parts of its bounds outside what is drawn
    bool marked = false;
    float held = 0.0f;
    juce::Colour heldColour;
};

// The logo and the name, which open the version panel.
class AboutButton final : public PushButton
{
public:
    static inline const juce::Rectangle<int> area { 20, 14, 372, 64 };   // in the header

    AboutButton() : PushButton ("About Nebula") {}
    double secondsHeld() const;   // with the mouse, Space or Enter; 0 when it is not
    void ignoreRelease() { ignored = true; }
    void moveStar (juce::Point<float> away);   // from its place in the logo, in the units of its path
    void setNews (bool);   // a star that twinkles beside the name: the panel has something new
    void twinkle (double seconds);   // the time now
    bool hasNews() const { return news; }
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;
    bool keyStateChanged (bool) override;
    void focusLost (FocusChangeType) override;

private:
    void press();
    bool release();   // false when the release must do nothing

    double pressedAt = 0.0;   // 0 = not pressed
    int key = 0;              // that holds it
    bool ignored = false;
    bool news = false;
    float glint = 0.0f;       // of that star, from 0 to 1
    juce::Point<float> star;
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
    void setMain (bool);
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    bool main;
};

// PANIC, BYPASS and FREEZE: a box with a sign, and the name below.
class CornerButton final : public PushButton
{
public:
    static constexpr int width = 80, height = 84;

    CornerButton (const juce::String& name, const char* sign, float thickness, juce::RangedAudioParameter* = nullptr);
    void setLight (float);   // of the box while it is not on, from 0 to 1
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    const char* const sign;
    const float thickness;
    float light = 0.0f;
};

// RANDOM. The box is a die that never moves: its value passes softly through another face and settles, and only then
// does the sound change.
class DieButton final : public PushButton
{
public:
    static constexpr float throwSeconds = 0.4f;

    DieButton();
    void advance (float seconds);
    int face() const { return value; }
    void clicked() override;
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

    void mouseDown (const juce::MouseEvent&) override;

    std::function<void()> onLand, onMenu;

private:
    void land();
    int otherFace (int no, int norThis);

    int value = 5, result = 5;
    float left = 0.0f;                   // of the throw, in seconds
    float light = 0.0f;                  // of the box, from 0 to 1
    std::array<float, 9> dots {};        // how far each place of a dot is lit
    juce::Random random;
};

// An on/off parameter as a box, to stand beside a ChoiceBox.
class ToggleBox final : public PushButton
{
public:
    ToggleBox (const juce::String& name, juce::RangedAudioParameter&);
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
};

// A quiet option: its name with a dot before it, lit while it is on.
class NameSwitch final : public PushButton
{
public:
    NameSwitch (const juce::String& name, juce::RangedAudioParameter&);
    void buttonStateChanged() override;
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
};

// A value written out, with nothing around it. Drag it, or click it to type.
class NumberText final : public ValueControl
{
public:
    using ValueControl::ValueControl;
    juce::Rectangle<float> numberArea() const override { return getLocalBounds().toFloat(); }
    void paint (juce::Graphics&) override;
};

// Turns an effect on and off. The whole line of its name can be clicked.
class EffectSwitch final : public PushButton
{
public:
    EffectSwitch (const juce::String& name, juce::RangedAudioParameter&, bool isTitle);   // of its panel, or smaller
    void buttonStateChanged() override;
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    const bool title;
};

// The same switch in a panel that waits to be opened.
class SmallSwitch final : public PushButton
{
public:
    SmallSwitch (const juce::String& name, juce::RangedAudioParameter&);
    void buttonStateChanged() override;
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
};

class SettingsButton final : public PushButton
{
public:
    SettingsButton();
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
    void advance (float seconds);   // the gear turns a little under the mouse, and more while the menu is open

private:
    bool isOpen() const;
    float turned = 0.0f;
};

} // namespace nebula::ui
