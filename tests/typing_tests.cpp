#include "NebulaEditor.h"
#include "ui/Controls.h"
#include "ui/TypedValue.h"

#include <doctest.h>

using namespace nebula::ui;

namespace
{
struct TypingWindow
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
    ValueControl& control (const juce::String& id, juce::Component* in = nullptr)
    {
        auto* found = dynamic_cast<ValueControl*> (find (in != nullptr ? *in : *editor, id));
        REQUIRE_MESSAGE (found != nullptr, id.toStdString());
        return *found;
    }
    static juce::MouseEvent mouse (juce::Component& c, juce::Point<float> at, int clicks = 1)
    {
        const auto now = juce::Time::getCurrentTime();
        return { juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys::leftButtonModifier, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, now, at, now, clicks, false };
    }
    static juce::TextEditor* fieldOf (ValueControl& c)
    {
        auto* field = dynamic_cast<juce::TextEditor*> (find (c, "typed"));
        return field != nullptr && field->isVisible() ? field : nullptr;
    }
    static void click (ValueControl& c)
    {
        const auto at = c.numberArea().getCentre();
        REQUIRE (c.hitTest (juce::roundToInt (at.x), juce::roundToInt (at.y)));
        c.mouseDown (mouse (c, at));
        c.mouseUp (mouse (c, at));
    }
    static void type (ValueControl& c, const juce::String& text)
    {
        click (c);
        auto* field = fieldOf (c);
        REQUIRE (field != nullptr);
        field->setText (text, false);
        field->onReturnKey();
        CHECK (fieldOf (c) == nullptr);
    }
    void set (const juce::ParameterID& id, float value)
    {
        auto& p = processor.parameter (id);
        p.setValueNotifyingHost (p.convertTo0to1 (value));
    }
    float actual (const juce::ParameterID& id)
    {
        auto& p = processor.parameter (id);
        return p.convertFrom0to1 (p.getValue());
    }
    juce::String shown (const juce::ParameterID& id) { return processor.parameter (id).getCurrentValueAsText(); }
};

struct Heard final : juce::AudioProcessorParameter::Listener
{
    void parameterValueChanged (int, float) override { ++values; }
    void parameterGestureChanged (int, bool starting) override { (starting ? begins : ends)++; }
    int values = 0, begins = 0, ends = 0;
};
}

TEST_CASE ("typed values are read in every usual way, and kept inside the limits")
{
    NebulaProcessor processor;
    const auto check = [&] (const juce::ParameterID& id, const char* shown, const char* typed, float expected)
    {
        CAPTURE (typed);
        const auto value = typedValue (juce::String::fromUTF8 (typed), processor.parameter (id), juce::String::fromUTF8 (shown));
        REQUIRE (value.has_value());
        CHECK (*value == doctest::Approx (expected));
    };
    using namespace nebula;
    for (const char* typed : { "350", "350 ms", "350ms", " 350 MS ", "0.35 s", "0,35 s", ".35s", "+350", "0.35 sec" })
        check (id::size, "120 ms", typed, 350.0f);
    check (id::size, "1.20 s", "1.5", 1500.0f);    // the unit shown
    check (id::size, "1.20 s", "350", 350.0f);     // that many seconds do not exist
    check (id::size, "1.20 s", "350 ms", 350.0f);
    check (id::size, "120 ms", "0", 5.0f);
    check (id::size, "120 ms", "-20", 5.0f);
    check (id::size, "120 ms", "99999999999999", 2000.0f);
    check (id::afterLinger, "10.00 s", "12", 12000.0f);
    check (id::afterLinger, "10.00 s", "40", 30000.0f);
    check (id::afterLinger, "10.00 s", "12 000 ms", 12000.0f);
    check (id::density, "\xc3\x97 8.0", "12.5", 12.5f);
    check (id::density, "\xc3\x97 8.0", "\xc3\x97 12,5", 12.5f);
    check (id::density, "\xc3\x97 8.0", "x12.5", 12.5f);
    check (id::density, "\xc3\x97 8.0", "12.5x", 12.5f);
    check (id::pitch, "0 st", "+7", 7.0f);
    check (id::pitch, "0 st", "-7 st", -7.0f);
    check (id::pitch, "0 st", "\xe2\x88\x92" "7", -7.0f);
    check (id::pitch, "0 st", "24", 12.0f);
    check (id::mix, "50 %", "33.3%", 33.3f);
    check (id::mix, "50 %", "150", 100.0f);
    check (id::pan, "C", "L 30", -30.0f);
    check (id::pan, "L 30", "R30", 30.0f);
    check (id::pan, "L 30", "30 r", 30.0f);
    check (id::pan, "L 30", "-45", -45.0f);
    check (id::pan, "L 30", "c", 0.0f);
    check (id::monoLow, "120 Hz", "off", StereoField::lowestHz);
    check (id::monoLow, "OFF", "150", 150.0f);
    check (id::combFreq, "87 Hz", "1.2k", 1200.0f);
    check (id::combFreq, "1.2 kHz", "1.5", 1500.0f);
    check (id::combFreq, "1.2 kHz", "440", 440.0f);
    check (id::driftRate, "0.10 Hz", "0,25 Hz", 0.25f);
    check (id::outLevel, "+0.0 dB", "-6", -6.0f);
    check (id::outLevel, "+0.0 dB", "-6.5 dB", -6.5f);
    for (const char* typed : { "-inf", "-inf dB", "-\xe2\x88\x9e dB", "\xe2\x88\x92\xe2\x88\x9e" })
        check (id::outLevel, "+0.0 dB", typed, -60.0f);
    check (id::lfo (1, "Phase"), "0\xc2\xb0", "90\xc2\xb0", 90.0f);
    check (id::tideWaves, "1.0", "1.5", 1.5f);
    check (id::sinkDepth, "4.0 st", "0", 0.0f);
    check (id::sinkDepth, "4.0 st", "30 st", 12.0f);
    // What is stored is not what is written, and typing a value shows that value.
    for (float typed : { 1.0f, 4.0f, 12.0f, 17.0f })
        CHECK (sunkBy (*typedValue (juce::String (typed), processor.parameter (id::sinkDepth), "4.0 st")) == doctest::Approx (typed).epsilon (0.002));
}

