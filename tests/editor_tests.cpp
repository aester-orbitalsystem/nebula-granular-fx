#include "modulation/LfoShapes.h"
#include "NebulaEditor.h"
#include "NebulaShaders.h"
#include "ui/AboutPanel.h"
#include "ui/Controls.h"
#include "ui/Hints.h"
#include "ui/LfoTabs.h"

#include <doctest.h>

using namespace nebula::ui;

namespace
{
// A window over a plugin. Mouse events go straight to a control, in its own design pixels.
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
    ValueControl& value (const juce::String& id) { return dynamic_cast<ValueControl&> (control (id)); }

    juce::String shown (const juce::ParameterID& id) const { return processor.parameter (id).getCurrentValueAsText(); }
    float actual (const juce::ParameterID& id) const
    {
        const auto& p = processor.parameter (id);
        return p.convertFrom0to1 (p.getValue());
    }

    static juce::MouseEvent mouse (juce::Component& c, juce::Point<float> at, juce::ModifierKeys mods = juce::ModifierKeys::leftButtonModifier)
    {
        const auto now = juce::Time::getCurrentTime();
        return { juce::Desktop::getInstance().getMainMouseSource(), at, mods, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, now, at, now, 1, false };
    }
    static void drag (juce::Component& c, juce::Point<float> from, juce::Point<float> distance, int extraMods = 0)
    {
        const juce::ModifierKeys mods { juce::ModifierKeys::leftButtonModifier | extraMods };
        c.mouseDown (mouse (c, from, mods));
        for (int i = 1; i <= 10; ++i)
            c.mouseDrag (mouse (c, from + distance * (static_cast<float> (i) / 10.0f), mods));
        c.mouseUp (mouse (c, from + distance, mods));
    }
};

struct Gestures final : juce::AudioProcessorParameter::Listener
{
    void parameterValueChanged (int, float) override { ++values; }
    void parameterGestureChanged (int, bool starting) override { (starting ? begins : ends)++; }
    int values = 0, begins = 0, ends = 0;
};
}

static void choose (Window& w, const char* algorithm)
{
    auto& p = w.processor.parameter (nebula::id::algorithm);
    p.setValueNotifyingHost (p.getValueForText (algorithm));
}

TEST_CASE ("dragging a ring up moves its parameter in one gesture, and Shift is finer")
{
    Window w;
    auto& p = w.processor.parameter (nebula::id::texture);
    p.setValueNotifyingHost (p.getValueForText ("25"));
    Gestures gestures;
    p.addListener (&gestures);
    Window::drag (w.control ("texture"), { 70, 50 }, { 0, -300 });
    CHECK (w.actual (nebula::id::texture) == doctest::Approx (75).epsilon (0.01));
    CHECK (gestures.begins == 1);
    CHECK (gestures.ends == 1);
    CHECK (gestures.values > 1);
    Window::drag (w.control ("texture"), { 70, 50 }, { 0, 270 }, juce::ModifierKeys::shiftModifier);
    CHECK (w.actual (nebula::id::texture) == doctest::Approx (65).epsilon (0.01));
    p.removeListener (&gestures);
}

TEST_CASE ("double-click resets, arrow keys and the wheel move by steps")
{
    Window w;
    auto& pitch = w.control ("pitch");
    pitch.keyPressed (juce::KeyPress { juce::KeyPress::upKey });
    pitch.keyPressed (juce::KeyPress { juce::KeyPress::upKey });
    CHECK (w.shown (nebula::id::pitch) == "+2");
    CHECK_FALSE (pitch.keyPressed (juce::KeyPress { juce::KeyPress::spaceKey }));
    juce::MouseWheelDetails wheel {};
    wheel.deltaY = -0.25f;
    pitch.mouseWheelMove (Window::mouse (pitch, { 70, 50 }, {}), wheel);
    CHECK (w.shown (nebula::id::pitch) == "+1");
    pitch.mouseDoubleClick (Window::mouse (pitch, { 70, 50 }));
    CHECK (w.shown (nebula::id::pitch) == "0");
}

TEST_CASE ("in SYNC the rings move the notes and keep the free values")
{
    Window w;
    CHECK (w.value ("size").text() == "120 ms");
    dynamic_cast<juce::Button&> (w.control ("sync")).setToggleState (true, juce::sendNotificationSync);
    CHECK (w.shown (nebula::id::sync) == "On");
    CHECK (w.value ("size").text() == "1/8");
    CHECK (w.value ("density").text() == "1/8");
    CHECK (w.value ("position").text() == "1/4");
    w.control ("size").keyPressed (juce::KeyPress { juce::KeyPress::upKey });
    CHECK (w.shown (nebula::id::sizeNote) == "1/4T");
    CHECK (w.actual (nebula::id::size) == doctest::Approx (120));
    CHECK (w.value ("lfo2Rate").text() == "1 BAR");
    dynamic_cast<juce::Button&> (w.control ("sync")).setToggleState (false, juce::sendNotificationSync);
    CHECK (w.value ("size").text() == "120 ms");
    CHECK (w.value ("lfo2Rate").text() == "0.50 Hz");
}

TEST_CASE ("MIX jumps to a click and follows the drag, but grabbing its end does not move it")
{
    Window w;
    auto& mix = w.control ("mix");
    const auto width = static_cast<float> (mix.getWidth() - MixSlider::nameWidth);
    Window::drag (mix, { width / 2 + 5, 12 }, { 0, 0 });
    CHECK (w.actual (nebula::id::mix) == doctest::Approx (50));
    Window::drag (mix, { 10 + (width - 20) * 0.25f, 12 }, { (width - 20) * 0.5f, 0 });
    CHECK (w.actual (nebula::id::mix) == doctest::Approx (75).epsilon (0.01));
}

TEST_CASE ("FREEZE toggles, and automation from the host shows in the window")
{
    Window w;
    auto& freeze = dynamic_cast<juce::Button&> (w.control ("freeze"));
    freeze.setToggleState (true, juce::sendNotificationSync);
    CHECK (w.shown (nebula::id::freeze) == "On");
    w.processor.parameter (nebula::id::freeze).setValueNotifyingHost (0.0f);
    CHECK_FALSE (freeze.getToggleState());
    w.processor.parameter (nebula::id::density).setValueNotifyingHost (1.0f);
    CHECK (w.value ("density").text() == juce::String::fromUTF8 ("\xc3\x97 64"));
}

TEST_CASE ("ADV reaches every LFO setting, and every parameter has a control")
{
    Window w;
    CHECK_FALSE (w.control ("lfo1Depth").isShowing());
    w.editor->showView (View::adv);
    CHECK_FALSE (w.control ("size").getParentComponent()->isVisible());
    CHECK (w.control ("lfo1Depth").getParentComponent()->getParentComponent()->isVisible());
    Window::drag (w.control ("lfo2Depth"), { 70, 50 }, { 0, 300 });
    CHECK (w.actual (nebula::id::lfo (2, "Depth")) == doctest::Approx (0).epsilon (0.02));
    CHECK (w.actual (nebula::id::lfo (1, "Depth")) == doctest::Approx (100));

    for (auto* p : w.processor.getParameters())
    {
        const auto id = dynamic_cast<juce::RangedAudioParameter*> (p)->getParameterID();
        if (! id.endsWith ("Note"))   // reached through its control in SYNC
            w.control (id);
    }
}

TEST_CASE ("a control that an LFO moves shows where it is now, and keeps its own value")
{
    Window w;
    const auto process = [&] (int blocks) {
        juce::AudioBuffer<float> audio (2, 480);
        juce::MidiBuffer midi;
        for (int i = 0; i < blocks; ++i)
        {
            audio.clear();
            w.processor.processBlock (audio, midi);
        }
        w.editor->showModulation();
    };
    const auto set = [&] (const juce::ParameterID& id, const char* text) {
        auto& p = w.processor.parameter (id);
        p.setValueNotifyingHost (p.getValueForText (text));
    };
    w.processor.prepareToPlay (48000, 480);
    process (10);
    CHECK (w.value ("size").live() < 0.0f);

    set (nebula::id::lfo (1, "Target"), "Size");
    set (nebula::id::lfo (1, "Shape"), "Square");
    set (nebula::id::lfo (1, "Depth"), "50");
    set (nebula::id::lfo (2, "Target"), "Mix");
    set (nebula::id::lfo (2, "Shape"), "Square");
    set (nebula::id::lfo (2, "Depth"), "-20");
    process (10);
    const auto& size = w.processor.parameter (nebula::id::size);
    CHECK (w.actual (nebula::id::size) == doctest::Approx (120));
    CHECK (size.convertFrom0to1 (w.value ("size").live()) == doctest::Approx (240).epsilon (0.01));
    CHECK (w.value ("mix").live() == doctest::Approx (0.3));
    CHECK (w.value ("texture").live() < 0.0f);
    process (110);   // the second half of the cycle, at 0.5 Hz
    CHECK (size.convertFrom0to1 (w.value ("size").live()) == doctest::Approx (60).epsilon (0.01));

    // In SYNC the mark is on the note in use: 1/8 doubled is 1/4.
    set (nebula::id::sync, "On");
    set (nebula::id::lfo (1, "RateNote"), "4 BARS");
    process (2);
    const auto& note = w.processor.parameter (nebula::id::sizeNote);
    const float moved = w.value ("size").live();
    CHECK ((moved == doctest::Approx (note.getValueForText ("1/4")) || moved == doctest::Approx (note.getValueForText ("1/16"))));
}

TEST_CASE ("the grain colours are off at first, and SYNC gives RETURN a note")
{
    Window w;
    for (const char* id : { "shape", "reverse", "memory", "stretch" })
        CHECK (w.value (id).text() == "0 %");
    CHECK (w.value ("stretchTime").text() == "2.00 s");
    dynamic_cast<juce::Button&> (w.control ("sync")).setToggleState (true, juce::sendNotificationSync);
    CHECK (w.value ("stretchTime").text() == "1 BAR");
}

TEST_CASE ("no algorithm is active at first, and choosing DRIFT shows its settings")
{
    Window w;
    CHECK (w.shown (nebula::id::algorithm) == "Off");
    CHECK_FALSE (w.control ("driftReach").isVisible());
    choose (w, "Drift");
    CHECK (w.control ("driftReach").isVisible());
    CHECK (w.value ("driftReach").text() == "500 ms");
    dynamic_cast<juce::Button&> (w.control ("sync")).setToggleState (true, juce::sendNotificationSync);
    CHECK (w.value ("driftReach").text() == "1/4");
    CHECK (w.value ("driftRate").text() == "2 BARS");
}

