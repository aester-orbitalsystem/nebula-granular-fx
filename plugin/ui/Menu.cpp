#include "Menu.h"

#include "Panel.h"
#include "ViewFade.h"

namespace nebula::ui
{

namespace
{
constexpr int padding = 6;        // around the rows
constexpr int gap = 4;            // below or above the owner
constexpr int margin = 8;         // to the edges of the window
constexpr int widest = 460;
constexpr float scrollSpeed = 260.0f;   // pixels for a full unit of the wheel

int heightOf (const MenuItem& item)
{
    return item.kind == MenuItem::Kind::line ? 11 : item.kind == MenuItem::Kind::header ? 28 : 30;
}

juce::Font fontOf (const MenuItem& item) { return item.kind == MenuItem::Kind::header ? textFont (15.0f, 0.1f) : Menu::font(); }

bool canChoose (const MenuItem& item) { return item.kind == MenuItem::Kind::choice && item.enabled; }

void drawArrow (juce::Graphics& g, juce::Point<float> centre, float direction)
{
    juce::Path arrow;
    arrow.startNewSubPath (centre.x - 2.2f * direction, centre.y - 4.5f);
    arrow.lineTo (centre.x + 2.2f * direction, centre.y);
    arrow.lineTo (centre.x - 2.2f * direction, centre.y + 4.5f);
    g.strokePath (arrow, juce::PathStrokeType { 1.4f });
}
}

class Menu::Row final : public juce::Component
{
public:
    Row (Menu& m, MenuItem i, int number, bool goesBack) : item (std::move (i)), isBack (goesBack), menu (m), index (number)
    {
        setTitle (item.text);
        setComponentID ("menu:" + item.text);
        setInterceptsMouseClicks (false, false);   // the menu looks after the mouse
    }

    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override
    {
        juce::AccessibilityActions actions;
        if (canChoose (item))
            actions.addAction (juce::AccessibilityActionType::press, [safe = SafePointer<Menu> { &menu }, i = index]
            {
                // Choosing removes this row.
                juce::MessageManager::callAsync ([safe, i] { if (safe != nullptr) safe->choose (i); });
            });
        return std::make_unique<juce::AccessibilityHandler> (*this, item.kind == MenuItem::Kind::choice ? juce::AccessibilityRole::menuItem : juce::AccessibilityRole::staticText, std::move (actions));
    }

    void paint (juce::Graphics& g) override
    {
        const auto area = getLocalBounds().toFloat();
        if (item.kind == MenuItem::Kind::line)
        {
            g.setColour (colour::line);
            g.fillRect (area.withSizeKeepingCentre (area.getWidth() - 2.0f * (textInset - padding), 1.0f));
            return;
        }
        const bool isLit = menu.highlighted == index;
        if (item.ticked || isLit)
        {
            g.setColour (item.ticked ? (isLit ? colour::accentFill.brighter (0.15f) : colour::accentFill) : colour::accentFill.withMultipliedAlpha (0.5f));
            g.fillRoundedRectangle (area, 6.0f);
        }
        const auto c = item.kind == MenuItem::Kind::header || isBack ? colour::muted : item.colour;
        g.setColour (c.withMultipliedAlpha (item.enabled ? 1.0f : 0.45f));
        g.setFont (fontOf (item));
        auto text = area.reduced (static_cast<float> (textInset - padding), 0.0f);
        if (isBack)
            drawArrow (g, { text.removeFromLeft (16.0f).getX() + 4.0f, area.getCentreY() }, -1.0f);
        if (! item.more.empty())
            drawArrow (g, { text.removeFromRight (16.0f).getRight() - 4.0f, area.getCentreY() }, 1.0f);
        g.drawText (item.text, text, juce::Justification::centredLeft, true);
    }

