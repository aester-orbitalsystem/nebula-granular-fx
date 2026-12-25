#include "NebulaEditor.h"
#include "ui/Grid.h"

#include <doctest.h>

using namespace nebula::ui;

// Everything stands on the lines of plugin/ui/Grid.h. These tests look at what is drawn, not only at where controls are put.
namespace
{
struct Window
{
    NebulaProcessor processor;
    std::unique_ptr<NebulaEditor> editor { static_cast<NebulaEditor*> (processor.createEditor()) };

    static void collect (juce::Component& in, const std::function<void (juce::Component&)>& take)
    {
        for (auto* child : in.getChildren())
            if (child->isVisible())
            {
                take (*child);
                collect (*child, take);
            }
    }
    juce::Component& control (const juce::String& id)
    {
        juce::Component* found = nullptr;
        collect (*editor, [&] (juce::Component& c) { if (found == nullptr && c.getComponentID() == id) found = &c; });
        REQUIRE_MESSAGE (found != nullptr, id.toStdString());
        return *found;
    }
    void choose (const juce::String& algorithm)
    {
        auto& p = processor.parameter (nebula::id::algorithm);
        p.setValueNotifyingHost (p.getValueForText (algorithm));
    }

    // On the window's 1440 x 720.
    juce::Rectangle<float> place (juce::Component& c, juce::Rectangle<float> area)
    {
        const float scale = 1440.0f / static_cast<float> (editor->getWidth());
        return (editor->getLocalArea (&c, area) * scale);
    }
    juce::Rectangle<float> place (juce::Component& c) { return place (c, c.getLocalBounds().toFloat()); }

    // Around what a control draws, in a part of it.
    juce::Rectangle<float> ink (juce::Component& c, juce::Rectangle<int> part, float seen = 0.4f)
    {
        constexpr int fine = 4;
        const auto image = c.createComponentSnapshot (part, false, static_cast<float> (fine)).convertedToFormat (juce::Image::ARGB);
        const juce::Image::BitmapData pixels { image, juce::Image::BitmapData::readOnly };
        juce::Rectangle<int> found;
        for (int y = 0; y < image.getHeight(); ++y)
            for (int x = 0; x < image.getWidth(); ++x)
                if (pixels.getPixelColour (x, y).getFloatAlpha() > seen)
                    found = found.isEmpty() ? juce::Rectangle<int> { x, y, 1, 1 } : found.getUnion ({ x, y, 1, 1 });
        return place (c, found.toFloat() / static_cast<float> (fine) + part.getPosition().toFloat());
    }
    juce::Rectangle<float> ink (juce::Component& c) { return ink (c, c.getLocalBounds()); }