TEST_CASE ("choosing ORBIT shows its settings instead of DRIFT's, and PLAY works only in SYNC")
{
    Window w;
    auto& algorithm = w.processor.parameter (nebula::id::algorithm);
    algorithm.setValueNotifyingHost (algorithm.getValueForText ("Orbit"));
    CHECK_FALSE (w.control ("driftReach").isVisible());
    for (const char* id : { "orbitRadius", "orbitRate", "orbitGap", "orbitResonance", "orbitPlay" })
        CHECK (w.control (id).isVisible());
    CHECK (w.value ("orbitGap").text() == "250 ms");
    CHECK (w.shown (nebula::id::orbitResonance) == "1:2:4");
    CHECK_FALSE (w.control ("orbitPlay").isEnabled());
    dynamic_cast<juce::Button&> (w.control ("sync")).setToggleState (true, juce::sendNotificationSync);
    CHECK (w.control ("orbitPlay").isEnabled());
    CHECK (w.shown (nebula::id::orbitPlay) == "3-3-2");
    CHECK (w.value ("orbitGap").text() == "1/8");
    CHECK (w.value ("orbitRate").text() == "2 BARS");
}

TEST_CASE ("choosing HALO shows its four settings, and BLOOM is in notes in SYNC")
{
    Window w;
    choose (w, "Halo");
    CHECK_FALSE (w.control ("orbitRadius").isVisible());
    for (const char* id : { "haloGlow", "haloDiffuse", "haloBloom", "haloTint" })
        CHECK (w.control (id).isVisible());
    CHECK (w.value ("haloGlow").text() == "45 %");
    CHECK (w.value ("haloBloom").text() == "2.00 s");
    dynamic_cast<juce::Button&> (w.control ("sync")).setToggleState (true, juce::sendNotificationSync);
    CHECK (w.value ("haloBloom").text() == "1 BAR");
    auto& note = w.processor.parameter (nebula::id::haloBloomNote);
    note.setValueNotifyingHost (0.0f);
    CHECK (w.value ("haloBloom").text() == "1/8");
}

TEST_CASE ("choosing TIDE shows its four settings, and FLOW and RATE are in notes in SYNC")
{
    Window w;
    choose (w, "Tide");
    CHECK_FALSE (w.control ("haloGlow").isVisible());
    for (const char* id : { "tideFlow", "tideRate", "tideSwell", "tideWaves" })
        CHECK (w.control (id).isVisible());
    CHECK (w.value ("tideFlow").text() == "250 ms");
    CHECK (w.value ("tideWaves").text() == "1.0");
    dynamic_cast<juce::Button&> (w.control ("sync")).setToggleState (true, juce::sendNotificationSync);
    CHECK (w.value ("tideFlow").text() == "1/8");
    CHECK (w.value ("tideRate").text() == "2 BARS");
}

TEST_CASE ("choosing AFTERIMAGE shows its four settings, and RATE and LINGER are in notes in SYNC")
{
    Window w;
    choose (w, "Afterimage");
    CHECK_FALSE (w.control ("tideFlow").isVisible());
    for (const char* id : { "afterExpose", "afterRate", "afterLinger", "afterBlur" })
        CHECK (w.control (id).isVisible());
    CHECK (w.value ("afterExpose").text() == "68 %");
    CHECK (w.value ("afterRate").text() == "1.10 Hz");
    dynamic_cast<juce::Button&> (w.control ("sync")).setToggleState (true, juce::sendNotificationSync);
    CHECK (w.value ("afterRate").text() == "1/4D");
    CHECK (w.value ("afterLinger").text() == "4 BARS");
    auto& longest = w.processor.parameter (nebula::id::afterLingerNote);
    longest.setValueNotifyingHost (1.0f);
    CHECK (w.value ("afterLinger").text() == "8 BARS");
}

TEST_CASE ("a notch of the wheel moves a ring a little, and a note by one")
{
    Window w;
    juce::MouseWheelDetails notch {};
    notch.deltaY = 0.234f;
    auto& texture = w.control ("texture");
    const float before = w.actual (nebula::id::texture);
    texture.mouseWheelMove (Window::mouse (texture, { 70, 50 }, {}), notch);
    CHECK (w.actual (nebula::id::texture) - before == doctest::Approx (1.5).epsilon (0.1));
    dynamic_cast<juce::Button&> (w.control ("sync")).setToggleState (true, juce::sendNotificationSync);
    auto& size = w.control ("size");
    const float note = w.actual (nebula::id::sizeNote);
    size.mouseWheelMove (Window::mouse (size, { 70, 50 }, {}), notch);
    CHECK (w.actual (nebula::id::sizeNote) == doctest::Approx (note + 1.0f));
}

TEST_CASE ("a project saved with DRIFT still opens with DRIFT")
{
    // Adding algorithms changes the scale of the parameter, but projects store its index.
    NebulaProcessor old;
    auto& p = old.parameter (nebula::id::algorithm);
    p.setValueNotifyingHost (p.getValueForText ("Drift"));
    juce::MemoryBlock data;
    old.getStateInformation (data);
    const auto xml = juce::AudioProcessor::getXmlFromBinary (data.getData(), static_cast<int> (data.getSize()));
    REQUIRE (xml != nullptr);
    const auto* saved = xml->getChildByAttribute ("id", "algorithm");
    REQUIRE (saved != nullptr);
    CHECK (saved->getDoubleAttribute ("value") == 1.0);
}

TEST_CASE ("a new window opens at 100 %, which is 1080 x 540")
{
    Window w;
    CHECK (w.editor->getWidth() == 1080);
    CHECK (w.editor->getHeight() == 540);
    w.editor->setWindowPercent (150);
    w.editor->setWindowPercent (100);
    CHECK (w.editor->getWidth() == 1080);
}

TEST_CASE ("the window size and the nebula's quality are saved with the project")
{
    juce::MemoryBlock data;
    {
        Window w;
        w.editor->setWindowPercent (125);
        w.editor->setNebulaMode (NebulaMode::light);
        w.processor.getStateInformation (data);
    }
    NebulaProcessor restored;
    restored.setStateInformation (data.getData(), static_cast<int> (data.getSize()));
    const std::unique_ptr<juce::AudioProcessorEditor> editor { restored.createEditor() };
    CHECK (editor->getWidth() == 1350);
    CHECK (editor->getHeight() == 675);
    CHECK (restored.nebulaMode == static_cast<int> (NebulaMode::light));
}

TEST_CASE ("closing the window during a drag ends the gesture")
{
    Window w;
    Gestures gestures;
    auto& p = w.processor.parameter (nebula::id::size);
    p.addListener (&gestures);
    auto& size = w.control ("size");
    size.mouseDown (Window::mouse (size, { 70, 50 }));
    w.editor.reset();
    CHECK (gestures.ends == 1);
    p.removeListener (&gestures);
}

TEST_CASE ("a menu in ADV chooses what FREEZE does")
{
    Window w;
    w.editor->showView (View::adv);
    CHECK (w.control ("freezeMode").getParentComponent() == w.control ("roam").getParentComponent());
    CHECK (w.shown (nebula::id::freezeMode) == "Hold");
    auto& p = w.processor.parameter (nebula::id::freezeMode);
    p.setValueNotifyingHost (p.getValueForText ("Loop bar"));
    CHECK (w.shown (nebula::id::freezeMode) == "Loop bar");
}

TEST_CASE ("every choice fits in its box")
{
    Window w;
    w.editor->showView (View::adv);
    for (const char* id : { "algorithm", "freezeMode", "freezeStart", "freezeLength", "orbitResonance", "orbitPlay", "siftSize", "recastMatter", "recastScale", "recastKey" })
    {
        auto& box = dynamic_cast<nebula::ui::ChoiceBox&> (w.control (id));
        for (const auto& name : w.processor.parameter ({ id, 1 }).getAllValueStrings())
            CHECK_MESSAGE (box.fits (name), (juce::String (id) + " " + name).toStdString());
    }
}

TEST_CASE ("ADV sets when FREEZE starts and how much it repeats")
{
    Window w;
    w.editor->showView (View::adv);
    CHECK (w.shown (nebula::id::freezeStart) == "Free");
    CHECK (w.shown (nebula::id::freezeLength) == "1 BAR");
    // A held moment has no length.
    CHECK_FALSE (w.control ("freezeLength").isEnabled());
    auto& mode = w.processor.parameter (nebula::id::freezeMode);
    mode.setValueNotifyingHost (mode.getValueForText ("Loop bar"));
    CHECK (w.control ("freezeLength").isEnabled());
    CHECK (w.control ("freezeStart").isEnabled());
}

namespace
{
void set (Window& w, const juce::ParameterID& id, const char* text)
{
    auto& p = w.processor.parameter (id);
    p.setValueNotifyingHost (p.getValueForText (text));
}

// Plays a pulsing chord, or silence, while the window keeps drawing.
void playSound (Window& w, double seconds, float level)
{
    juce::AudioBuffer<float> audio (2, 480);
    juce::MidiBuffer midi;
    static int time = 0;
    for (int block = 0; block < juce::roundToInt (100.0 * seconds); ++block)
    {
        for (int i = 0; i < 480; ++i, ++time)
        {
            const double t = time / 48000.0;
            const double pulse = std::exp (-3.0 * std::fmod (t, 0.6));
            for (int c = 0; c < 2; ++c)
                audio.setSample (c, i, level * static_cast<float> (pulse * (std::sin (1382.0 * t) + std::sin ((2073.0 + 3.0 * c) * t))));
        }
        w.processor.processBlock (audio, midi);
        w.editor->showModulation();
        if (block % 3 == 2)
        {
            w.editor->showSound (0.03f);
            w.editor->showLfos (0.03f);
        }
    }
}

// How much a part of the window changes between two pictures.
int differences (const juce::Image& a, const juce::Image& b, juce::Rectangle<int> area)
{
    int count = 0;
    for (int y = area.getY(); y < area.getBottom(); ++y)
        for (int x = area.getX(); x < area.getRight(); ++x)
            count += a.getPixelAt (x, y) != b.getPixelAt (x, y) ? 1 : 0;
    return count;
}
}

TEST_CASE ("ADV shows the grains while there is sound, and only faint threads in silence")
{
    Window w;
    w.processor.prepareToPlay (48000, 480);
    w.editor->showView (View::adv);
    set (w, nebula::id::jitter, "50");
    const auto picture = [&] { return w.editor->createComponentSnapshot (w.editor->getLocalBounds()); };
    const auto panel = [&] (const char* id) { return w.editor->getLocalArea (w.control (id).getParentComponent(), w.control (id).getParentComponent()->getLocalBounds()); };
    // The upper part of three panels, where the pictures are.
    const auto grain = panel ("shape").withTrimmedBottom (100), position = panel ("roam").withTrimmedBottom (100), spatial = panel ("width").withTrimmedBottom (100);

    playSound (w, 1.0, 0.3f);
    const auto first = picture();
    playSound (w, 0.3, 0.3f);
    const auto second = picture();
    CHECK (differences (first, second, grain) > 200);
    CHECK (differences (first, second, position) > 100);
    CHECK (differences (first, second, spatial) > 20);

    // How many pixels are bright.
    const auto shining = [] (const juce::Image& image, juce::Rectangle<int> area)
    {
        int count = 0;
        for (int y = area.getY(); y < area.getBottom(); ++y)
            for (int x = area.getX(); x < area.getRight(); ++x)
                count += image.getPixelAt (x, y).getPerceivedBrightness() > 0.5f ? 1 : 0;
        return count;
    };
    playSound (w, 8.0, 0.0f);
    const auto silent = picture();
    CHECK (shining (silent, grain) < shining (second, grain));
    CHECK (shining (silent, spatial) < shining (second, spatial));
}