    const MenuItem item;
    const bool isBack;

private:
    Menu& menu;
    const int index;
};

void Menu::Frame::paint (juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat();
    g.setColour (colour::panel);
    g.fillRoundedRectangle (area, panelCorner);
    g.setColour (colour::strongLine);
    g.drawRoundedRectangle (area.reduced (0.5f), panelCorner, 1.0f);
    if (barHeight > 0.0f)
        g.fillRoundedRectangle (area.getRight() - 5.0f, barTop, 3.0f, barHeight, 1.5f);
}

Menu::Menu()
{
    setComponentID ("menu");
    setTitle ("Menu");
    setWantsKeyboardFocus (true);
    frame.setInterceptsMouseClicks (false, false);
    window.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (frame);
    frame.addAndMakeVisible (window);
}

Menu::~Menu() = default;

Menu* Menu::of (const juce::Component& c)
{
    auto* holder = c.findParentComponentOfClass<MenuWindow>();
    return holder != nullptr ? &holder->menu : nullptr;
}

void Menu::openUnder (juce::Component& c, MenuItems items)
{
    open (c, std::move (items), getLocalArea (&c, c.getLocalBounds()), true, {});
}

void Menu::openAtMouse (juce::Component& c, MenuItems items, std::function<void()> onClosed)
{
    open (c, std::move (items), juce::Rectangle<int> {}.withPosition (getMouseXYRelative()), false, std::move (onClosed));
}

void Menu::open (juce::Component& c, MenuItems items, juce::Rectangle<int> place, bool isUnder, std::function<void()> onClosed)
{
    close();
    if (items.empty())
        return;
    owner = &c;
    anchor = place;
    under = isUnder;
    whenClosed = std::move (onClosed);
    levels.clear();
    levels.push_back ({ std::move (items), {} });
    shown = 0.0f;
    setAlpha (0.0f);
    setVisible (true);
    show();
    focused = getCurrentlyFocusedComponent();
    if (isShowing())
        grabKeyboardFocus();
    c.repaint();
}

void Menu::close()
{
    if (! isVisible())
        return;
    highlight (-1);
    const bool hadKeys = hasKeyboardFocus (true);
    setVisible (false);
    if (hadKeys)
    {
        if (focused != nullptr && focused->isShowing())
            focused->grabKeyboardFocus();
        else
            unfocusAllComponents();   // so that the host gets its keys back
    }
    if (owner != nullptr)
        owner->repaint();
    owner = nullptr;
    if (const auto then = std::exchange (whenClosed, nullptr); then != nullptr)
        then();
}

// Lays out the last level.
void Menu::show()
{
    highlighted = pressed = -1;
    rows.clear();
    const auto& level = levels.back();
    int width = under ? anchor.getWidth() : 0;
    rowsHeight = 0;
    fixedRows = levels.size() > 1 ? 2 : 0;
    int fixedHeight = 0;
    const auto add = [&] (MenuItem item, bool isBack)
    {
        const int extra = (isBack ? 16 : 0) + (item.more.empty() ? 0 : 16);
        width = juce::jmax (width, juce::jmin (widest, juce::roundToInt (std::ceil (juce::GlyphArrangement::getStringWidth (fontOf (item), item.text))) + 2 * textInset + extra + 2));
        const int height = heightOf (item);
        auto* row = rows.add (new Row (*this, std::move (item), rows.size(), isBack));
        row->setSize (1, height);
        if (rows.size() <= fixedRows)
        {
            frame.addAndMakeVisible (row);
            row->setTopLeftPosition (padding, padding + fixedHeight);
            fixedHeight += height;
            return;
        }
        window.addAndMakeVisible (row);
        rowsHeight += height;
    };
    if (levels.size() > 1)
    {
        add ({ .text = level.title }, true);
        add (MenuItem::line(), false);
    }
    for (const auto& item : level.items)
        add (item, false);

    const int wanted = fixedHeight + rowsHeight + 2 * padding, away = under ? gap : 0;
    const int below = getHeight() - margin - anchor.getBottom() - away, above = anchor.getY() - away - margin;
    const bool isBelow = wanted <= below || below >= above;
    int height = juce::jmin (wanted, isBelow ? below : above);
    int y = isBelow ? anchor.getBottom() + away : anchor.getY() - away - height;
    if (! under)   // at the mouse, it may cover the place that was clicked
    {
        height = juce::jmin (wanted, getHeight() - 2 * margin);
        y = juce::jlimit (margin, juce::jmax (margin, getHeight() - margin - height), y);
    }
    const bool fits = anchor.getX() + width <= getWidth() - margin;
    const int x = juce::jlimit (margin, juce::jmax (margin, getWidth() - margin - width), fits ? anchor.getX() : anchor.getRight() - width);

    frame.setBounds (x, y, width, height);
    window.setBounds (frame.getLocalBounds().reduced (padding).withTrimmedTop (fixedHeight));
    for (auto* row : rows)
        row->setSize (window.getWidth(), row->getHeight());
    scrollTo (0);
    for (int i = fixedRows; i < rows.size(); ++i)   // the current choice in sight
        if (rows[i]->item.ticked && rows[i]->getBottom() > window.getHeight())
        {
            scrollTo (rows[i]->getBottom() - window.getHeight() / 2);
            break;
        }
    frame.repaint();
}

void Menu::scrollTo (int place)
{
    scrolled = juce::jlimit (0, juce::jmax (0, rowsHeight - window.getHeight()), place);
    int y = -scrolled;
    for (int i = fixedRows; i < rows.size(); ++i)
    {
        rows[i]->setTopLeftPosition (0, y);
        y += rows[i]->getHeight();
    }
    const auto seen = static_cast<float> (window.getHeight()), all = static_cast<float> (rowsHeight);
    frame.barHeight = all > seen ? seen * seen / all : 0.0f;
    frame.barTop = static_cast<float> (window.getY()) + (all > 0.0f ? seen * static_cast<float> (scrolled) / all : 0.0f);
    frame.repaint();
}

void Menu::highlight (int row)
{
    if (std::exchange (highlighted, row) == row)
        return;
    for (auto* r : rows)
        r->repaint();
    juce::NullCheckedInvocation::invoke (onHint, juce::isPositiveAndBelow (row, rows.size()) ? rows[row]->item.hint : juce::String {});
}

// To the next item that can be chosen. The first step goes to the current choice.
void Menu::step (int by)
{
    const int count = rows.size();
    if (highlighted < 0)
        for (int i = 0; i < count; ++i)
            if (rows[i]->item.ticked && canChoose (rows[i]->item))
                return highlight (i);
    int row = highlighted < 0 && by < 0 ? count : highlighted;
    for (int i = 0; i < count; ++i)
    {
        row = (row + by + count) % count;
        if (! canChoose (rows[row]->item))
            continue;
        highlight (row);
        if (row < fixedRows)
            return;
        if (rows[row]->getY() < 0)
            scrollTo (scrolled + rows[row]->getY());
        else if (rows[row]->getBottom() > window.getHeight())
            scrollTo (scrolled + rows[row]->getBottom() - window.getHeight());
        return;
    }
}

void Menu::choose (int row)
{
    if (! isVisible() || ! juce::isPositiveAndBelow (row, rows.size()) || ! canChoose (rows[row]->item))
        return;
    if (rows[row]->isBack)
        return goBack();
    const auto item = rows[row]->item;   // the row goes away
    if (! item.more.empty())
    {
        highlight (-1);
        levels.push_back ({ item.more, item.text });
        return show();
    }
    close();
    juce::NullCheckedInvocation::invoke (item.action);
}

void Menu::goBack()
{
    if (levels.size() < 2)
        return;
    highlight (-1);
    levels.pop_back();
    show();
}

int Menu::rowAt (juce::Point<int> place) const
{
    const bool isInWindow = window.getLocalBounds().contains (window.getLocalPoint (this, place));
    for (int i = 0; i < rows.size(); ++i)
        if ((i < fixedRows || isInWindow) && canChoose (rows[i]->item) && rows[i]->getLocalBounds().contains (rows[i]->getLocalPoint (this, place)))
            return i;
    return -1;
}

void Menu::mouseMove (const juce::MouseEvent& e) { highlight (rowAt (e.getPosition())); }

void Menu::mouseDown (const juce::MouseEvent& e)
{
    if (! panel().contains (e.getPosition()))
        return close();
    pressed = rowAt (e.getPosition());
    highlight (pressed);
}

void Menu::mouseUp (const juce::MouseEvent& e)
{
    if (const int row = std::exchange (pressed, -1); row >= 0 && row == rowAt (e.getPosition()))
        choose (row);
}

void Menu::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    scrollTo (scrolled - juce::roundToInt ((wheel.isReversed ? -1.0f : 1.0f) * wheel.deltaY * scrollSpeed));
    highlight (rowAt (e.getPosition()));
}