    juce::Rectangle<float> ring (Knob& k) { return place (k, juce::Rectangle<float> { 80.0f, 80.0f }.withCentre (k.numberArea().getCentre())); }
    juce::Rectangle<float> name (Knob& k)
    {
        const int below = juce::roundToInt (k.numberArea().getCentreY()) + 46;
        return ink (k, k.getLocalBounds().withTop (below));
    }
    std::vector<Knob*> knobs (juce::Component& in)
    {
        std::vector<Knob*> all;
        collect (in, [&] (juce::Component& c) { if (auto* k = dynamic_cast<Knob*> (&c)) all.push_back (k); });
        std::sort (all.begin(), all.end(), [&] (Knob* a, Knob* b) { return ring (*a).getX() < ring (*b).getX(); });
        return all;
    }
    juce::Component& panelOf (const juce::String& id)
    {
        auto* c = &control (id);
        while (dynamic_cast<LockablePanel*> (c) == nullptr && dynamic_cast<EffectPanel*> (c) == nullptr)
            c = c->getParentComponent();
        return *c;
    }
};

bool isNear (float a, float b, float room = 1.6f)   // a letter begins up to that far from its edge
 { return std::abs (a - b) <= room; }

#define CHECK_AT(what, found, wanted) CHECK_MESSAGE (isNear (found, wanted), juce::String (what).toStdString() << " is at " << (found) << " and not at " << (wanted))

void checkPanel (Window& w, juce::Component& panel, int firstColumn, int columns, bool isUpper)
{
    const auto area = w.place (panel);
    const auto name = panel.getTitle().isNotEmpty() ? panel.getTitle() : panel.getName();
    CHECK_AT (name + " left", area.getX(), grid::columnX (firstColumn));
    CHECK_AT (name + " right", area.getRight(), grid::columnX (firstColumn) + grid::columnsWidth (columns));
    CHECK_AT (name + " top", area.getY(), isUpper ? grid::top : grid::lowerY);
    CHECK_AT (name + " bottom", area.getBottom(), isUpper ? grid::top + grid::upperHeight : grid::bottom);

    const auto title = w.ink (panel, { 1, 24, 160, 24 }, 0.9f);   // brighter than the glass
    CHECK_AT (name + " title left", title.getX(), area.getX() + grid::padding);
    CHECK_AT (name + " title axis", title.getCentreY(), area.getY() + grid::titleAxis);

    for (auto* knob : w.knobs (panel))
    {
        CHECK_AT (name + " " + knob->getTitle() + " ring", w.ring (*knob).getY(), area.getBottom() - grid::ringFromBottom);
        CHECK_AT (name + " " + knob->getTitle() + " name", w.name (*knob).getBottom(), area.getBottom() - grid::padding);
        CHECK_AT (name + " " + knob->getTitle() + " name axis", w.name (*knob).getCentreX(), w.ring (*knob).getCentreX());
    }
}

// One row of knobs from one side of the panel to the other, at one distance.
void checkRow (Window& w, juce::Component& panel)
{
    const auto area = w.place (panel);
    const auto knobs = w.knobs (panel);
    REQUIRE (knobs.size() > 1);
    const auto name = panel.getTitle().isNotEmpty() ? panel.getTitle() : panel.getName();
    CHECK_AT (name + " first ring", w.ring (*knobs.front()).getX(), area.getX() + grid::padding);
    CHECK_AT (name + " last ring", w.ring (*knobs.back()).getRight(), area.getRight() - grid::padding);
    const float apart = (w.ring (*knobs.back()).getX() - w.ring (*knobs.front()).getX()) / static_cast<float> (knobs.size() - 1);
    for (std::size_t i = 1; i < knobs.size(); ++i)
        CHECK_AT (name + " distance of " + knobs[i]->getTitle(), w.ring (*knobs[i]).getX() - w.ring (*knobs[i - 1]).getX(), apart);
}

void checkRight (Window& w, juce::Component& c, juce::Component& panel)
{
    CHECK_AT (c.getName() + c.getTitle() + " right", w.ink (c).getRight(), w.place (panel).getRight() - grid::padding);
}
}