TEST_CASE ("grains are reported only while ADV is open")
{
    Window w;
    w.processor.prepareToPlay (48000, 480);
    auto& feed = w.processor.visualFeed();
    CHECK_FALSE (feed.wantsGrains());
    w.editor->showView (View::adv);
    CHECK (feed.wantsGrains());
    w.editor->showView (View::main);
    CHECK_FALSE (feed.wantsGrains());
    w.editor->showView (View::adv);
    w.editor.reset();
    CHECK_FALSE (feed.wantsGrains());
}

TEST_CASE ("TEXTURE marks what it adds to SPREAD, JITTER and RANGE")
{
    Window w;
    w.processor.prepareToPlay (48000, 480);
    w.editor->showView (View::adv);
    set (w, nebula::id::texture, "0");
    playSound (w, 0.1, 0.1f);
    for (const char* id : { "spread", "jitter", "range" })
        CHECK (w.value (id).live() < 0.0f);
    set (w, nebula::id::texture, "50");
    set (w, nebula::id::spread, "20");
    set (w, nebula::id::range, "100");
    playSound (w, 0.1, 0.1f);
    w.editor->showModulation();
    CHECK (w.value ("spread").added() == doctest::Approx (0.7));
    CHECK (w.value ("jitter").added() == doctest::Approx (0.5));
    const auto& range = w.processor.parameter (nebula::id::range);
    CHECK (range.convertFrom0to1 (w.value ("range").added()) == doctest::Approx (550).epsilon (0.01));   // 450 ms from TEXTURE
    for (const char* id : { "spread", "jitter", "range" })
        CHECK (w.value (id).live() < 0.0f);   // the violet mark is for LFOs
    CHECK (w.control ("spread").getHelpText() == "Scatters the grains from left to right. TEXTURE adds 50 %");
    CHECK (w.control ("jitter").getHelpText() == "Makes the grains uneven. TEXTURE adds 50 %");
    CHECK (w.control ("range").getHelpText() == "Picks from a wider stretch of the past. TEXTURE adds 450 ms");
    w.editor->showHintOf (&w.control ("range"));
    const auto& header = dynamic_cast<Header&> (*w.control ("sync").getParentComponent());
    CHECK (juce::GlyphArrangement::getStringWidth (Header::hintFont(), header.shownHint()) < header.hintArea().getWidth());

    // An LFO's mark still shows the sum.
    w.editor->lfoLinks().set ({ 0, nebula::ModTarget::spread }, 0.01f);
    w.editor->showModulation();
    CHECK (w.value ("spread").live() == doctest::Approx (0.7).epsilon (0.03));

    // In SYNC it goes back by whole notes of DENSITY: two of 1/8, after the 1/4 of RANGE.
    set (w, nebula::id::sync, "On");
    set (w, nebula::id::rangeNote, "1/4");
    set (w, nebula::id::densityNote, "1/8");
    w.editor->showModulation();
    const auto& notes = w.processor.parameter (nebula::id::rangeNote);
    CHECK (w.value ("range").added() == doctest::Approx (notes.convertTo0to1 (notes.convertFrom0to1 (notes.getValueForText ("1/2")))).epsilon (0.01));

    set (w, nebula::id::texture, "0");
    w.editor->showModulation();
    CHECK (w.value ("spread").added() < 0.0f);
    CHECK (w.control ("spread").getHelpText() == hintFor ("spread"));
}

TEST_CASE ("the LFO tabs show one LFO at a time")
{
    Window w;
    CHECK (w.control ("lfo1Rate").isVisible());
    CHECK_FALSE (w.control ("lfo2Rate").isVisible());
    dynamic_cast<juce::Button&> (w.control ("LFO 2")).setToggleState (true, juce::sendNotificationSync);
    CHECK_FALSE (w.control ("lfo1Rate").isVisible());
    CHECK (w.control ("lfo2Rate").isVisible());
    CHECK (w.control ("lfo2Target").isVisible());
    dynamic_cast<juce::Button&> (w.control ("LFO 1")).setToggleState (true, juce::sendNotificationSync);
    CHECK (w.control ("lfo1Rate").isVisible());
}

namespace
{
juce::Point<float> middleOf (juce::Component& c) { return c.getLocalBounds().toFloat().getCentre(); }
juce::Point<float> ringOf (juce::Component& c) { return { 0.5f * static_cast<float> (c.getWidth()), 46.0f }; }   // in ADV
juce::Point<float> dotOf (juce::Component& c) { return ringOf (c).translated (0.0f, 39.0f); }

// From an LFO's tab to a place on another control, and lets go.
void carry (Window& w, const char* tab, juce::Component& to, juce::Point<float> place, bool letGo = true)
{
    auto& from = w.control (tab);
    const auto end = from.getLocalPoint (&to, place);
    from.mouseDown (Window::mouse (from, { 40, 17 }));
    from.mouseDrag (Window::mouse (from, { 60, 17 }));
    from.mouseDrag (Window::mouse (from, end));
    if (letGo)
        from.mouseUp (Window::mouse (from, end));
}

void click (juce::Component& c, juce::Point<float> at)
{
    c.mouseDown (Window::mouse (c, at));
    c.mouseUp (Window::mouse (c, at));
}

void doubleClick (juce::Component& c, juce::Point<float> at)
{
    click (c, at);
    click (c, at);
    c.mouseDoubleClick (Window::mouse (c, at));
}
}

TEST_CASE ("an LFO is dragged from its tab onto the controls that it moves")
{
    using nebula::ModTarget;
    Window w;
    w.editor->showView (View::adv);
    choose (w, "Orbit");
    auto& spread = w.control ("spread");
    carry (w, "LFO 2", spread, ringOf (spread));
    carry (w, "LFO 2", w.control ("orbitRate"), ringOf (w.control ("orbitRate")));
    CHECK (w.processor.lfoAmounts().get (1, ModTarget::spread) == 0.3f);
    CHECK (w.processor.lfoAmounts().get (1, ModTarget::orbitRate) == 0.3f);
    CHECK (w.processor.lfoAmounts().count (0) == 0);
    CHECK (w.control ("lfo2Rate").isVisible());   // the tab follows
    w.editor->showModulation();
    CHECK (w.control ("lfo2Target").getHelpText() == "LFO 2 moves SPREAD, RATE");

    // Again on the same one changes nothing, and neither does a place that no LFO reaches.
    w.processor.setLfoAmount (1, ModTarget::spread, -0.7f);
    carry (w, "LFO 2", spread, ringOf (spread));
    CHECK (w.processor.lfoAmounts().get (1, ModTarget::spread) == -0.7f);
    carry (w, "LFO 1", w.control ("inLevel"), middleOf (w.control ("inLevel")));
    carry (w, "LFO 1", w.control ("lfo2Rate"), ringOf (w.control ("lfo2Rate")));
    carry (w, "LFO 1", w.control ("algorithm"), middleOf (w.control ("algorithm")));
    CHECK (w.processor.lfoAmounts().count (0) == 0);

    // A small slip of the mouse is still a click.
    auto& tab = w.control ("LFO 1");
    Window::drag (tab, { 40, 17 }, { 4, 0 });
    CHECK (w.processor.lfoAmounts().count (0) == 0);
}

TEST_CASE ("while an LFO is carried, the controls that it cannot move fade")
{
    Window w;
    w.editor->showView (View::adv);
    auto& spread = w.control ("spread");
    carry (w, "LFO 1", spread, ringOf (spread), false);
    CHECK (spread.getAlpha() == 1.0f);
    CHECK (w.control ("outLevel").getAlpha() < 0.5f);
    CHECK (w.control ("lfo1Rate").getAlpha() < 0.5f);
    CHECK (w.control ("pitch").getAlpha() < 0.5f);
    auto& header = dynamic_cast<Header&> (*w.control ("sync").getParentComponent());
    CHECK (header.shownHint() == "Release to move SPREAD with LFO 1");
    auto& tab = w.control ("LFO 1");
    tab.mouseUp (Window::mouse (tab, tab.getLocalPoint (&spread, ringOf (spread))));
    CHECK (w.control ("outLevel").getAlpha() == 1.0f);
}

TEST_CASE ("the dot sets how far an LFO moves a control, from -100 to 100 %, and a double-click removes it")
{
    using nebula::ModTarget;
    Window w;
    w.editor->showView (View::adv);
    auto& jitter = w.value ("jitter");
    const auto amount = [&] { return w.processor.lfoAmounts().get (0, ModTarget::jitter); };
    w.processor.setLfoAmount (0, ModTarget::jitter, 0.3f);
    w.editor->showModulation();
    const float before = jitter.proportion();
    CHECK (jitter.hitTest (jitter.getWidth() / 2, 90));   // the part of the dot below the ring
    click (jitter, dotOf (jitter));
    CHECK (amount() == 0.3f);
    Window::drag (jitter, dotOf (jitter), { 0, -45 });
    CHECK (*amount() == doctest::Approx (0.6).epsilon (0.01));
    Window::drag (jitter, dotOf (jitter), { 0, 75 }, juce::ModifierKeys::shiftModifier);
    CHECK (*amount() == doctest::Approx (0.5).epsilon (0.01));
    Window::drag (jitter, dotOf (jitter), { 0, 400 });
    CHECK (amount() == -1.0f);
    Window::drag (jitter, dotOf (jitter), { 0, -149 });
    CHECK (amount() == 0.0f);   // it settles on zero, and stays
    CHECK (jitter.proportion() == before);

    // Two clicks on two different things are no double-click.
    click (jitter, dotOf (jitter));
    click (jitter, ringOf (jitter));
    jitter.mouseDoubleClick (Window::mouse (jitter, ringOf (jitter)));
    CHECK (amount().has_value());
    doubleClick (jitter, dotOf (jitter));
    CHECK_FALSE (amount().has_value());
    CHECK (jitter.proportion() == before);
}

TEST_CASE ("the end of an arc follows the mouse")
{
    using nebula::ModTarget;
    Window w;
    w.editor->showView (View::adv);
    set (w, nebula::id::spread, "50");
    auto& spread = w.value ("spread");
    w.processor.setLfoAmount (0, ModTarget::spread, 0.2f);
    w.editor->showModulation();
    const auto at = [&] (double place, float radius)   // on the control's travel
    {
        return ringOf (spread).getPointOnCircumference (radius, static_cast<float> ((-0.75 + 1.5 * place) * juce::MathConstants<double>::pi));
    };
    const float outside = 43.6f;
    CHECK (spread.hitTest (juce::roundToInt (at (0.65, outside).x), juce::roundToInt (at (0.65, outside).y)));
    spread.mouseDown (Window::mouse (spread, at (0.69, outside)));
    for (double place = 0.7; place < 0.895; place += 0.01)
        spread.mouseDrag (Window::mouse (spread, at (place, outside)));
    spread.mouseUp (Window::mouse (spread, at (0.89, outside)));
    CHECK (*w.processor.lfoAmounts().get (0, ModTarget::spread) == doctest::Approx (0.4).epsilon (0.02));
    CHECK (spread.proportion() == doctest::Approx (0.5));
}