bool Menu::keyPressed (const juce::KeyPress& key)
{
    if (key.isKeyCode (juce::KeyPress::escapeKey))
        close();
    else if (key.isKeyCode (juce::KeyPress::downKey))
        step (1);
    else if (key.isKeyCode (juce::KeyPress::upKey))
        step (-1);
    else if (key.isKeyCode (juce::KeyPress::leftKey))
        goBack();
    else if (key.isKeyCode (juce::KeyPress::rightKey))
    {
        if (highlighted >= 0 && ! rows[highlighted]->item.more.empty())
            choose (highlighted);
    }
    else if (key.isKeyCode (juce::KeyPress::returnKey) || key.isKeyCode (juce::KeyPress::spaceKey))
    {
        if (highlighted < 0)
            return false;   // Space still plays in the host
        choose (highlighted);
    }
    else
        return key.isKeyCode (juce::KeyPress::tabKey);
    return true;
}

// Hosts may keep the keyboard, and never tell of a click in their own windows, so it looks for both itself.
void Menu::advance (float seconds)
{
    if (! isVisible())
        return;
    if (shown < 1.0f)
    {
        shown = juce::jmin (1.0f, shown + juce::jmax (0.0f, seconds) / (0.5f * fadeSeconds));
        setAlpha (smoothFade (shown));
    }
    if (! isShowing())
        return;
    const bool isClickedBeside = juce::ModifierKeys::getCurrentModifiersRealtime().isAnyMouseButtonDown() && ! getLocalBounds().contains (getMouseXYRelative());
    if (isClickedBeside || juce::KeyPress::isKeyCurrentlyDown (juce::KeyPress::escapeKey))
        close();
}