TEST_CASE ("typed notes find their place in the control's list")
{
    NebulaProcessor processor;
    using namespace nebula;
    const auto name = [&] (const juce::ParameterID& id, const char* typed) -> juce::String
    {
        const auto& p = processor.parameter (id);
        const auto value = typedValue (typed, p, p.getCurrentValueAsText());
        return value.has_value() ? p.getText (p.convertTo0to1 (*value), 0) : juce::String ("none");
    };
    // Every name that a list holds is read as itself.
    for (const auto& id : { id::sizeNote, id::densityNote, id::positionNote, id::driftRateNote, id::haloBloomNote, id::afterLingerNote, id::sinkCycle, id::sinkTailNote })
        for (const auto& choice : processor.parameter (id).getAllValueStrings())
        {
            CHECK (name (id, choice.toRawUTF8()) == choice);
            CHECK (name (id, choice.toLowerCase().removeCharacters (" ").toRawUTF8()) == choice);
        }
    CHECK (name (id::sizeNote, "1/8.") == "1/8D");
    CHECK (name (id::sizeNote, "2 bar") == "2 BARS");
    CHECK (name (id::sizeNote, "1/1") == "1 BAR");
    CHECK (name (id::sizeNote, "8 bars") == "4 BARS");
    CHECK (name (id::driftRateNote, "1/32") == "1/4");
    for (const char* typed : { "350 ms", "2", "1/5", "1/0", "3 bars", "1/8X", "0 bars", "/4", "1/", "bars", "-1/8" })
    {
        CAPTURE (typed);
        CHECK (name (id::sizeNote, typed) == "none");
    }
}

TEST_CASE ("what cannot be read gives nothing")
{
    NebulaProcessor processor;
    using namespace nebula;
    for (const char* typed : { "", " ", "abc", "-", "+", ".", ",", "ms", "1.2.3", "1,000.5", "1e5", "nan", "inf", "0x20", "350 Hz", "350 %", "1/8", "35 0 q", "--5", "5-", "s5", "L 30", "off", "x5" })
    {
        CAPTURE (typed);
        CHECK_FALSE (typedValue (typed, processor.parameter (id::size), "120 ms").has_value());
    }
    CHECK_FALSE (typedValue ("L -30", processor.parameter (id::pan), "C").has_value());
    CHECK_FALSE (typedValue ("L", processor.parameter (id::pan), "C").has_value());
}

