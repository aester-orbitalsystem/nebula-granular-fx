#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// The look of the interface: every colour and font is here. Sizes are in design pixels, on a 1440 x 720 window.
// The window opens at 1080 x 540, so text needs at least 15 design pixels to stay readable.
namespace nebula::ui
{

inline constexpr int designWidth = 1440;
inline constexpr int designHeight = 720;

namespace colour
{
inline const juce::Colour background { 0xff0b0812 };
inline const juce::Colour panel { 0xff130e1e };
inline const juce::Colour glass { panel.withAlpha (0.45f) };   // over the blurred nebula
inline const juce::Colour field { 0xff140f20 };
inline const juce::Colour ink { 0xffece7f6 };
inline const juce::Colour muted { 0xffa79fbc };
inline const juce::Colour line { 0xff352d49 };
inline const juce::Colour strongLine { 0xff4a4260 };
inline const juce::Colour accent { 0xffb47cf5 };
inline const juce::Colour accentFill { 0xff33214f };
inline const juce::Colour ring { 0xff2a2536 };        // of a knob and of MIX
inline const juce::Colour ringLow { 0xfff4eeff };     // their value near zero, which turns into accent
inline const juce::Colour focus { 0xffd9bdff };
inline const juce::Colour texture { 0xffe9b872 };     // TEXTURE, and what it adds to other knobs. Nothing else has it.
}

// The fonts are built into the plugin. Each window holds a SharedResourcePointer to them, so they load once.
struct Typefaces
{
    Typefaces();
    juce::Typeface::Ptr text, medium, title;
};

// Sizes and letter spacing as in CSS: pixels, and a fraction of the size.
juce::Font textFont (float size, float letterSpacing = 0.0f);
juce::Font mediumFont (float size, float letterSpacing = 0.0f);
juce::Font titleFont (float size);
inline juce::Font panelTitleFont() { return mediumFont (16.0f, 0.16f); }

// Draws one line. CSS adds letter spacing after the last letter too, so centred text corrects for it.
void drawText (juce::Graphics&, const juce::String&, const juce::Font&, juce::Colour, juce::Rectangle<float>,
               juce::Justification = juce::Justification::centred);

// The window. Hosts hand it the keyboard on a click too, so a control shows that it has it only after Tab.
class KeyboardUser
{
public:
    virtual ~KeyboardUser() = default;
    bool usesTab = false;
};
bool isFocusedByKeys (const juce::Component&);

// Outlines a control that Tab went to.
void drawFocus (juce::Graphics&, const juce::Component&, juce::Rectangle<float>, float corner);

// One line to type in. The owner draws the box around it.
void dressField (juce::TextEditor&, const juce::Font&);

// Menus open in their own window, so they need a look and feel to match.
class MenuLook final : public juce::LookAndFeel_V4
{
public:
    MenuLook();
    juce::Font getPopupMenuFont() override;
    void drawPopupMenuItemWithOptions (juce::Graphics&, const juce::Rectangle<int>&, bool highlighted, const juce::PopupMenu::Item&,
                                       const juce::PopupMenu::Options&) override;

    // What the item says about itself. It does not change what choosing the item does.
    struct ItemHint final : juce::PopupMenu::CustomCallback
    {
        explicit ItemHint (const juce::String& t) : text (t) {}
        bool menuItemTriggered() override { return true; }
        const juce::String text;
    };
    std::function<void (const juce::String&)> onHint;   // the hint of the item under the mouse or the arrow keys, or nothing once the menu closes
};

} // namespace nebula::ui