TEST_CASE ("the header, the sides and the buttons stand on the grid in every view")
{
    Window w;
    std::vector<juce::Rectangle<float>> under;
    for (const auto view : { View::main, View::adv, View::fx })
    {
        w.editor->showView (view);
        auto& about = w.control ("about nebula");
        const auto logo = w.ink (about, { 0, 0, 68, about.getHeight() });
        CHECK_AT ("logo left", logo.getX(), grid::margin);
        CHECK_AT ("logo axis", logo.getCentreX(), grid::leftAxis);
        const auto brand = w.ink (about, { 68, 0, 100, about.getHeight() });
        CHECK_AT ("ORBITAL SYSTEM left", brand.getX(), grid::left);
        const auto product = w.ink (about, { 200, 0, 120, about.getHeight() });
        for (const auto& part : { logo, brand, product })
            CHECK_AT ("the middle of the logo and the names", part.getCentreY(), 0.5f * grid::header);
        CHECK_AT ("settings axis", w.ink (w.control ("settings"), w.control ("settings").getLocalBounds(), 0.3f).getCentreX(), grid::rightAxis);

        for (const auto& [id, axis] : { std::pair { "panic", grid::leftAxis }, std::pair { "bypass", grid::rightAxis } })
        {
            auto& button = w.control (id);
            const auto box = w.ink (button, button.getLocalBounds().withHeight (56));
            CHECK_AT (id, box.getCentreX(), axis);
            CHECK_AT (juce::String (id) + " width", box.getWidth(), grid::side);
            CHECK_AT (juce::String (id) + " top", box.getY(), grid::buttonY);
            CHECK_AT (juce::String (id) + " name", w.ink (button, button.getLocalBounds().withTop (58)).getBottom(), grid::bottom);
        }
        // The line under the tab that is on.
        const char* const names[] { "main", "adv", "fx" };
        auto& tab = w.control (names[static_cast<int> (view)]);
        under.push_back (w.ink (tab));
        if (view == View::main)
        {
            CHECK_AT ("the preset's name", w.ink (w.control ("presets")).getCentreY(), 0.5f * grid::header);   // Init has no line under it
            continue;
        }
        for (const auto& [id, axis] : { std::pair { &nebula::id::inLevel, grid::leftAxis }, std::pair { &nebula::id::outLevel, grid::rightAxis } })
        {
            auto& bar = w.control (id->getParamID());
            const auto drawn = w.ink (bar, bar.getLocalBounds().withHeight (400));
            CHECK_AT (id->getParamID(), drawn.getCentreX(), axis);
            CHECK_AT (id->getParamID() + " top", drawn.getY(), grid::top);
        }
    }
    CHECK_AT ("MAIN to ADV", under[1].getX() - under[0].getRight(), 20.0f);
    CHECK_AT ("ADV to FX", under[2].getX() - under[1].getRight(), 20.0f);
    CHECK_AT ("FX to the edge of the panels", grid::right - under[2].getRight(), 24.0f);
}

TEST_CASE ("MAIN stands on the grid")
{
    Window w;
    w.editor->showView (View::main);
    const auto knobs = w.knobs (*w.control ("size").getParentComponent());
    REQUIRE (knobs.size() == 5);
    const auto axis = [&] (std::size_t i) { return w.ring (*knobs[i]).getCentreX(); };
    CHECK_AT ("the knob in the middle", axis (2), 720.0f);
    for (std::size_t i = 1; i < knobs.size(); ++i)
        CHECK_AT ("distance of " + knobs[i]->getTitle(), axis (i) - axis (i - 1), 240.0f);

    const auto box = [&] (const char* id) { auto& b = w.control (id); return w.ink (b, b.getLocalBounds().withHeight (56)); };
    const float between = box ("freeze").getX() - box ("panic").getRight();
    CHECK_AT ("RANDOM, below the first knob", box ("random").getCentreX(), axis (0));
    CHECK_AT ("FREEZE to RANDOM", box ("random").getX() - box ("freeze").getRight(), between);
    auto& mix = w.control ("mix");
    const auto drawn = w.ink (mix);
    CHECK_AT ("RANDOM to MIX", drawn.getX() - box ("random").getRight(), between);
    CHECK_AT ("MIX to BYPASS", box ("bypass").getX() - drawn.getRight(), between);
    CHECK_AT ("MIX axis", w.ink (mix, mix.getLocalBounds().withWidth (200)).getCentreY(), box ("panic").getCentreY());
}

TEST_CASE ("the presets and the version panel stand on the grid")
{
    Window w;
    const auto visible = [&] (juce::Component& c, juce::Rectangle<int> part) { return w.ink (c, part, 0.3f); };
    dynamic_cast<juce::Button&> (w.control ("presets")).onClick();
    auto& browser = *w.control ("showInFolder").getParentComponent();
    const auto panel = visible (browser, { 0, 300, 1440, 420 });
    CHECK_AT ("presets left", panel.getX(), grid::left);
    CHECK_AT ("presets right", panel.getRight(), grid::right);
    CHECK_AT ("presets bottom", panel.getBottom(), grid::bottom);
    dynamic_cast<juce::Button&> (w.control ("about nebula")).onClick();
    auto& about = w.control ("about");
    const auto version = visible (about, about.getLocalBounds());
    CHECK_AT ("version panel left", version.getX(), grid::margin);
    CHECK_AT ("version panel top", version.getY(), grid::top);
}