TEST_CASE ("a click on the number of a control opens a field, and Enter sets the value in one gesture")
{
    TypingWindow w;
    const std::pair<juce::ParameterID, const char*> cases[] { { nebula::id::size, "350" }, { nebula::id::mix, "72" }, { nebula::id::outLevel, "-6" }, { nebula::id::shape, "-40" },
                                                              { nebula::id::smearLength, "1.5 s" }, { nebula::id::lfo (1, "Rate"), "2.5" } };
    const float expected[] { 350.0f, 72.0f, -6.0f, -40.0f, 1500.0f, 2.5f };
    for (std::size_t i = 0; i < std::size (cases); ++i)
    {
        const auto& [id, text] = cases[i];
        CAPTURE (id.getParamID().toStdString());
        auto& control = w.control (id.getParamID());
        TypingWindow::click (control);
        REQUIRE (TypingWindow::fieldOf (control) != nullptr);
        CHECK (TypingWindow::fieldOf (control)->getText() == control.text());
        CHECK (control.getLocalBounds().contains (TypingWindow::fieldOf (control)->getBounds()));
        Heard heard;
        auto& p = w.processor.parameter (id);
        p.addListener (&heard);
        TypingWindow::fieldOf (control)->setText (text, false);
        TypingWindow::fieldOf (control)->onReturnKey();
        p.removeListener (&heard);
        CHECK (TypingWindow::fieldOf (control) == nullptr);
        CHECK (heard.begins == 1);
        CHECK (heard.values == 1);
        CHECK (heard.ends == 1);
        CHECK (w.actual (id) == doctest::Approx (expected[i]));
    }
}

TEST_CASE ("Escape, a click elsewhere, the text left as it was and unreadable text change nothing")
{
    TypingWindow w;
    w.set (nebula::id::size, 123.4f);   // shown as 123 ms
    auto& size = w.control ("size");
    auto& p = w.processor.parameter (nebula::id::size);
    const float before = p.getValue();
    Heard heard;
    p.addListener (&heard);

    TypingWindow::click (size);
    heard = {};
    TypingWindow::fieldOf (size)->setText ("500", false);
    TypingWindow::fieldOf (size)->onEscapeKey();
    CHECK (TypingWindow::fieldOf (size) == nullptr);

    TypingWindow::click (size);
    heard = {};
    TypingWindow::fieldOf (size)->setText ("500", false);
    auto* field = TypingWindow::fieldOf (size);
    w.editor->mouseDown (TypingWindow::mouse (*field, { 3.0f, 3.0f }));   // in the field itself
    CHECK (TypingWindow::fieldOf (size) != nullptr);
    w.editor->mouseDown (TypingWindow::mouse (w.control ("density"), { 5.0f, 5.0f }));
    CHECK (TypingWindow::fieldOf (size) == nullptr);

    for (const char* text : { "123 ms", "hello", "", "1/8" })
    {
        TypingWindow::click (size);
        heard = {};
        TypingWindow::fieldOf (size)->setText (text, false);
        TypingWindow::fieldOf (size)->onReturnKey();
        CHECK (TypingWindow::fieldOf (size) == nullptr);
        CHECK (heard.values + heard.begins + heard.ends == 0);
    }
    p.removeListener (&heard);
    CHECK (p.getValue() == before);

    // Nor does Enter on the old text bring back a value that the host has moved since.
    TypingWindow::click (size);
    w.set (nebula::id::size, 800.0f);
    TypingWindow::fieldOf (size)->onReturnKey();
    CHECK (w.actual (nebula::id::size) == doctest::Approx (800.0f));
}

