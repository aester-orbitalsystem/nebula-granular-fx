#include "NebulaEditor.h"
#include "ui/Controls.h"

#include <doctest.h>

using namespace nebula::ui;

namespace
{
struct Window
{
    NebulaProcessor processor;
    std::unique_ptr<NebulaEditor> editor { static_cast<NebulaEditor*> (processor.createEditor()) };

    static juce::Component* find (juce::Component& in, const juce::String& id)
    {
        for (auto* child : in.getChildren())
        {
            if (child->getComponentID() == id)
                return child;
            if (auto* deeper = find (*child, id))
                return deeper;
        }
        return nullptr;
    }
    juce::Component& control (const juce::String& id)
    {
        auto* found = find (*editor, id);
        REQUIRE_MESSAGE (found != nullptr, id.toStdString());
        return *found;
    }
    Menu& menu() { return editor->menu; }
    juce::Component& item (const juce::String& text) { return control ("menu:" + text); }
    void press (const juce::String& id) { dynamic_cast<juce::Button&> (control (id)).onClick != nullptr ? dynamic_cast<juce::Button&> (control (id)).onClick() : dynamic_cast<ChoiceBox&> (control (id)).clicked (juce::ModifierKeys {}); }

    static juce::MouseEvent mouse (juce::Component& c, juce::Point<float> at, int button = juce::ModifierKeys::leftButtonModifier)
    {
        const auto now = juce::Time::getCurrentTime();
        return { juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys { button }, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, now, at, now, 1, false };
    }
    void clickMenu (juce::Point<float> at)
    {
        menu().mouseDown (mouse (menu(), at));
        menu().mouseUp (mouse (menu(), at));
    }
    void click (const juce::String& text)
    {
        auto& row = item (text);
        clickMenu (menu().getLocalPoint (&row, row.getLocalBounds().getCentre()).toFloat());
    }
    void key (int code) { menu().keyPressed (juce::KeyPress { code }); }
    juce::Rectangle<int> place (juce::Component& c) { return menu().getLocalArea (&c, c.getLocalBounds()); }

    void save (const juce::String& name)
    {
        const auto folder = juce::SystemStats::getEnvironmentVariable ("NEBULA_SNAPSHOTS", {});
        if (folder.isEmpty())
            return;
        menu().advance (1.0f);
        juce::FileOutputStream out { juce::File { folder }.getChildFile (name + ".png") };
        out.setPosition (0);
        juce::PNGImageFormat {}.writeImageToStream (editor->createComponentSnapshot (editor->getLocalBounds(), true, 2.0f), out);
    }
};
}

TEST_CASE ("every box in ADV and FX opens the window's menu, lined up with it and as wide")
{
    Window w;
    for (const int percent : { 75, 100, 150 })
    {
        w.editor->setWindowPercent (percent);
        for (const char* id : { "algorithm", "freezeMode", "freezeStart", "freezeLength", "orbitResonance", "orbitPlay", "siftSize", "recastMatter" })
        {
            auto& box = w.control (id);
            w.press (id);
            REQUIRE_MESSAGE (w.menu().isOpenFor (box), id);
            const auto panel = w.menu().panel(), from = w.place (box);
            CHECK_MESSAGE (std::abs (panel.getX() - from.getX()) <= 1, id);
            CHECK_MESSAGE (std::abs (panel.getWidth() - from.getWidth()) <= 2, id);
            CHECK_MESSAGE ((panel.getY() >= from.getBottom() || panel.getBottom() <= from.getY()), id);
            CHECK_MESSAGE (w.menu().getLocalBounds().contains (panel), id);
            w.key (juce::KeyPress::escapeKey);
            CHECK_FALSE (w.menu().isVisible());
        }
    }
    w.editor->setWindowPercent (100);
    w.editor->showView (View::adv);
    w.press ("algorithm");
    w.save ("menu-algorithm");
    w.key (juce::KeyPress::escapeKey);
    w.press ("freezeStart");
    w.save ("menu-start");
    w.key (juce::KeyPress::escapeKey);
    w.editor->showView (View::fx);
    w.press ("siftSize");
    w.save ("menu-fft");
}