void TextField::mouseDown (const juce::MouseEvent& e)
{
    auto* menu = e.mods.isPopupMenu() ? Menu::of (*this) : nullptr;
    if (menu == nullptr)
        return TextEditor::mouseDown (e);
    const auto selected = getHighlightedRegion();
    const auto item = [&] (const char* text, bool enabled, void (*act) (TextField&))
    {
        return MenuItem { .text = text, .action = [safe = SafePointer<TextField> { this }, act] { if (safe != nullptr) act (*safe); }, .enabled = enabled };
    };
    menu->openAtMouse (*this,
                       { item ("Cut", ! selected.isEmpty(), [] (TextField& f) { f.cutToClipboard(); }),
                         item ("Copy", ! selected.isEmpty(), [] (TextField& f) { f.copyToClipboard(); }),
                         item ("Paste", juce::SystemClipboard::getTextFromClipboard().isNotEmpty(), [] (TextField& f) { f.pasteFromClipboard(); }),
                         MenuItem::line(),
                         item ("Select all", ! isEmpty(), [] (TextField& f) { f.selectAll(); }) },
                       // Getting the keyboard back selects everything.
                       [safe = SafePointer<TextField> { this }, selected] { if (safe != nullptr) safe->setHighlightedRegion (selected); });
}

} // namespace nebula::ui