TEST_CASE ("ADV stands on the grid")
{
    Window w;
    w.editor->showView (View::adv);
    auto &grain = w.panelOf ("shape"), &position = w.panelOf ("position"), &algorithm = w.panelOf ("algorithm"), &modulation = w.panelOf ("lfo1Rate"), &spatial = w.panelOf ("width");
    checkPanel (w, grain, 0, 6, true);
    checkPanel (w, position, 6, 6, true);
    checkPanel (w, modulation, 4, 4, false);
    checkPanel (w, spatial, 8, 4, false);
    for (auto* panel : { &grain, &position, &spatial })
        checkRow (w, *panel);
    for (const char* name : { "Drift", "Orbit", "Halo", "Tide", "Afterimage" })
    {
        CAPTURE (name);
        w.choose (name);
        checkPanel (w, algorithm, 0, 4, false);
        checkRow (w, algorithm);
    }
    w.choose ("Orbit");
    for (const char* id : { "algorithm", "orbitResonance", "orbitPlay" })
        checkRight (w, w.control (id), algorithm);
    w.choose ("Halo");

    // MODULATION and SPATIAL go on from ALGORITHM: its knobs are above the same places in the panel.
    const auto four = w.knobs (algorithm), two = w.knobs (modulation), three = w.knobs (spatial);
    const auto inside = [&] (Knob* k, juce::Component& panel) { return w.ring (*k).getX() - w.place (panel).getX(); };
    CHECK_AT ("RATE", inside (two[0], modulation), inside (four[0], algorithm));
    CHECK_AT ("DEPTH", inside (two[1], modulation), inside (four[1], algorithm));
    CHECK_AT ("MONO LOW", inside (three[2], spatial), inside (four[3], algorithm));
    CHECK_AT ("SMOOTH", w.ink (w.control ("lfo1Smooth")).getX(), w.place (modulation).getX() + inside (four[2], algorithm));

    for (const char* id : { "lfo1Lean", "lfo1Smooth", "lfo1Phase", "LFO 2" })
        checkRight (w, w.control (id), modulation);
    checkRight (w, w.control ("cleanLow"), spatial);
    const auto axis = w.place (modulation).getY() + grid::titleAxis;
    CHECK_AT ("LFO 2 axis", w.ink (w.control ("LFO 2")).getCentreY(), axis);
    CHECK_AT ("algorithm axis", w.ink (w.control ("algorithm")).getCentreY(), axis);
    CHECK_AT ("clean low axis", w.ink (w.control ("cleanLowOn")).getCentreY(), axis);
    CHECK_AT ("SMOOTH axis", w.ink (w.control ("lfo1Smooth")).getCentreY(), w.ring (*two[0]).getCentreY());

    // The boxes of POSITION begin and end with its knobs.
    const auto six = w.knobs (position);
    CHECK_AT ("FREEZE menu", w.ink (w.control ("freezeMode")).getX(), w.ring (*six[0]).getX());
    CHECK_AT ("LENGTH", w.place (w.control ("freezeLength")).getRight(), w.ring (*six[3]).getRight());
}

TEST_CASE ("FX stands on the grid, whatever is open")
{
    Window w;
    w.editor->showView (View::fx);
    for (const auto& [open, knob] : { std::pair { "sink", "sinkDepth" }, std::pair { "comb", "combAmount" }, std::pair { "recast", "recastAmount" } })
    {
        dynamic_cast<juce::Button&> (w.control (open)).onClick();
        checkRow (w, w.panelOf (knob));
    }
    checkPanel (w, w.panelOf ("recastAmount"), 0, 4, false);
    checkPanel (w, w.panelOf ("siftAmount"), 4, 6, false);
    CHECK_AT ("MATTER", w.place (w.control ("recastMatter")).getX(), w.place (w.panelOf ("recastAmount")).getX() + grid::padding);
    checkRight (w, w.control ("recastKey"), w.panelOf ("recastAmount"));

    auto& spectral = w.panelOf ("siftAmount");
    const auto knobs = w.knobs (spectral);
    REQUIRE (knobs.size() == 6);
    const auto area = w.place (spectral);
    CHECK_AT ("first ring", w.ring (*knobs.front()).getX(), area.getX() + grid::padding);
    CHECK_AT ("last ring", w.ring (*knobs.back()).getRight(), area.getRight() - grid::padding);
    int pair = 0;
    for (const char* id : { "siftOn", "smearOn", "auroraOn" })
    {
        const auto line = w.ink (w.control (id));
        CHECK_AT (id, line.getX(), w.ring (*knobs[static_cast<std::size_t> (pair)]).getX());
        CHECK_AT (id, line.getRight(), w.ring (*knobs[static_cast<std::size_t> (pair + 1)]).getRight());
        pair += 2;
    }
}