TEST_CASE ("on MAIN, assigned controls show their dots, and MIX has them beside its name")
{
    using nebula::ModTarget;
    Window w;
    auto& mix = w.value ("mix");
    CHECK_FALSE (mix.hitTest (mix.getWidth() - 69, mix.getHeight() / 2));
    w.processor.setLfoAmount (1, ModTarget::mix, 0.3f);
    w.editor->showModulation();
    CHECK (mix.hitTest (mix.getWidth() - 69, mix.getHeight() / 2));
    Window::drag (mix, { static_cast<float> (mix.getWidth()) - 69.0f, 30.0f }, { 0, -30 });
    CHECK (*w.processor.lfoAmounts().get (1, ModTarget::mix) == doctest::Approx (0.5).epsilon (0.01));
    CHECK (mix.proportion() == doctest::Approx (0.5));
    // Dropped there from ADV, in the view that the carried LFO opened.
    w.editor->showView (View::adv);
    auto& size = w.control ("size");
    auto& tab = w.control ("LFO 1");
    carry (w, "LFO 1", w.control ("spread"), ringOf (w.control ("spread")), false);
    w.editor->showView (View::main);
    const auto place = tab.getLocalPoint (&size, juce::Point<float> { 70.0f, 58.0f });
    tab.mouseDrag (Window::mouse (tab, place));
    tab.mouseUp (Window::mouse (tab, place));
    CHECK (w.processor.lfoAmounts().get (0, ModTarget::size) == 0.3f);
}

TEST_CASE ("TARGETS lists what an LFO moves, sets how far and removes")
{
    using nebula::ModTarget;
    Window w;
    w.editor->showView (View::adv);
    for (const auto t : { ModTarget::size, ModTarget::orbitRate, ModTarget::pan, ModTarget::linger, ModTarget::range, ModTarget::monoLow, ModTarget::returns })
        w.processor.setLfoAmount (0, t, 0.3f);
    w.editor->showModulation();
    auto& list = dynamic_cast<TargetList&> (w.control ("targets"));
    CHECK_FALSE (list.isVisible());
    juce::NullCheckedInvocation::invoke (dynamic_cast<juce::Button&> (w.control ("lfo1Target")).onClick);
    w.editor->showModulation();
    CHECK (list.isVisible());
    CHECK_FALSE (w.control ("lfo1Rate").isVisible());

    const auto amounts = [&] { return w.processor.lfoAmounts(); };
    Window::drag (list, list.bar (0).getCentre(), { -53, 0 });   // half the bar
    CHECK (*amounts().get (0, ModTarget::size) == doctest::Approx (-0.7).epsilon (0.01));
    click (list, list.cross (0).getCentre());
    CHECK_FALSE (amounts().get (0, ModTarget::size).has_value());
    CHECK (amounts().count (0) == 6);
    list.mouseWheelMove (Window::mouse (list, list.bar (1).getCentre(), {}), { 0.0f, -0.23f, false, false, false });
    doubleClick (list, list.bar (0).getCentre());   // the second of the six
    CHECK (amounts().count (0) == 5);
    CHECK (amounts().get (0, ModTarget::position) == std::nullopt);
    click (list, list.back().getCentre());
    CHECK_FALSE (list.isVisible());
    CHECK (w.control ("lfo1Rate").isVisible());
}

TEST_CASE ("IN and OUT start at 0 dB, 70 % up, and a click does not move them")
{
    Window w;
    for (const char* id : { "inLevel", "outLevel" })
    {
        auto& bar = w.value (id);
        CHECK (bar.text() == "0.0 dB");
        CHECK (bar.proportion() == doctest::Approx (0.7f).epsilon (0.001));
        Window::drag (bar, { 36, 100 }, { 0, 0 });
        CHECK (bar.text() == "0.0 dB");
        Window::drag (bar, { 36, 300 }, { 0, 554 });
        CHECK (bar.proportion() == 0.0f);
        CHECK (bar.text().startsWith ("-"));
        bar.mouseDoubleClick (Window::mouse (bar, { 36, 100 }));
        CHECK (bar.text() == "0.0 dB");
    }
    set (w, nebula::id::inLevel, "-60");
    CHECK (w.processor.settings().inGain == 0.0f);
    set (w, nebula::id::outLevel, "6");
    CHECK (w.processor.settings().outGain == doctest::Approx (1.995f).epsilon (0.001));
}

TEST_CASE ("the new settings are neutral in a new project, and SYNC gives RANGE a note")
{
    Window w;
    const auto s = w.processor.settings();
    CHECK ((s.spread == 0.0f && s.jitter == 0.0f && s.rangeMs == 0.0f && s.rangeNote.inQuarters (4.0) == 0.0 && s.roam == 0.0f));
    CHECK ((s.width == 1.0f && s.pan == 0.0f && s.monoLowHz == 40.0f && s.texture == 0.0f && s.inGain == 1.0f && s.outGain == 1.0f));
    CHECK (w.value ("monoLow").text() == "40 Hz");
    set (w, nebula::id::monoLow, "20");
    CHECK (w.value ("monoLow").text() == "OFF");
    CHECK (w.processor.settings().monoLowHz == 0.0f);
    CHECK (w.value ("pan").text() == "C");
    set (w, nebula::id::pan, "-30");
    CHECK (w.value ("pan").text() == "L 30");
    set (w, nebula::id::sync, "On");
    CHECK (w.value ("range").text() == "0");
    set (w, nebula::id::rangeNote, "1/4");
    CHECK (w.processor.settings().rangeNote.inQuarters (4.0) == doctest::Approx (1.0));
}

TEST_CASE ("PANIC and BYPASS stay in the lower corners of every view")
{
    Window w;
    w.editor->setNebulaMode (NebulaMode::off);
    w.editor->setWindowPercent (100);
    w.editor->setVisible (true);
    auto& panic = dynamic_cast<juce::Button&> (w.control ("panic"));
    auto& bypass = dynamic_cast<juce::Button&> (w.control ("bypass"));
    for (const auto view : { View::main, View::adv, View::fx })
    {
        w.editor->showView (view);
        for (auto* button : { &panic, &bypass })
            CHECK (w.editor->getComponentAt (w.editor->getLocalArea (button, button->getLocalBounds()).getCentre()) == button);
    }
    set (w, nebula::id::freeze, "On");
    set (w, nebula::id::size, "432");
    panic.onClick();
    CHECK (w.shown (nebula::id::freeze) == "Off");
    CHECK (w.shown (nebula::id::size) == "432");

    // The button, the host's switch and the window agree.
    CHECK (w.processor.getBypassParameter() == &w.processor.parameter (nebula::id::bypass));
    bypass.setToggleState (true, juce::sendNotificationSync);
    CHECK (w.processor.isBypassed());
    CHECK (bypass.getHelpText().startsWith ("Bypassed"));
    auto& main = *w.control ("size").getParentComponent();
    w.editor->showView (View::main);
    for (int i = 0; i < 60; ++i)
        w.editor->followSwitches (0.016f);
    CHECK (main.getAlpha() == doctest::Approx (0.28f).epsilon (0.02));
    CHECK (bypass.getParentComponent()->getAlpha() == 1.0f);
    w.processor.getBypassParameter()->setValueNotifyingHost (0.0f);
    CHECK_FALSE (bypass.getToggleState());
    for (int i = 0; i < 60; ++i)
        w.editor->followSwitches (0.016f);
    CHECK (main.getAlpha() == 1.0f);
}

TEST_CASE ("both views lie on the nebula, which keeps its place")
{
    Window w;
    w.editor->setNebulaMode (NebulaMode::off);
    w.editor->setWindowPercent (100);
    w.editor->setVisible (true);
    auto& nebula = *w.control ("shape").findParentComponentOfClass<NebulaView>();
    const auto place = nebula.getBounds();
    // The controls of the open view get the clicks, where they are seen.
    const auto clicked = [&] (const juce::String& id)
    {
        auto& control = w.control (id);
        auto* found = w.editor->getComponentAt (w.editor->getLocalArea (&control, control.getLocalBounds()).getCentre());
        return found != nullptr && (found == &control || control.isParentOf (found));
    };
    CHECK (clicked ("mix"));
    CHECK_FALSE (clicked ("shape"));

    w.editor->showView (View::adv);
    CHECK (nebula.getBounds() == place);
    CHECK (clicked ("shape"));
    CHECK_FALSE (clicked ("mix"));

    w.editor->setWindowPercent (150);
    CHECK (nebula.getBottom() == w.editor->getHeight());
    CHECK (clicked ("shape"));
    w.editor->setWindowPercent (100);
    w.editor->showView (View::main);
    CHECK (nebula.getBounds() == place);
    CHECK (clicked ("mix"));
}

TEST_CASE ("one view goes out before the other appears, and asking for the open view does nothing")
{
    ViewSwitch fade;
    fade.go (View::adv);
    bool bothOut = false;
    for (float last = 1.0f; fade.isMoving();)
    {
        fade.advance (1.0f / 60.0f);
        CHECK (fade.of (View::main) * fade.of (View::adv) == 0.0f);
        CHECK (fade.of (View::main) <= last);
        CHECK (fade.besideMain() == fade.of (View::adv));
        last = fade.of (View::main);
        bothOut = bothOut || last + fade.of (View::adv) < 0.05f;
    }
    CHECK (bothOut);
    CHECK (fade.of (View::adv) == 1.0f);
    fade.go (View::adv);
    CHECK_FALSE (fade.isMoving());
    CHECK (fade.of (View::adv) == 1.0f);

    // IN and OUT stay between ADV and FX.
    fade.go (View::fx);
    while (fade.isMoving())
    {
        fade.advance (1.0f / 60.0f);
        CHECK (fade.of (View::adv) * fade.of (View::fx) == 0.0f);
        CHECK (fade.besideMain() == 1.0f);
    }
    CHECK (fade.of (View::fx) == 1.0f);

    // Turning back halfway starts from there.
    fade.go (View::main);
    fade.advance (0.06f);
    const float now = fade.of (View::fx);
    CHECK (now < 1.0f);
    fade.go (View::fx);
    CHECK (fade.of (View::fx) == now);
}

TEST_CASE ("in FX each effect has a switch, is off at first, and its knobs work either way")
{
    Window w;
    w.editor->showView (View::fx);
    for (const auto& [on, knob] : { std::pair { "siftOn", "siftTilt" }, std::pair { "smearOn", "smearAmount" }, std::pair { "combOn", "combFreq" }, std::pair { "sinkOn", "sinkCycle" },
                                    std::pair { "recastOn", "recastNotes" }, std::pair { "auroraOn", "auroraWidth" } })
    {
        auto& button = dynamic_cast<juce::Button&> (w.control (on));
        const auto& p = w.processor.parameter ({ on, 1 });
        CHECK (p.getValue() == 0.0f);
        CHECK (w.control (knob).getAlpha() < 0.5f);
        CHECK (button.getHelpText().startsWith ("Off. "));
        const float before = w.value (knob).proportion();
        Window::drag (w.control (knob), { 40, 40 }, { 0, -200 });
        CHECK (w.value (knob).proportion() > before);
        button.setToggleState (true, juce::sendNotificationSync);
        CHECK (p.getValue() == 1.0f);
        CHECK (w.control (knob).getAlpha() == 1.0f);
        CHECK_FALSE (button.getHelpText().startsWith ("Off. "));
    }
    CHECK (w.processor.settings().sift.on);
    CHECK (w.processor.settings().sink.on);
}