TEST_CASE ("typing leaves dragging, double-click and the wheel as they were")
{
    TypingWindow w;
    auto& size = w.control ("size");
    auto& p = w.processor.parameter (nebula::id::size);
    const auto at = size.numberArea().getCentre();

    // From the number too, a drag moves the value by all of its distance, and opens nothing.
    const float before = p.getValue();
    size.mouseDown (TypingWindow::mouse (size, at));
    size.mouseDrag (TypingWindow::mouse (size, at.translated (0.0f, -2.0f)));
    CHECK (p.getValue() == before);
    size.mouseDrag (TypingWindow::mouse (size, at.translated (0.0f, -60.0f)));
    size.mouseUp (TypingWindow::mouse (size, at.translated (0.0f, -60.0f)));
    CHECK (p.getValue() == doctest::Approx (before + 0.1f).epsilon (0.01));
    CHECK (TypingWindow::fieldOf (size) == nullptr);

    // A click on the ring beside the number opens nothing.
    const auto beside = at.translated (0.0f, 40.0f);
    size.mouseDown (TypingWindow::mouse (size, beside));
    size.mouseUp (TypingWindow::mouse (size, beside));
    CHECK (TypingWindow::fieldOf (size) == nullptr);

    // The second click of a double-click lands in the field.
    TypingWindow::click (size);
    auto* field = TypingWindow::fieldOf (size);
    REQUIRE (field != nullptr);
    field->mouseDown (TypingWindow::mouse (*field, { 10.0f, 10.0f }, 2));
    CHECK (TypingWindow::fieldOf (size) == nullptr);
    CHECK (p.getValue() == doctest::Approx (p.getDefaultValue()));

    // Two clicks inside an open field are the field's own.
    w.set (nebula::id::size, 500.0f);
    TypingWindow::click (size);
    field = TypingWindow::fieldOf (size);
    REQUIRE (field != nullptr);
    field->mouseDown (TypingWindow::mouse (*field, { 10.0f, 10.0f }, 1));
    field->mouseDown (TypingWindow::mouse (*field, { 10.0f, 10.0f }, 2));
    CHECK (TypingWindow::fieldOf (size) != nullptr);
    // Neither the wheel nor the arrow keys move the value under it.
    juce::MouseWheelDetails wheel;
    wheel.deltaY = 1.0f;
    size.mouseWheelMove (TypingWindow::mouse (size, at), wheel);
    CHECK (size.keyPressed (juce::KeyPress { juce::KeyPress::upKey }));
    CHECK (w.actual (nebula::id::size) == doctest::Approx (500.0f));
    field->onEscapeKey();

    // The number of MIX is beside its bar, and does not count as the bar's end.
    auto& mix = w.control ("mix");
    const float dry = w.actual (nebula::id::mix);
    TypingWindow::click (mix);
    CHECK (w.actual (nebula::id::mix) == dry);
    CHECK (TypingWindow::fieldOf (mix) != nullptr);
}

TEST_CASE ("a field takes the keyboard while it is open, and gives it back")
{
    TypingWindow w;
    w.editor->addToDesktop (0);
    w.editor->setVisible (true);
    w.editor->grabKeyboardFocus();
    const auto focused = [] { return juce::Component::getCurrentlyFocusedComponent(); };
    REQUIRE (focused() == w.editor.get());
    auto& size = w.control ("size");
    TypingWindow::click (size);
    auto* field = TypingWindow::fieldOf (size);
    REQUIRE (field != nullptr);
    CHECK (focused() == field);
    field->keyPressed (juce::KeyPress { '4', {}, '4' });
    field->keyPressed (juce::KeyPress { '0', {}, '0' });
    CHECK (field->getText() == "40");   // the old text was selected
    field->onReturnKey();
    CHECK (focused() == nullptr);
    CHECK (w.actual (nebula::id::size) == doctest::Approx (40.0f));

    // Opened with Enter, after Tab went to the control, the control has the keyboard again.
    size.grabKeyboardFocus();
    CHECK_FALSE (size.keyPressed (juce::KeyPress { juce::KeyPress::returnKey }));   // not when the host gave it the keyboard
    w.editor->keyPressed (juce::KeyPress { juce::KeyPress::tabKey });
    CHECK (size.keyPressed (juce::KeyPress { juce::KeyPress::returnKey }));
    field = TypingWindow::fieldOf (size);
    REQUIRE (field != nullptr);
    CHECK (focused() == field);
    field->onEscapeKey();
    CHECK (focused() == &size);
}

