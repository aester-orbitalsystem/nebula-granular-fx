#pragma once

#include "Theme.h"

#include <functional>
#include <vector>

namespace nebula::ui
{

struct MenuItem
{
    enum class Kind { choice, header, line };

    juce::String text {};
    std::function<void()> action {};
    juce::String hint {};   // what choosing it does, shown beside SYNC
    bool ticked = false, enabled = true;
    juce::Colour colour = colour::ink;
    Kind kind = Kind::choice;
    std::vector<MenuItem> more {};   // opens in place of the menu, with a way back

    static MenuItem header (const juce::String& text) { return { .text = text, .kind = Kind::header }; }
    static MenuItem line() { return { .kind = Kind::line }; }
};
using MenuItems = std::vector<MenuItem>;

// The only menu of the window, in the look of the preset browser. It is drawn in the window instead of one of its own,
// so it has the window's scale, and a menu that opens from a box lines up with it. It covers the whole window: a click
// beside the panel closes it and does nothing else.
class Menu final : public juce::Component
{
public:
    Menu();
    ~Menu() override;

    static Menu* of (const juce::Component&);   // the one of its window

    void openUnder (juce::Component& owner, MenuItems);     // as wide as the owner, or wider if a name needs it
    void openAtMouse (juce::Component& owner, MenuItems, std::function<void()> onClosed = {});
    void close();
    bool isOpenFor (const juce::Component& c) const { return isVisible() && owner == &c; }
    void advance (float seconds);

    std::function<void (const juce::String&)> onHint;   // of the item under the mouse or the arrow keys, or nothing

    juce::Rectangle<int> panel() const { return frame.getBounds(); }

    static juce::Font font() { return textFont (16.0f, 0.05f); }
    static constexpr int textInset = 13;   // from the edge of the panel to the names, the same as in a ChoiceBox

    void mouseMove (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent& e) override { mouseMove (e); }
    void mouseExit (const juce::MouseEvent&) override { highlight (-1); }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    class Row;
    struct Frame final : juce::Component
    {
        void paint (juce::Graphics&) override;
        float barTop = 0.0f, barHeight = 0.0f;   // of the scroll bar, when there is one
    };
    struct Level
    {
        MenuItems items;
        juce::String title;
    };

    void open (juce::Component& owner, MenuItems, juce::Rectangle<int> place, bool isUnder, std::function<void()> onClosed);
    void show();
    void highlight (int row);
    void step (int by);
    void choose (int row);
    void goBack();
    void scrollTo (int place);
    int rowAt (juce::Point<int>) const;

    juce::Component::SafePointer<juce::Component> owner, focused;
    std::function<void()> whenClosed;
    juce::Rectangle<int> anchor;
    bool under = false;
    std::vector<Level> levels;   // the last one is shown
    Frame frame;
    juce::Component window;      // clips the rows that scroll
    juce::OwnedArray<Row> rows;
    int highlighted = -1, pressed = -1, scrolled = 0, rowsHeight = 0;
    int fixedRows = 0;          // the way back and the line below it, which do not scroll
    float shown = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Menu)
};

// The window that has the menu.
class MenuWindow
{
public:
    virtual ~MenuWindow() = default;
    Menu menu;
};

// One line to type in, with Nebula's menu on a right-click.
class TextField : public juce::TextEditor
{
public:
    void mouseDown (const juce::MouseEvent&) override;
};

} // namespace nebula::ui