TEST_CASE ("RECAST plays without a scale at first, and presets keep SCALE, KEY and RETUNE")
{
    Window w;
    w.editor->showView (View::fx);
    CHECK (w.processor.settings().recast.scale == nebula::Scale::off);
    const auto before = w.processor.capturePreset ("Before", {});
    const auto choose = [&] (const juce::ParameterID& id, const juce::String& text)
    {
        auto& p = w.processor.parameter (id);
        p.setValueNotifyingHost (p.getValueForText (text));
    };
    const auto isDim = [&] (const char* id) { return w.control (id).getAlpha() < 0.9f; };
    CHECK (isDim ("recastKey"));
    choose (nebula::id::recastScale, "HARMONIC");
    choose (nebula::id::recastKey, "F#");
    choose (nebula::id::recastRetune, "120");
    CHECK_FALSE (isDim ("recastKey"));
    const auto isAsked = [&]
    {
        const auto now = w.processor.settings().recast;
        return now.scale == nebula::Scale::harmonic && now.key == 6 && std::abs (now.retuneMs - 120.0f) < 0.1f;
    };
    CHECK (isAsked());
    const auto scaled = w.processor.capturePreset ("Scaled", {});
    auto old = scaled;   // from before SCALE
    for (const char* id : { "recastScale", "recastKey", "recastRetune" })
        old.values.remove (id);
    w.processor.loadPreset (old);
    CHECK (w.processor.settings().recast.scale == nebula::Scale::off);
    w.processor.loadPreset (scaled);
    CHECK (isAsked());
    w.processor.loadPreset (before);
    CHECK (w.processor.settings().recast.scale == nebula::Scale::off);
}

TEST_CASE ("in SYNC the lengths in FX are notes, and CYCLE is always in bars")
{
    Window w;
    w.editor->showView (View::fx);
    CHECK (w.value ("sinkCycle").text() == "8 BARS");
    CHECK (w.value ("combFreq").text() == "87 Hz");
    CHECK (w.value ("recastNotes").text() == "5");
    CHECK (w.value ("sinkDepth").text() == "4.0 st");
    w.processor.parameter (nebula::id::sync).setValueNotifyingHost (1.0f);
    CHECK (w.value ("sinkCycle").text() == "8 BARS");
    CHECK (w.value ("combFreq").text() == "87 Hz");
    CHECK (w.value ("combRing").text() == "1/2");
    CHECK (w.value ("smearLength").text() == "1/2");
    CHECK (w.value ("sinkTail").text() == "4 BARS");
    const auto now = w.processor.settings();
    CHECK (now.sink.cycle.bars == 8.0);
    CHECK (now.sink.tailNote.bars == 4.0);
    CHECK (now.sift.size == 1024);
    CHECK (now.recast.matter == nebula::Matter::saw);
    CHECK (now.recast.notes == 5);
}

TEST_CASE ("a click on an LFO opens its settings in FX, and another click closes them")
{
    Window w;
    w.editor->showView (View::fx);
    auto& fx = dynamic_cast<FxView&> (*w.control ("siftTilt").getParentComponent()->getParentComponent());
    auto& modulation = fx.lfos();
    const auto press = [&] (const char* tab) 
    {
        auto& button = dynamic_cast<juce::Button&> (*Window::find (fx, tab));
        if (button.getToggleState())
            button.onClick();
        else
            button.setToggleState (true, juce::sendNotificationSync);
    };
    CHECK_FALSE (modulation.isVisible());
    CHECK (Window::find (fx, "LFO 1")->isVisible());
    press ("LFO 1");
    CHECK (modulation.isVisible());
    CHECK (Window::find (modulation, "lfo1Rate")->isVisible());
    press ("LFO 2");
    CHECK (modulation.isVisible());
    CHECK (Window::find (modulation, "lfo2Rate")->isVisible());
    CHECK (w.control ("lfo2Rate").isVisible());   // in ADV too
    press ("LFO 2");
    CHECK_FALSE (modulation.isVisible());
    // TARGETS takes the place of the settings, and the light stays.
    press ("LFO 2");
    dynamic_cast<juce::Button&> (*Window::find (modulation, "lfo2Target")).onClick();
    CHECK (Window::find (modulation, "targets")->isVisible());
    CHECK_FALSE (Window::find (modulation, "lfo2Rate")->isVisible());
    CHECK (Window::find (modulation, "lfoDisplay")->isVisible());
    dynamic_cast<juce::Button&> (*Window::find (modulation, "lfo2Target")).onClick();
    CHECK_FALSE (Window::find (modulation, "targets")->isVisible());
}

TEST_CASE ("LFOs move the knobs of the effects, which say when their effect is off")
{
    using nebula::ModTarget;
    Window w;
    w.editor->showView (View::fx);
    auto& fx = *w.control ("siftTilt").getParentComponent()->getParentComponent();
    auto& tab = *Window::find (fx, "LFO 1");
    const auto drop = [&] (const char* id)
    {
        auto& knob = w.control (id);
        const auto end = tab.getLocalPoint (&knob, juce::Point { 0.5f * static_cast<float> (knob.getWidth()), 46.0f });
        tab.mouseDown (Window::mouse (tab, { 40, 17 }));
        tab.mouseDrag (Window::mouse (tab, { 60, 17 }));
        tab.mouseDrag (Window::mouse (tab, end));
        CHECK (knob.getAlpha() == doctest::Approx (juce::String (id) == "sinkCycle" ? 0.28f : 1.0f).epsilon (0.01));   // so that all can be aimed at
        tab.mouseUp (Window::mouse (tab, end));
    };
    drop ("siftAmount");
    CHECK (w.processor.lfoAmounts().get (0, ModTarget::siftAmount) == 0.3f);
    CHECK (w.editor->lfoLinks().note() == "LFO 1 will move AMOUNT once SIFT is on");
    CHECK_FALSE (w.editor->lfoLinks().isAwake (ModTarget::siftAmount));
    dynamic_cast<juce::Button&> (w.control ("combOn")).setToggleState (true, juce::sendNotificationSync);
    w.editor->showModulation();
    dynamic_cast<juce::Button&> (w.control ("comb")).onClick();
    drop ("combFreq");
    CHECK (w.editor->lfoLinks().note().startsWith ("LFO 1 moves COMB FREQ. "));
    CHECK (w.editor->lfoLinks().isAwake (ModTarget::combFreq));
    dynamic_cast<juce::Button&> (w.control ("sink")).onClick();
    drop ("sinkCycle");
    CHECK (w.processor.lfoAmounts().count (0) == 2);
}

TEST_CASE ("in FX one effect is open beside SPECTRAL, a click opens another, and the project remembers which")
{
    Window w;
    w.editor->showView (View::fx);
    const char* names[] { "recast", "comb", "sink" };
    const char* knobs[] { "recastNotes", "combFreq", "sinkTail" };
    const auto panelOf = [&] (int i) -> juce::Component& { return *w.control (names[i]).getParentComponent(); };
    const auto isOpen = [&] (int i) { return w.control (knobs[i]).getParentComponent()->isVisible(); };
    const auto& spectral = *w.control ("siftTilt").getParentComponent();
    const auto place = spectral.getBounds();
    for (const int opened : { 0, 2, 1 })
    {
        if (! isOpen (opened))
            dynamic_cast<juce::Button&> (w.control (names[opened])).onClick();
        int right = 0;
        for (int i = 0; i < 3; ++i)
        {
            CHECK (isOpen (i) == (i == opened));
            CHECK (w.control (names[i]).isVisible() == (i != opened));
            CHECK (panelOf (i).getWidth() >= (i == opened ? 407 : 89));
            CHECK (panelOf (i).getWidth() <= (i == opened ? 409 : 91));
            right = juce::jmax (right, panelOf (i).getRight());
        }
        CHECK (right == 1348);
        CHECK (spectral.getWidth() == place.getWidth());
        CHECK (w.processor.fxPanel == opened);
    }
    // Its switch works without opening it.
    auto& small = dynamic_cast<juce::Button&> (w.control ("sinkOnSmall"));
    CHECK (small.getHelpText() == "Switches on SINK");
    small.setToggleState (true, juce::sendNotificationSync);
    CHECK (small.getHelpText() == "Switches off SINK");
    CHECK (w.processor.settings().sink.on);
    CHECK (isOpen (1));

    juce::MemoryBlock project;
    w.processor.getStateInformation (project);
    Window other;
    other.editor->showView (View::fx);
    CHECK (other.control ("recastNotes").getParentComponent()->isVisible());
    other.processor.setStateInformation (project.getData(), static_cast<int> (project.getSize()));
    other.editor->showModulation();
    CHECK (other.control ("combFreq").getParentComponent()->isVisible());
    CHECK_FALSE (other.control ("recastNotes").getParentComponent()->isVisible());
}

TEST_CASE ("an LFO held over an effect that waits opens it")
{
    Window w;
    w.editor->showView (View::fx);
    auto& fx = dynamic_cast<FxView&> (*w.control ("siftTilt").getParentComponent()->getParentComponent());
    auto& tab = *Window::find (fx, "LFO 1");
    auto& tile = w.control ("sink");
    tab.mouseDown (Window::mouse (tab, { 40, 17 }));
    tab.mouseDrag (Window::mouse (tab, { 60, 17 }));
    tab.mouseDrag (Window::mouse (tab, tab.getLocalPoint (&tile, juce::Point { 40.0f, 200.0f })));
    CHECK (dynamic_cast<Header&> (*w.control ("sync").getParentComponent()).shownHint() == "Hold it here to open SINK");
    CHECK (tile.isVisible());
    juce::Thread::sleep (420);
    juce::Timer::callPendingTimersSynchronously();
    CHECK (w.processor.fxPanel == 2);
    tab.mouseUp (Window::mouse (tab, { -400, 60 }));
}

TEST_CASE ("the levels stay in ADV and FX, and FX has a dot in the other views while an effect is on")
{
    Window w;
    w.editor->setWindowPercent (100);
    auto& levels = *w.control ("inLevel").getParentComponent();
    CHECK_FALSE (levels.isVisible());
    for (const auto view : { View::adv, View::fx })
    {
        w.editor->showView (view);
        CHECK (levels.isVisible());
        CHECK (w.control ("shape").getParentComponent()->getParentComponent()->isVisible() == (view == View::adv));
        CHECK (w.control ("siftTilt").getParentComponent()->getParentComponent()->isVisible() == (view == View::fx));
    }
    const auto dot = [&]
    {
        w.editor->showModulation();
        auto& button = dynamic_cast<NavButton&> (w.control ("fx"));   // drawn at the right end of its bounds, which reach ADV
        const auto image = button.createComponentSnapshot (button.getLocalBounds());
        return image.getPixelAt (image.getWidth() - button.bestWidth() / 2 + 19, image.getHeight() / 2 - 8).getAlpha() > 100;
    };
    w.editor->showView (View::main);
    CHECK_FALSE (dot());
    w.processor.parameter (nebula::id::combOn).setValueNotifyingHost (1.0f);
    CHECK (dot());
    w.editor->showView (View::fx);
    CHECK_FALSE (dot());
}