TEST_CASE ("real clicks and keys: one click types, two reset, and a click on another control closes")
{
    bool isAdv = false;
    SUBCASE ("in MAIN") {}
    SUBCASE ("in ADV") { isAdv = true; }
    TypingWindow w;
    w.editor->showView (isAdv ? View::adv : View::main);
    w.editor->setNebulaMode (nebula::ui::NebulaMode::off);
    w.editor->addToDesktop (0);
    w.editor->setVisible (true);
    auto* peer = w.editor->getPeer();
    REQUIRE (peer != nullptr);
    juce::int64 time = juce::Time::currentTimeMillis();
    const auto click = [&] (juce::Component& c, juce::Point<float> at)
    {
        const auto place = w.editor->getLocalPoint (&c, at);
        for (const auto buttons : { juce::ModifierKeys::noModifiers, juce::ModifierKeys::leftButtonModifier, juce::ModifierKeys::noModifiers })
            peer->handleMouseEvent (juce::MouseInputSource::InputSourceType::mouse, place, juce::ModifierKeys { buttons }, 0.0f, 0.0f, time += 20);
    };
    const auto wait = [&] { time += 5000; };
    for (const auto& id : { isAdv ? nebula::id::stretch : nebula::id::size, isAdv ? nebula::id::outLevel : nebula::id::mix })
    {
        CAPTURE (id.getParamID().toStdString());
        auto& control = w.control (id.getParamID());
        const auto number = control.numberArea().getCentre();
        w.processor.parameter (id).setValueNotifyingHost (0.4f);
        const float before = w.processor.parameter (id).getValue();
        wait();
        click (control, number);
        REQUIRE (TypingWindow::fieldOf (control) != nullptr);
        CHECK (w.processor.parameter (id).getValue() == before);
        peer->handleKeyPress (juce::KeyPress { '7', {}, '7' });
        CHECK (TypingWindow::fieldOf (control)->getText() == "7");
        wait();
        click (control, number);   // in the field
        CHECK (TypingWindow::fieldOf (control) != nullptr);
        wait();
        auto& other = w.control (isAdv ? "roam" : "density");
        click (other, other.numberArea().getCentre().translated (0.0f, -34.0f));   // its ring
        CHECK (TypingWindow::fieldOf (control) == nullptr);
        CHECK (TypingWindow::fieldOf (other) == nullptr);
        CHECK (w.processor.parameter (id).getValue() == before);
        wait();
        click (control, number);
        click (control, number);
        CHECK (TypingWindow::fieldOf (control) == nullptr);
        CHECK (w.processor.parameter (id).getValue() == w.processor.parameter (id).getDefaultValue());
        CHECK (juce::Component::getCurrentlyFocusedComponent() == nullptr);
    }
}

// Set NEBULA_SNAPSHOTS to a folder to look at the field.
TEST_CASE ("the field draws in each kind of control")
{
    TypingWindow w;
    const auto folder = juce::SystemStats::getEnvironmentVariable ("NEBULA_SNAPSHOTS", {});
    const auto save = [&] (const juce::String& name)
    {
        const auto image = w.editor->createComponentSnapshot (w.editor->getLocalBounds());
        REQUIRE (image.isValid());
        if (folder.isEmpty())
            return;
        juce::FileOutputStream out { juce::File { folder }.getChildFile (name + ".png") };
        out.setPosition (0);
        juce::PNGImageFormat {}.writeImageToStream (image, out);
    };
    w.editor->setWindowPercent (100);
    for (const char* id : { "size", "mix", "inLevel", "outLevel" })
        TypingWindow::click (w.control (id));
    auto& density = w.control ("density");
    density.mouseMove (TypingWindow::mouse (density, density.numberArea().getCentre()));
    save ("typing-main");
    w.editor->showView (View::adv);
    for (const auto* id : { "spread", "stretchTime", "monoLow" })
        TypingWindow::click (w.control (id));
    auto& width = w.control ("width");
    width.mouseMove (TypingWindow::mouse (width, width.numberArea().getCentre()));
    save ("typing-adv");
}

TEST_CASE ("SYNC closes the field, and in SYNC the field takes notes")
{
    TypingWindow w;
    auto& size = w.control ("size");
    TypingWindow::click (size);
    TypingWindow::fieldOf (size)->setText ("500", false);
    size.setSynced (true);
    CHECK (TypingWindow::fieldOf (size) == nullptr);
    CHECK (w.actual (nebula::id::size) == doctest::Approx (120.0f));
    TypingWindow::type (size, "1/16t");
    CHECK (w.shown (nebula::id::sizeNote) == "1/16T");
    TypingWindow::type (size, "350 ms");
    CHECK (w.shown (nebula::id::sizeNote) == "1/16T");
    CHECK (w.actual (nebula::id::size) == doctest::Approx (120.0f));
    size.setSynced (false);
    TypingWindow::type (size, "350");
    CHECK (w.actual (nebula::id::size) == doctest::Approx (350.0f));
    TypingWindow::click (size);
    w.editor = nullptr;   // closing the window with an open field
}