TEST_CASE ("the menu chooses with the mouse and the keyboard, and a click beside it changes nothing")
{
    Window w;
    auto& mode = w.processor.parameter (nebula::id::freezeMode);
    juce::String hint;
    w.menu().onHint = [&] (const juce::String& h) { hint = h; };
    w.press ("freezeMode");
    w.click ("LOOP BAR");
    CHECK (mode.getCurrentValueAsText() == "Loop bar");
    CHECK_FALSE (w.menu().isVisible());

    w.press ("freezeMode");
    w.key (juce::KeyPress::downKey);   // to the current choice
    CHECK (hint.isNotEmpty());
    w.key (juce::KeyPress::upKey);
    w.key (juce::KeyPress::returnKey);
    CHECK (mode.getCurrentValueAsText() == "Hold");
    CHECK (hint.isEmpty());

    w.press ("freezeMode");
    CHECK_FALSE (w.menu().keyPressed (juce::KeyPress { juce::KeyPress::spaceKey }));   // still plays in the host
    w.clickMenu (w.menu().panel().getBottomRight().toFloat() + juce::Point<float> { 20.0f, 20.0f });
    CHECK_FALSE (w.menu().isVisible());
    CHECK (mode.getCurrentValueAsText() == "Hold");
}

TEST_CASE ("the gear's menu keeps the window size and the nebula's quality")
{
    Window w;
    w.editor->setWindowPercent (100);
    auto& gear = w.control ("settings");
    w.press ("settings");
    REQUIRE (w.menu().isOpenFor (gear));
    CHECK (w.menu().panel().getRight() == w.place (gear).getRight());
    w.save ("menu-gear");
    w.click ("75 %");
    CHECK (w.editor->getWidth() == 810);
    w.press ("settings");
    w.click ("Light");
    CHECK (w.processor.nebulaMode == 1);
    w.press ("settings");
    w.click ("WINDOW SIZE");   // a title
    CHECK (w.menu().isVisible());
}

TEST_CASE ("a menu inside a menu opens in its place and goes back, and a long one scrolls")
{
    Window w;
    int chosen = -1;
    MenuItems many;
    for (int i = 0; i < 60; ++i)
        many.push_back ({ .text = "Item " + juce::String (i), .action = [&chosen, i] { chosen = i; }, .ticked = i == 50 });
    auto& box = w.control ("algorithm");
    w.menu().openAtMouse (box, { { .text = "Links", .more = many }, { .text = "Off", .action = [&] { chosen = 1000; }, .enabled = false } });
    w.click ("Off");
    CHECK (w.menu().isVisible());
    CHECK (chosen == -1);
    w.click ("Links");
    CHECK (w.menu().getLocalBounds().contains (w.menu().panel()));
    CHECK (w.menu().panel().contains (w.place (w.item ("Item 50"))));   // the current choice is in sight
    w.click ("Links");   // the way back
    CHECK (Window::find (w.menu(), "menu:Item 50") == nullptr);
    w.click ("Links");
    w.key (juce::KeyPress::downKey);
    w.key (juce::KeyPress::downKey);
    w.key (juce::KeyPress::returnKey);
    CHECK (chosen == 51);
}

TEST_CASE ("a right-click on a ring links an LFO, and one in a text field has Nebula's menu")
{
    Window w;
    auto& ring = dynamic_cast<ValueControl&> (w.control ("size"));
    const auto rightClick = [&] (juce::Component& c) { c.mouseDown (Window::mouse (c, c.getLocalBounds().getCentre().toFloat(), juce::ModifierKeys::rightButtonModifier)); };
    rightClick (ring);
    w.save ("menu-lfo");
    w.click ("Move with LFO 1");
    CHECK (w.editor->lfoLinks().amount ({ 0, nebula::ModTarget::size }).has_value());
    rightClick (ring);
    CHECK (Window::find (w.menu(), "menu:Move with LFO 2") != nullptr);
    w.key (juce::KeyPress::escapeKey);

    w.editor->showBrowser (true, true);
    auto& name = dynamic_cast<juce::TextEditor&> (w.control ("presetName"));
    name.setText ("One two");
    name.setHighlightedRegion ({ 0, 4 });
    rightClick (name);
    w.click ("Cut");
    CHECK (name.getText() == "two");
}

TEST_CASE ("the mouse goes from MAIN to ADV to FX with nothing between them")
{
    Window w;
    auto& main = w.control ("main");
    auto& adv = w.control ("adv");
    auto& fx = w.control ("fx");
    CHECK (main.getRight() == adv.getX());
    CHECK (adv.getRight() == fx.getX());
}