TEST_CASE ("the threads of SPECTRAL shine with the sound, and are grey while SIFT and SMEAR are off")
{
    const juce::Rectangle<float> area { 14.0f, 14.0f, 430.0f, 128.0f };
    struct Seen { float light, colour; };
    const auto look = [&] (float level, bool inColour)
    {
        Filaments filaments;
        auto levels = nebula::fx::noBands;
        levels[22] = level;
        for (int i = 0; i < 60; ++i)
            filaments.advance (levels, {}, 0.033f);
        juce::Image image (juce::Image::ARGB, 458, 156, true, juce::SoftwareImageType());
        juce::Graphics g (image);
        filaments.draw (g, area, inColour);
        // Halfway, where the sound of the first 2 seconds has arrived.
        Seen most {};
        for (int y = 0; y < image.getHeight(); ++y)
        {
            const auto pixel = image.getPixelAt (180, y);
            const float light = pixel.getFloatAlpha() * pixel.getBrightness();
            if (light > most.light)
                most = { light, pixel.getSaturation() };
            CHECK (image.getPixelAt (456, y).getAlpha() < 20);   // it goes out before the edge
        }
        return most;
    };
    CHECK (look (-20.0f, true).light > 0.9f);
    CHECK (look (-20.0f, true).light > 1.5f * look (-50.0f, true).light);
    CHECK (look (-100.0f, true).light < 0.4f);
    CHECK (look (-100.0f, true).light > 0.05f);
    CHECK (look (-40.0f, true).colour > 0.3f);
    CHECK (look (-40.0f, false).colour < 0.25f);
}

// The nebula fades into the window's background, so both must have exactly the same colour.
TEST_CASE ("the nebula is drawn on the window's background")
{
    const auto c = colour::background;
    const auto wanted = juce::String ("vec3 bg=vec3(") + juce::String (c.getRed()) + ".," + juce::String (c.getGreen()) + ".," + juce::String (c.getBlue()) + ".)/255.;";
    CHECK (juce::String (nebula::visual::shaders::show).contains (wanted));
}

// The glass lets no colour of the nebula pass .34, and the panel's own tint goes over it.
TEST_CASE ("text on the glass stays readable over the brightest nebula")
{
    const auto light = [] (juce::Colour c)
    {
        const auto linear = [] (float v) { return v <= 0.04045f ? v / 12.92f : std::pow ((v + 0.055f) / 1.055f, 2.4f); };
        return 0.2126f * linear (c.getFloatRed()) + 0.7152f * linear (c.getFloatGreen()) + 0.0722f * linear (c.getFloatBlue());
    };
    const auto behind = juce::Colour::fromFloatRGBA (0.34f, 0.34f, 0.34f, 1.0f).overlaidWith (colour::glass);
    for (const auto text : { colour::ink, colour::muted })
        CHECK ((light (text) + 0.05f) / (light (behind) + 0.05f) >= 4.5f);
}

TEST_CASE ("the logo opens the version panel, in both views")
{
    Window w;
    w.editor->setNebulaMode (NebulaMode::off);
    w.editor->setWindowPercent (100);
    w.editor->setVisible (true);
    auto& button = dynamic_cast<juce::Button&> (w.control ("about nebula"));
    auto& panel = dynamic_cast<AboutPanel&> (w.control ("about"));
    CHECK_FALSE (panel.isVisible());
    const auto at = [&] (int x, int y) { return w.editor->getComponentAt (juce::Point { x, y }.toFloat() * 0.75f); };
    CHECK (at (120, 38) == &button);
    CHECK (at (300, 38) == &button);

    for (const bool isAdv : { false, true })
    {
        w.editor->showView (isAdv ? View::adv : View::main);
        // A click beside the panel closes it, and moves nothing.
        for (const auto place : { juce::Point { 236, 484 }, juce::Point { 1192, 38 }, juce::Point { 1040, 640 } })
        {
            button.onClick();
            REQUIRE (panel.isVisible());
            CHECK (button.getToggleState());
            CHECK (at (120, 38) == &button);
            auto* under = at (place.x, place.y);
            REQUIRE (under != nullptr);
            CHECK (dynamic_cast<ValueControl*> (under) == nullptr);
            CHECK (dynamic_cast<juce::Button*> (under) == nullptr);
            under->mouseDown (Window::mouse (*under, { 1.0f, 1.0f }));
            CHECK_FALSE (panel.isVisible());
            CHECK_FALSE (button.getToggleState());
        }
        CHECK (dynamic_cast<juce::Button&> (w.control ("adv")).getToggleState() == isAdv);
        // So do the logo again, the cross and Escape, but not a click on the panel itself.
        button.onClick();
        button.onClick();
        CHECK_FALSE (panel.isVisible());
        button.onClick();
        auto* inside = at (300, 330);
        REQUIRE (inside != nullptr);
        inside->mouseDown (Window::mouse (*inside, { 300.0f, 330.0f }));
        CHECK (panel.isVisible());
        dynamic_cast<juce::Button&> (*at (711, 113)).onClick();
        CHECK_FALSE (panel.isVisible());
        button.onClick();
        CHECK (panel.keyPressed (juce::KeyPress { juce::KeyPress::escapeKey }));
        CHECK_FALSE (panel.isVisible());
    }
}

TEST_CASE ("holding the logo with the panel open is not a click, and the controls come back")
{
    Window w;
    w.editor->setVisible (true);
    auto& button = dynamic_cast<AboutButton&> (w.control ("about nebula"));
    auto& panel = dynamic_cast<AboutPanel&> (w.control ("about"));
    const auto hold = [&]
    {
        button.mouseDown (Window::mouse (button, { 50.0f, 30.0f }));
        juce::Thread::sleep (400);
        w.editor->followLogo (true);
    };
    const auto letGo = [&]
    {
        button.mouseUp (Window::mouse (button, { 50.0f, 30.0f }));
        w.editor->followLogo (true);
    };

    // Let go early: the panel is still open.
    button.onClick();
    hold();
    CHECK (button.secondsHeld() > 0.0);
    letGo();
    CHECK (panel.isOpen());

    // Too late: it closes for good, and nothing answers until the controls are back.
    hold();
    w.editor->showStage ({ .running = true, .exploded = true, .controls = 0.0f, .logo = 0.0f, .reachable = false });
    CHECK_FALSE (panel.isOpen());
    auto& mix = w.control ("mix");
    const auto place = w.editor->getLocalArea (&mix, mix.getLocalBounds()).getCentre();
    CHECK_FALSE (mix.getParentComponent()->isVisible());
    letGo();
    CHECK_FALSE (panel.isOpen());
    w.editor->showStage ({});
    CHECK (mix.getParentComponent()->isVisible());
    CHECK (w.editor->getComponentAt (place) == &mix);
}

TEST_CASE ("a star waits for 3 to 8 s of calm")
{
    StarWait wait;
    for (int i = 0; i < 100; ++i)
        CHECK_FALSE (wait.advance (0.1f, i % 25 != 0));   // never 3 s in a row
    int steps = 1;
    while (! wait.advance (0.1f, true))
        ++steps;
    CHECK (steps <= 82);
    steps = 1;
    while (! wait.advance (0.1f, true))
        ++steps;
    CHECK (steps >= 29);
    CHECK (steps <= 31);
}

// GitHub's Windows has no driver for a graphics card, and there Nebula used to take the host down.
TEST_CASE ("the window opens with the nebula on, whatever the computer offers, and its controls work")
{
    for (int time = 0; time < 2; ++time)   // closed and opened again
    {
        Window w;
        CHECK (w.processor.nebulaMode == static_cast<int> (NebulaMode::full));
        w.editor->addToDesktop (0);
        w.editor->setVisible (true);
        juce::Thread::sleep (300);
        auto& size = w.value ("size");
        const float before = size.proportion();
        Window::drag (size, { 70, 50 }, { 0, -60 });
        CHECK (size.proportion() > before);
        for (auto* child : w.editor->getChildren())
            if (const auto* nebula = dynamic_cast<NebulaView*> (child))
            {
                // Whether it starts depends on the computer, so this only tells which case was tried.
                MESSAGE ((nebula->isDrawn() ? "The nebula is drawn by " + nebula->graphicsCard() : juce::String ("The nebula stays plain")).toStdString());
                CHECK ((nebula->isDrawn() || nebula->graphicsCard().isEmpty()));
            }
    }
}

#if JUCE_LINUX
namespace juce::detail { bool dispatchNextMessageOnSystemQueue (bool returnIfNoPendingMessages); }   // JUCE has it, but in no header

// JUCE ends the connection to the graphics driver when a window closes, and all windows share it. See EglDisplay.cpp.
TEST_CASE ("closing one window leaves the nebula of the others alive")
{
    const auto open = [] (Window& w)
    {
        w.editor->addToDesktop (0);
        w.editor->setVisible (true);
    };
    const auto wait = [] (int milliseconds)   // as a host does, handling the windows' messages
    {
        for (const auto end = juce::Time::getMillisecondCounter() + static_cast<juce::uint32> (milliseconds); juce::Time::getMillisecondCounter() < end;)
            if (! juce::detail::dispatchNextMessageOnSystemQueue (true))
                juce::Thread::sleep (1);
    };
    Window kept;
    open (kept);
    const auto& nebula = *kept.control ("shape").findParentComponentOfClass<NebulaView>();
    wait (1500);
    if (! nebula.isDrawn())
        return;   // no OpenGL here
    CHECK (nebula.picturesShown() > 0);
    {
        Window closed;
        open (closed);
        wait (1000);
    }
    wait (500);   // one may be on its way
    const int before = nebula.picturesShown();
    wait (1500);
    CHECK (nebula.picturesShown() > before);
}
#endif