// Set NEBULA_SNAPSHOTS to a folder to look at the views with the lines of the grid over them.
TEST_CASE ("the lines of the grid can be seen over the views")
{
    const auto folder = juce::SystemStats::getEnvironmentVariable ("NEBULA_SNAPSHOTS", {});
    if (folder.isEmpty())
        return;
    Window w;
    const auto save = [&] (const juce::String& name, bool withRows)
    {
        const float scale = 2880.0f / static_cast<float> (w.editor->getWidth());
        for (const bool withLines : { false, true })
        {
            auto image = w.editor->createComponentSnapshot (w.editor->getLocalBounds(), true, scale);
            if (withLines)
            {
                juce::Graphics g { image };
                g.addTransform (juce::AffineTransform::scale (static_cast<float> (image.getWidth()) / 1440.0f));
                const auto upright = [&] (int x, juce::Colour c) { g.setColour (c); g.fillRect (static_cast<float> (x) - 0.25f, 0.0f, 0.75f, 720.0f); };
                const auto level = [&] (int y, juce::Colour c) { g.setColour (c); g.fillRect (0.0f, static_cast<float> (y) - 0.25f, 1440.0f, 0.75f); };
                const juce::Colour lines { 0xff39e0e6 }, axes { 0xffff5fa8 };
                g.setColour (lines.withAlpha (0.07f));
                for (int i = 0; withRows && i < grid::numColumns; ++i)
                    g.fillRect (grid::columnX (i), grid::top, grid::columnsWidth (1), grid::bottom - grid::top);
                for (const int x : { grid::margin, grid::margin + grid::side, grid::left, grid::right, grid::right + grid::gutter, 1440 - grid::margin })
                    upright (x, lines);
                for (const int x : { grid::leftAxis, grid::rightAxis })
                    upright (x, axes.withAlpha (0.8f));
                upright (720, axes.withAlpha (0.8f));
                for (const int y : { grid::header / 2, grid::buttonAxis })
                    level (y, axes.withAlpha (0.8f));
                for (const int y : { grid::top, grid::bottom })
                    level (y, lines);
                if (withRows)
                    for (const int y : { grid::top + grid::upperHeight, grid::lowerY, grid::bottom - grid::padding, grid::bottom - grid::ringFromBottom })
                        level (y, lines);
            }
            juce::FileOutputStream out { juce::File { folder }.getChildFile (name + (withLines ? "-lines.png" : ".png")) };
            out.setPosition (0);
            juce::PNGImageFormat {}.writeImageToStream (image, out);
        }
    };
    const auto settle = [&]
    {
        for (int i = 0; i < 30; ++i)
        {
            w.editor->showSound (0.05f);
            w.editor->showLfos (0.05f);
        }
    };
    w.editor->showView (View::main);
    save ("grid-main", false);
    w.editor->showView (View::adv);
    for (const char* name : { "Halo", "Orbit", "Drift" })
    {
        w.choose (name);
        settle();
        save ("grid-adv-" + juce::String (name).toLowerCase(), true);
    }
    w.editor->showView (View::fx);
    settle();
    save ("grid-fx", true);
    Window::collect (*w.editor, [&] (juce::Component& c) { if (c.getComponentID() == "LFO 1") dynamic_cast<juce::Button&> (c).onClick(); });
    settle();
    save ("grid-fx-lfo", true);
}
