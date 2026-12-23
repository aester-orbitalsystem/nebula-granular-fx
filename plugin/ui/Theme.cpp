#include "Theme.h"

#include <NebulaFonts.h>

namespace nebula::ui
{

Typefaces::Typefaces()
    : text (juce::Typeface::createSystemTypefaceFor (fonts::InterRegular_ttf, fonts::InterRegular_ttfSize)),
      medium (juce::Typeface::createSystemTypefaceFor (fonts::InterMedium_ttf, fonts::InterMedium_ttfSize)),
      title (juce::Typeface::createSystemTypefaceFor (fonts::GildaDisplayRegular_ttf, fonts::GildaDisplayRegular_ttfSize))
{
}

namespace
{
juce::Font makeFont (juce::Typeface::Ptr Typefaces::* face, float size, float letterSpacing)
{
    const juce::SharedResourcePointer<Typefaces> faces;
    const auto options = juce::FontOptions { (*faces).*face }.withPointHeight (size).withFeatureEnabled ("tnum");
    const juce::Font font { options };
    // JUCE measures spacing against its own height, not the font size.
    return letterSpacing == 0.0f ? font : font.withExtraKerningFactor (letterSpacing * size / font.getHeight());
}
}

juce::Font textFont (float size, float letterSpacing) { return makeFont (&Typefaces::text, size, letterSpacing); }
juce::Font mediumFont (float size, float letterSpacing) { return makeFont (&Typefaces::medium, size, letterSpacing); }
juce::Font titleFont (float size) { return makeFont (&Typefaces::title, size, 0.0f); }

void drawText (juce::Graphics& g, const juce::String& text, const juce::Font& font, juce::Colour colour,
               juce::Rectangle<float> area, juce::Justification justification)
{
    if (justification.testFlags (juce::Justification::horizontallyCentred))
        area.translate (0.5f * font.getExtraKerningFactor() * font.getHeight(), 0.0f);
    g.setColour (colour);
    g.setFont (font);
    g.drawText (text, area, justification, false);
}

bool isFocusedByKeys (const juce::Component& component)
{
    const auto* window = component.findParentComponentOfClass<KeyboardUser>();
    return component.hasKeyboardFocus (false) && window != nullptr && window->usesTab;
}

void drawFocus (juce::Graphics& g, const juce::Component& component, juce::Rectangle<float> area, float corner)
{
    if (! isFocusedByKeys (component))
        return;
    g.setColour (colour::focus);
    g.drawRoundedRectangle (area.reduced (0.75f), corner, 1.5f);
}

void dressField (juce::TextEditor& field, const juce::Font& font)
{
    field.setFont (font);
    field.setBorder ({});
    field.setSelectAllWhenFocused (true);
    for (const int id : { juce::TextEditor::backgroundColourId, juce::TextEditor::outlineColourId, juce::TextEditor::focusedOutlineColourId, juce::TextEditor::shadowColourId })
        field.setColour (id, juce::Colours::transparentBlack);
    field.setColour (juce::TextEditor::textColourId, colour::ink);
    field.setColour (juce::TextEditor::highlightedTextColourId, colour::ink);
    field.setColour (juce::TextEditor::highlightColourId, colour::accent.withAlpha (0.4f));
    field.setColour (juce::CaretComponent::caretColourId, colour::ink);
}

MenuLook::MenuLook()
{
    setColour (juce::PopupMenu::backgroundColourId, juce::Colour { 0xff1a1428 });
    setColour (juce::PopupMenu::textColourId, colour::ink);
    setColour (juce::PopupMenu::headerTextColourId, colour::muted);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, colour::accentFill);
    setColour (juce::PopupMenu::highlightedTextColourId, colour::ink);
}

juce::Font MenuLook::getPopupMenuFont() { return textFont (17.0f); }

// A menu tells nobody which item is highlighted, except by drawing it.
void MenuLook::drawPopupMenuItemWithOptions (juce::Graphics& g, const juce::Rectangle<int>& area, bool highlighted, const juce::PopupMenu::Item& item,
                                             const juce::PopupMenu::Options& options)
{
    LookAndFeel_V4::drawPopupMenuItemWithOptions (g, area, highlighted, item, options);
    if (const auto* hint = dynamic_cast<const ItemHint*> (item.customCallback.get()); hint != nullptr && highlighted)
        juce::NullCheckedInvocation::invoke (onHint, hint->text);
}

} // namespace nebula::ui