TEST_CASE ("a control shows the keyboard's outline only after Tab, never after the mouse")
{
    Window w;
    w.editor->setNebulaMode (NebulaMode::off);
    w.editor->addToDesktop (0);
    w.editor->setVisible (true);
    auto* peer = w.editor->getPeer();
    REQUIRE (peer != nullptr);
    const auto press = [&] (int key) { peer->handleKeyPress (juce::KeyPress { key }); };
    const auto click = [&] (juce::Point<float> place)
    {
        for (const auto buttons : { juce::ModifierKeys::leftButtonModifier, juce::ModifierKeys::noModifiers })
            peer->handleMouseEvent (juce::MouseInputSource::InputSourceType::mouse, place, juce::ModifierKeys { buttons },
                                    0.0f, 0.0f, juce::Time::currentTimeMillis());
    };
    const auto focused = [] { return juce::Component::getCurrentlyFocusedComponent(); };

    // When the window gets the keyboard, no control does, so the host's arrow keys turn nothing.
    w.editor->grabKeyboardFocus();
    CHECK (w.editor->hasKeyboardFocus (false));

    for (const char* id : { "size", "about nebula", "sync" })
    {
        CAPTURE (id);
        auto& control = w.control (id);
        control.grabKeyboardFocus();
        REQUIRE (control.hasKeyboardFocus (false));
        const auto picture = [&] { return control.createComponentSnapshot (control.getLocalBounds()); };
        const auto differs = [] (const juce::Image& a, const juce::Image& b)
        {
            for (int y = 0; y < a.getHeight(); ++y)
                for (int x = 0; x < a.getWidth(); ++x)
                    if (a.getPixelAt (x, y) != b.getPixelAt (x, y))
                        return true;
            return false;
        };
        const auto given = picture();
        juce::Component::unfocusAllComponents();
        CHECK_FALSE (differs (given, picture()));

        control.grabKeyboardFocus();
        press (juce::KeyPress::tabKey);
        REQUIRE (focused() != nullptr);
        CHECK (focused() != &control);
        CHECK (isFocusedByKeys (*focused()));
        control.grabKeyboardFocus();
        CHECK (differs (given, picture()));

        click ({ 5.0f, 0.5f * (float) w.editor->getHeight() });   // beside the controls
        control.grabKeyboardFocus();
        CHECK_FALSE (isFocusedByKeys (control));
    }

    // Escape still closes the version panel, wherever the keyboard is.
    for (const bool isOnLogo : { false, true })
    {
        CAPTURE (isOnLogo);
        w.editor->showAbout (true);
        if (isOnLogo)
            w.control ("about nebula").grabKeyboardFocus();
        press (juce::KeyPress::escapeKey);
        CHECK_FALSE (dynamic_cast<juce::Button&> (w.control ("about nebula")).getToggleState());
        auto* after = focused();
        CHECK ((after == nullptr || ! isFocusedByKeys (*after)));
    }
}

TEST_CASE ("the version panel copies what it shows, and opens the pages")
{
    Window w;
    w.processor.setPlayConfigDetails (2, 2, 48000, 480);
    auto& panel = dynamic_cast<AboutPanel&> (w.control ("about"));
    dynamic_cast<juce::Button&> (w.control ("about nebula")).onClick();
    juce::String copied;
    juce::StringArray opened;
    panel.copy = [&] (const juce::String& text) { copied = text; };
    panel.browse = [&] (const juce::URL& page) { opened.add (page.toString (true)); };
    const auto press = [&] (const char* id) { dynamic_cast<juce::Button&> (w.control (id)).onClick(); };

    press ("copy these details");
    CHECK (copied.contains ("Audio: 48 kHz, 480 samples"));
    CHECK (dynamic_cast<juce::Button&> (w.control ("copy these details")).getButtonText() == "COPIED");
    for (const char* id : { "open the manual", "report a problem", "share an idea", "github", "licences" })
        press (id);
    REQUIRE (opened.size() == 5);
    CHECK (opened[0] == "https://aester-orbitalsystem.github.io/nebula-granular-fx/manual/");
    CHECK (opened[1].contains ("/nebula-feedback/#problem"));
    CHECK (opened[2].contains ("/nebula-feedback/#idea"));
    for (int i = 3; i < 5; ++i)
        CHECK (opened[i].startsWith ("https://github.com/aester-orbitalsystem/nebula-granular-fx"));
    CHECK (panel.isVisible());
}

TEST_CASE ("the bank loads a shape with a click and stays open, until its shape, the light or a place beside the panel is clicked")
{
    using nebula::LfoShape;
    Window w;
    w.editor->showView (View::adv);
    const auto shape = [&] { return w.processor.settings().lfos[0].shape; };
    auto& bank = dynamic_cast<ShapeBank&> (w.control ("lfo1Bank"));
    auto& light = dynamic_cast<LfoDisplay&> (w.control ("lfoDisplay"));
    const auto press = [&] (LfoShape s) { bank.mouseDown (Window::mouse (bank, bank.cell (s).getCentre())); };
    const auto open = [&] { light.mouseDown (Window::mouse (light, { 200, 80 })); };
    CHECK_FALSE (bank.isVisible());
    open();
    CHECK (bank.isVisible());
    CHECK (light.isVisible());
    CHECK_FALSE (w.control ("lfo1Rate").isVisible());

    press (LfoShape::heart);
    CHECK (shape() == LfoShape::heart);
    CHECK (w.shown (nebula::id::lfo (1, "Bank")) == "Heart");
    CHECK (bank.isVisible());
    press (LfoShape::square);   // one of the first five
    CHECK (shape() == LfoShape::square);
    CHECK (w.shown (nebula::id::lfo (1, "Bank")) == "Basic");
    press (LfoShape::square);
    CHECK_FALSE (bank.isVisible());
    CHECK (w.control ("lfo1Lean").isVisible());
    CHECK_FALSE (w.control ("lfo1Wild").isVisible());

    open();
    press (LfoShape::chaos);
    open();   // the light again
    CHECK_FALSE (bank.isVisible());
    CHECK_FALSE (w.control ("lfo1Lean").isVisible());
    CHECK (w.control ("lfo1Wild").isVisible());

    open();
    w.editor->mouseDown (Window::mouse (w.control ("lfo1Bank"), { 5, 5 }));   // inside
    CHECK (bank.isVisible());
    w.editor->mouseDown (Window::mouse (w.control ("size"), { 5, 5 }));
    CHECK_FALSE (bank.isVisible());
    CHECK (w.processor.settings().lfos[1].shape == LfoShape::sine);
}

TEST_CASE ("the arrows go through every shape and back to the first")
{
    Window w;
    w.editor->showView (View::adv);
    std::vector<nebula::LfoShape> seen;
    for (int i = 0; i < nebula::numLfoShapes; ++i)
    {
        dynamic_cast<juce::Button&> (w.control ("next shape")).onClick();
        const auto now = w.processor.settings().lfos[0].shape;
        CHECK (std::find (seen.begin(), seen.end(), now) == seen.end());
        seen.push_back (now);
    }
    CHECK (seen.back() == nebula::LfoShape::sine);
    dynamic_cast<juce::Button&> (w.control ("previous shape")).onClick();
    CHECK (w.processor.settings().lfos[0].shape == nebula::LfoShape::leaps);
}

TEST_CASE ("the bars of an LFO move sideways")
{
    Window w;
    w.editor->showView (View::adv);
    Window::drag (w.control ("lfo1Smooth"), { 100, 16 }, { 17.6f, 0 });
    CHECK (w.actual (nebula::id::lfo (1, "Smooth")) == doctest::Approx (20).epsilon (0.02));
    Window::drag (w.control ("lfo1Lean"), { 120, 16 }, { -35.2f, 0 });
    CHECK (w.actual (nebula::id::lfo (1, "Lean")) == doctest::Approx (-80).epsilon (0.02));
}

// Set NEBULA_SNAPSHOTS to a folder to look at the views.
TEST_CASE ("the views draw")
{
    Window w;
    w.processor.prepareToPlay (48000, 480);
    const auto folder = juce::SystemStats::getEnvironmentVariable ("NEBULA_SNAPSHOTS", {});
    const auto save = [&] (const juce::String& name)
    {
        const auto image = w.editor->createComponentSnapshot (w.editor->getLocalBounds());
        REQUIRE (image.isValid());
        if (folder.isNotEmpty())
        {
            juce::FileOutputStream out { juce::File { folder }.getChildFile (name + ".png") };
            out.setPosition (0);
            juce::PNGImageFormat {}.writeImageToStream (image, out);
        }
    };
    w.editor->setWindowPercent (100);
    save ("main");
    for (const char* id : { "presets", "tag:PADS", "save" })
    {
        auto& button = dynamic_cast<juce::Button&> (w.control (id));
        if (button.getClickingTogglesState())
            button.setToggleState (true, juce::dontSendNotification);
        juce::NullCheckedInvocation::invoke (button.onClick);
        save ("presets-" + juce::String (id).fromLastOccurrenceOf (":", false, false));
    }
    dynamic_cast<juce::Button&> (w.control ("presets")).onClick();
    w.processor.parameter (nebula::id::lfo (1, "Target")).setValueNotifyingHost (0.4f);
    w.processor.parameter (nebula::id::lfo (2, "Shape")).setValueNotifyingHost (0.5f);
    w.editor->showView (View::adv);
    save ("adv");
    set (w, nebula::id::spread, "30");
    set (w, nebula::id::jitter, "30");
    set (w, nebula::id::range, "340");
    set (w, nebula::id::reverse, "20");
    set (w, nebula::id::lfo (2, "Target"), "Size");
    set (w, nebula::id::texture, "40");
    playSound (w, 5.0, 0.3f);
    choose (w, "Drift");
    save ("adv-drift");
    {
        const auto shape = [&] (const char* name, const char* file)
        {
            set (w, nebula::id::lfo (1, "Bank"), name);
            w.processor.setLfoAmount (0, nebula::ModTarget::pan, 0.3f);
            playSound (w, 1.3, 0.3f);
            save (file);
        };
        shape ("Heart", "lfo-heart");
        shape ("Float", "lfo-float");
        shape ("Leaps", "lfo-leaps");
        shape ("Chaos", "lfo-chaos");
        auto& light = dynamic_cast<LfoDisplay&> (w.control ("lfoDisplay"));
        light.onClick();
        playSound (w, 0.2, 0.3f);
        save ("lfo-bank");
        light.onClick();
    }
    choose (w, "Orbit");
    save ("adv-orbit");
    choose (w, "Halo");
    save ("adv-halo");
    // The lows that nothing touches, and above them those in mono.
    set (w, nebula::id::cleanLowOn, "On");
    set (w, nebula::id::cleanLow, "120");
    set (w, nebula::id::monoLow, "300");
    playSound (w, 1.0, 0.3f);
    choose (w, "Tide");
    save ("adv-tide");
    choose (w, "Afterimage");
    w.value ("afterExpose").showModulation ({ .expose = 0.2f }, [] { std::array<bool, nebula::numModTargets> moved {}; moved[static_cast<std::size_t> (nebula::ModTarget::expose)] = true; return moved; }());
    save ("adv-afterimage");
    w.processor.parameter (nebula::id::sync).setValueNotifyingHost (1.0f);
    w.processor.parameter (nebula::id::orbitPlay).setValueNotifyingHost (1.0f);
    w.editor->setWindowPercent (75);
    save ("adv-75");
    w.editor->showView (View::fx);
    w.processor.parameter (nebula::id::siftOn).setValueNotifyingHost (1.0f);
    w.processor.parameter (nebula::id::combOn).setValueNotifyingHost (1.0f);
    playSound (w, 3.0, 0.3f);
    save ("fx-75");
    for (const char* id : { "recastOn", "auroraOn", "sinkOn" })
        dynamic_cast<juce::Button&> (w.control (id)).setToggleState (true, juce::sendNotificationSync);
    for (const char* name : { "recast", "comb", "sink" })
    {
        dynamic_cast<juce::Button&> (w.control (name)).onClick();
        playSound (w, 0.5, 0.3f);
        save (juce::String ("fx-") + name);
    }
    w.editor->setWindowPercent (100);
    auto& fx = dynamic_cast<FxView&> (*w.control ("siftTilt").getParentComponent()->getParentComponent());
    dynamic_cast<juce::Button&> (*Window::find (fx, "LFO 1")).onClick();
    playSound (w, 0.5, 0.3f);
    save ("fx-lfo");
    w.editor->setWindowPercent (75);
    w.editor->showView (View::main);
    save ("main-75");
    w.processor.parameter (nebula::id::sync).setValueNotifyingHost (0.0f);
    for (const auto& [id, place] : { std::pair { &nebula::id::size, 0.02f }, std::pair { &nebula::id::density, 0.45f }, std::pair { &nebula::id::texture, 1.0f }, std::pair { &nebula::id::mix, 0.12f } })
        w.processor.parameter (*id).setValueNotifyingHost (place);
    w.editor->setWindowPercent (100);
    save ("main-range");
    w.processor.getBypassParameter()->setValueNotifyingHost (1.0f);
    for (int i = 0; i < 60; ++i)
        w.editor->followSwitches (0.016f);
    save ("main-bypassed");
    w.processor.getBypassParameter()->setValueNotifyingHost (0.0f);
    for (int i = 0; i < 60; ++i)
        w.editor->followSwitches (0.016f);
    w.processor.setPlayConfigDetails (2, 2, 44100, 512);
    dynamic_cast<juce::Button&> (w.control ("about nebula")).onClick();
    save ("about");
    w.editor->showView (View::adv);
    dynamic_cast<AboutPanel&> (w.control ("about")).copy = [] (const juce::String&) {};
    dynamic_cast<juce::Button&> (w.control ("copy these details")).onClick();
    save ("about-adv");
}

TEST_CASE ("the drawing of an LFO never jumps when a setting, the shape or the LFO changes")
{
    LfoDisplay light;
    light.setBounds (0, 0, 407, 134);
    nebula::LfoParams lfo;
    lfo.depth = 1.0f;
    double at = 3.2;
    int number = 0;
    constexpr float frame = 1.0f / 60.0f;
    const auto step = [&] { light.advance (lfo, number, at += 0.5 * frame, true, frame); };
    const auto drawn = [&] { std::vector<float> all; for (int i = 0; i <= 50; ++i) all.push_back (light.shownAt (0.02f * static_cast<float> (i))); return all; };
    // The furthest that any place of the line goes in one frame.
    const auto furthest = [&] { const auto before = drawn(); step(); const auto after = drawn(); float most = 0.0f; for (std::size_t i = 0; i < after.size(); ++i) most = std::max (most, std::abs (after[i] - before[i])); return most; };
    for (int i = 0; i < 60; ++i)
        step();
    const auto glides = [&] (const char* what, float wanted)
    {
        float most = 0.0f;
        for (int i = 0; i < 20; ++i)
            most = std::max (most, furthest());
        CHECK_MESSAGE (most < 0.32f, what);
        CHECK_MESSAGE (most > 0.005f, what);
        for (int i = 0; i < 120; ++i)
            step();
        CHECK_MESSAGE (light.shownAt (0.3f) == doctest::Approx (wanted).epsilon (0.01), what);
    };
    const auto exact = [&] { return lfo.depth * nebula::lfoValue (lfo, static_cast<std::size_t> (number), 0.6); };
    lfo.depth = -0.6f;
    glides ("DEPTH", exact());
    lfo.lean = 0.8f;
    glides ("LEAN", exact());
    lfo.phase = 0.9f;
    glides ("START", exact());
    lfo.phase = 0.1f;
    glides ("START past the end", exact());
    lfo.shape = nebula::LfoShape::triangle;
    glides ("the shape", exact());
    number = 1;
    lfo.depth = 1.0f;
    at = 40.7;
    glides ("the LFO", exact());
}

TEST_CASE ("the point of an LFO moves evenly although the sound comes in large blocks")
{
    LfoDisplay light;
    light.setBounds (0, 0, 407, 134);
    nebula::LfoParams lfo;
    lfo.shape = nebula::LfoShape::floating;
    lfo.depth = 1.0f;
    constexpr double frame = 1.0 / 60.0, block = 2048.0 / 44100.0, rate = 2.0;
    double before = 0.0, least = 1.0, most = 0.0, late = 0.0;
    for (int i = 0; i < 400; ++i)
    {
        const double now = i * frame;
        light.advance (lfo, 0, rate * block * std::floor (now / block), true, static_cast<float> (frame));
        const double moved = light.shownCycles() - std::exchange (before, light.shownCycles());
        if (i > 120)
        {
            least = std::min (least, moved / (rate * frame));
            most = std::max (most, moved / (rate * frame));
            late = std::max (late, std::abs (light.shownCycles() - rate * now));
        }
    }
    CHECK (least > 0.6);
    CHECK (most < 1.5);
    CHECK (late < 0.15);
}

TEST_CASE ("everything in ADV says what it does, on one line beside SYNC")
{
    Window w;
    w.editor->showView (View::adv);
    auto& header = dynamic_cast<Header&> (*w.control ("sync").getParentComponent());
    auto& adv = *w.control ("shape").getParentComponent()->getParentComponent();
    const auto fits = [&] (const juce::String& hint) {
        return hint.isNotEmpty() && juce::GlyphArrangement::getStringWidth (Header::hintFont(), hint) <= header.hintArea().getWidth();
    };

    // Every control, shown now or not. Panels and tab boxes have no line of their own.
    int count = 0;
    const std::function<void (juce::Component&)> check = [&] (juce::Component& in)
    {
        for (auto* child : in.getChildren())
        {
            if (child->getComponentID().isNotEmpty())
            {
                w.editor->showHintOf (child);
                CHECK_MESSAGE (header.shownHint() == child->getHelpText(), child->getComponentID().toStdString());
                CHECK_MESSAGE (fits (header.shownHint()), child->getComponentID().toStdString());
                ++count;
            }
            check (*child);
        }
    };
    check (adv);
    CHECK (count == 66 + 41);   // 6 for the grain, 9 for POSITION, 22 for the algorithms, 24 for the LFOs and their list, 5 for SPATIAL, and the names that lock
    count = 0;
    check (*w.control ("siftTilt").getParentComponent()->getParentComponent());
    CHECK (count == 56 + 20);   // 26 for the effects, a panel and a switch for each of the 3 that can wait, 24 for the LFOs, and the names that lock
    count = 0;
    check (*w.control ("inLevel").getParentComponent());
    CHECK (count == 2);

    // The longest names in what the LFOs say.
    auto& links = w.editor->lfoLinks();
    for (std::size_t i = 1; i < nebula::numModTargets; ++i)
    {
        const LfoLinks::Link link { 1, static_cast<nebula::ModTarget> (i) };
        for (int twice = 0; twice < 2; ++twice)
        {
            links.drop (link);
            CHECK_MESSAGE (fits (links.note()), links.note().toStdString());
        }
        for (const char* gesture : { "Drag up or down", "Pull the arc", "Drag sideways" })
            CHECK_MESSAGE (fits (LfoLinks::hintFor (link, gesture)), LfoLinks::hintFor (link, gesture).toStdString());
    }
    w.editor->showModulation();
    CHECK_MESSAGE (fits (w.control ("lfo2Target").getHelpText()), w.control ("lfo2Target").getHelpText().toStdString());
    links.say ({}, 0.0f);
    // The name below a ring locks it, or counts as the ring where nothing can be locked. A hidden control does not count.
    auto& size = w.control ("size");
    CHECK (size.getComponentAt (size.getWidth() / 2, size.getHeight() - 8) == &w.control ("lock:size"));
    auto& monoLow = w.control ("monoLow");
    CHECK_FALSE (monoLow.hitTest (monoLow.getWidth() / 2, monoLow.getHeight() - 8));
    CHECK (NebulaEditor::controlAt (*monoLow.getParentComponent(), monoLow.getBounds().getCentre().withY (monoLow.getBottom() - 8)) == &monoLow);
    CHECK (NebulaEditor::controlAt (*size.getParentComponent(), { 300, 60 }) == nullptr);
    auto& hidden = w.control ("haloGlow");
    CHECK (NebulaEditor::controlAt (*hidden.getParentComponent(), hidden.getBounds().getCentre()) != &hidden);

    w.editor->showHintOf (nullptr);
    CHECK (header.shownHint().isEmpty());

    for (const char* id : { "algorithm", "freezeMode", "freezeStart", "freezeLength", "orbitResonance", "orbitPlay", "lfo1Shape", "lfo2Shape", "lfo1Bank", "siftSize", "recastMatter", "recastScale", "recastKey" })
    {
        juce::StringArray seen;
        const auto names = w.processor.parameter ({ id, 1 }).getAllValueStrings();
        for (int i = 0; i < names.size(); ++i)
        {
            CHECK_MESSAGE (fits (hintForChoice (id, i)), (juce::String (id) + " " + names[i]).toStdString());
            seen.addIfNotAlreadyThere (hintForChoice (id, i));
        }
        CHECK (seen.size() == names.size());
    }
}

TEST_CASE ("in MAIN, a long hint takes the place of the presets, and they come back")
{
    Window w;
    auto& header = dynamic_cast<Header&> (*w.control ("sync").getParentComponent());
    header.showHint ("Essential controls");
    CHECK (header.preset.isVisible());
    header.showHint (LfoLinks::hintFor ({ 1, nebula::ModTarget::position }, "Drag up or down"));
    CHECK_FALSE (header.preset.isVisible());
    CHECK_FALSE (header.save.isVisible());
    header.showHint ({});
    CHECK (header.preset.isVisible());
    CHECK (header.next.isVisible());
    w.editor->showView (View::adv);
    header.showHint ({});
    CHECK_FALSE (header.preset.isVisible());
}

TEST_CASE ("CLEAN LOW is off at first, its name switches it and its Hz keep their value while it is off")
{
    Window w;
    CHECK (w.processor.settings().cleanLowHz == 0.0f);
    CHECK (w.value ("cleanLow").text() == "120 Hz");
    CHECK (w.control ("cleanLowOn").getWidth() - 19 > juce::GlyphArrangement::getStringWidth (textFont (15.0f, 0.06f), "CLEAN LOW"));
    auto& name = dynamic_cast<juce::Button&> (w.control ("cleanLowOn"));
    CHECK (name.getHelpText().startsWith ("Off."));
    name.setToggleState (true, juce::sendNotificationSync);
    CHECK (w.processor.settings().cleanLowHz == doctest::Approx (120.0f));
    Window::drag (w.control ("cleanLow"), { 30, 13 }, { 0, -60 });
    const float moved = w.processor.settings().cleanLowHz;
    CHECK (moved > 125.0f);
    name.setToggleState (false, juce::sendNotificationSync);
    CHECK (w.processor.settings().cleanLowHz == 0.0f);
    name.setToggleState (true, juce::sendNotificationSync);
    CHECK (w.processor.settings().cleanLowHz == moved);
}
