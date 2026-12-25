#include "NebulaEditor.h"
#include "RandomSound.h"

#include <doctest.h>

#include <set>

using nebula::Preset;
using nebula::PresetLibrary;

namespace
{
struct TemporaryFolder
{
    TemporaryFolder() { root.createDirectory(); }
    ~TemporaryFolder() { root.deleteRecursively(); }
    juce::File root = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("nebula-presets", {});
    juce::File presets = root.getChildFile ("Presets");
};

void set (NebulaProcessor& p, const juce::ParameterID& id, const char* text)
{
    auto& parameter = p.parameter (id);
    parameter.setValueNotifyingHost (parameter.getValueForText (text));
}

juce::String shown (NebulaProcessor& p, const juce::ParameterID& id) { return p.parameter (id).getCurrentValueAsText(); }

const Preset* find (const PresetLibrary& library, const juce::String& name)
{
    for (const auto& preset : library.presets())
        if (preset.name == name)
            return &preset;
    return nullptr;
}
}

TEST_CASE ("a preset brings back every parameter of MAIN and ADV, except the FREEZE button, BYPASS and CLEAN LOW")
{
    NebulaProcessor from;
    juce::Random random { 7 };
    for (auto* p : from.getParameters())
        p->setValueNotifyingHost (random.nextFloat());
    set (from, nebula::id::freeze, "On");
    const auto read = Preset::fromJson (from.capturePreset ("Test", "Zoe").toJson());
    REQUIRE (read.has_value());
    CHECK (read->values.size() == from.getParameters().size() - 4);   // FREEZE, BYPASS and the two of CLEAN LOW

    NebulaProcessor to;
    CHECK (to.differsFrom (*read));
    to.loadPreset (*read);
    CHECK_FALSE (to.differsFrom (*read));
    for (int i = 0; i < from.getParameters().size(); ++i)
    {
        const auto& a = *dynamic_cast<juce::RangedAudioParameter*> (from.getParameters()[i]);
        const auto& b = *dynamic_cast<juce::RangedAudioParameter*> (to.getParameters()[i]);
        CAPTURE (a.getParameterID().toStdString());
        if (! nebula::belongsToPresets (a))
            CHECK (b.getValue() == b.getDefaultValue());
        else
            CHECK (b.getValue() == doctest::Approx (a.getValue()).epsilon (0.0005));
    }
}

TEST_CASE ("a preset resets what it does not name, and survives wrong or newer content")
{
    NebulaProcessor p;
    set (p, nebula::id::memory, "80");
    set (p, nebula::id::algorithm, "Halo");
    const auto preset = Preset::fromJson (R"({ "nebulaPreset": 9, "name": " A\nb ", "future": [1],
        "values": { "size": 1e99, "mix": "loud", "algorithm": "Unknown", "sync": 3, "sizeNote": "1/4d", "position": -50, "newKnob": 4 } })");
    REQUIRE (preset.has_value());
    CHECK (preset->name == "Ab");
    p.loadPreset (*preset);
    CHECK (shown (p, nebula::id::memory) == "0");
    CHECK (shown (p, nebula::id::algorithm) == "Off");
    CHECK (shown (p, nebula::id::size) == "2000");
    CHECK (shown (p, nebula::id::position) == "0");
    CHECK (shown (p, nebula::id::mix) == "50");
    CHECK (shown (p, nebula::id::sizeNote) == "1/4D");

    for (const char* bad : { "", "[]", "{}", "not json", R"({ "nebulaPreset": 1, "name": "x" })", R"({ "nebulaPreset": 1, "values": {} })", R"({ "nebulaPreset": 1, "name": "x", "values": 3 })" })
    {
        CAPTURE (bad);
        CHECK_FALSE (Preset::fromJson (bad).has_value());
    }
}

TEST_CASE ("a preset is saved in USER, in its artist's folder, and found again")
{
    const TemporaryFolder temporary;
    PresetLibrary library { temporary.presets };
    NebulaProcessor p;
    set (p, nebula::id::size, "432");
    auto preset = p.capturePreset ("Nuit / 1", juce::String::fromUTF8 (" Zo\xc3\xab "));
    REQUIRE (library.save (preset).wasOk());
    CHECK (preset.file == temporary.presets.getChildFile (juce::String::fromUTF8 ("User/Zo\xc3\xab/Nuit  1.nebula")));
    CHECK (preset.file.existsAsFile());
    CHECK (library.lastArtist() == juce::String::fromUTF8 ("Zo\xc3\xab"));

    const PresetLibrary again { temporary.presets };
    const auto* found = find (again, "Nuit / 1");
    REQUIRE (found != nullptr);
    CHECK (found->artist == juce::String::fromUTF8 ("Zo\xc3\xab"));
    CHECK (found->file == preset.file);
    CHECK (found->own);
    CHECK_FALSE (found->isArtist());
    CHECK (again.presets().back().name == "Nuit / 1");   // USER comes after Factory

    auto nameless = p.capturePreset (" ", "Someone");
    CHECK (library.save (nameless).failed());
}

TEST_CASE ("names that Windows refuses still make a file inside the artist's folder")
{
    const TemporaryFolder temporary;
    PresetLibrary library { temporary.presets };
    NebulaProcessor p;
    for (const char* name : { "CON", "com1", "..", "../../up", "end.", "a:b*c?", "\\" })
    {
        CAPTURE (name);
        auto preset = p.capturePreset (name, "..");
        REQUIRE (library.save (preset).wasOk());
        CHECK (preset.file.isAChildOf (temporary.presets.getChildFile ("User")));
        CHECK (preset.file.getParentDirectory().getParentDirectory() == temporary.presets.getChildFile ("User"));
        CHECK_FALSE (preset.file.getFileNameWithoutExtension().trimCharactersAtEnd (". ").isEmpty());
        CHECK_FALSE (preset.file.getFileNameWithoutExtension().equalsIgnoreCase ("con"));
        CHECK (find (library, name) != nullptr);
    }
}

TEST_CASE ("a file received from a friend appears wherever it is put, and broken ones are skipped")
{
    const TemporaryFolder temporary;
    const juce::String text { R"({ "nebulaPreset": 1, "name": "Gift", %"values": { "size": 300 } })" };
    temporary.presets.getChildFile ("Artist/Max/a.nebula").create();
    temporary.presets.getChildFile ("Artist/Max/a.nebula").replaceWithText (text.replace ("%", ""));
    temporary.presets.getChildFile ("b.nebula").replaceWithText (text.replace ("Gift", "Loose").replace ("%", "\"artist\": \"Lou\", "));
    temporary.presets.getChildFile ("Artist/c.nebula").replaceWithText (text.replace ("Gift", "Nobody").replace ("%", ""));
    temporary.presets.getChildFile ("Artist/broken.nebula").replaceWithText ("{ \"nebulaPreset\": 1,");
    PresetLibrary library { temporary.presets };
    REQUIRE (find (library, "Gift") != nullptr);
    CHECK (find (library, "Gift")->artist == "Max");
    for (const auto& preset : library.presets())
        CHECK_FALSE (preset.isArtist());   // not even from the folder where alpha 3 saved them
    REQUIRE (find (library, "Loose") != nullptr);
    CHECK (find (library, "Loose")->artist == "Lou");
    REQUIRE (find (library, "Nobody") != nullptr);
    CHECK (find (library, "Nobody")->artist == "Unknown");
    const auto size = library.presets().size();

    // Saving it again keeps the file where it is.
    auto loose = *find (library, "Loose");
    CHECK (library.fileFor ("loose", "LOU") == loose.file);
    REQUIRE (library.save (loose).wasOk());
    CHECK (loose.file == temporary.presets.getChildFile ("b.nebula"));
    CHECK (library.presets().size() == size);
}

TEST_CASE ("what the LFOs move is saved in the project and in presets")
{
    using nebula::ModTarget;
    NebulaProcessor from;
    from.setLfoAmount (0, ModTarget::size, 0.3f);
    from.setLfoAmount (0, ModTarget::orbitRate, -0.45f);
    from.setLfoAmount (1, ModTarget::monoLow, 0.0f);
    juce::MemoryBlock data;
    from.getStateInformation (data);
    NebulaProcessor project, preset;
    project.setLfoAmount (1, ModTarget::pan, 1.0f);   // goes when the project opens
    project.setStateInformation (data.getData(), static_cast<int> (data.getSize()));
    CHECK (project.lfoAmounts().isCloseTo (from.lfoAmounts()));

    const auto read = Preset::fromJson (from.capturePreset ("Test", "Zoe").toJson());
    REQUIRE (read.has_value());
    CHECK (preset.differsFrom (*read));
    preset.loadPreset (*read);
    CHECK (preset.lfoAmounts().isCloseTo (from.lfoAmounts()));
    CHECK (preset.lfoAmounts().count (0) == 2);
    CHECK (preset.lfoAmounts().get (1, ModTarget::monoLow) == 0.0f);
    CHECK_FALSE (preset.differsFrom (*read));
    preset.setLfoAmount (0, ModTarget::size, 0.31f);
    CHECK (preset.differsFrom (*read));
    CHECK (preset.settings().lfos[0].amounts[static_cast<std::size_t> (ModTarget::size)] == 0.31f);
}

TEST_CASE ("LFOs from before the bank keep their shape, and a new shape is saved")
{
    using nebula::LfoShape;
    const auto old = Preset::fromJson (R"({ "nebulaPreset": 1, "name": "Old", "artist": "Zoe", "values": { "lfo1Shape": "Ramp down", "lfo1Phase": 90 }, "connections": {} })");
    REQUIRE (old.has_value());
    NebulaProcessor p;
    set (p, nebula::id::lfo (1, "Bank"), "Chaos");
    set (p, nebula::id::lfo (1, "Lean"), "40");
    set (p, nebula::id::lfo (1, "Smooth"), "40");
    p.loadPreset (*old);
    const auto check = [] (const nebula::LfoParams& lfo)
    {
        CHECK (lfo.shape == LfoShape::rampDown);
        CHECK (lfo.phase == 0.25f);
        CHECK (lfo.lean == 0.0f);
        CHECK (lfo.smooth == 0.0f);
    };
    check (p.settings().lfos[0]);

    // A project without the new parameters, and automation of the old one.
    juce::MemoryBlock data;
    p.getStateInformation (data);
    auto xml = juce::AudioProcessor::getXmlFromBinary (data.getData(), static_cast<int> (data.getSize()));
    for (const char* name : { "lfo1Bank", "lfo1Lean", "lfo1Smooth", "lfo1Wild" })
        xml->removeChildElement (xml->getChildByAttribute ("id", name), true);
    juce::AudioProcessor::copyXmlToBinary (*xml, data);
    NebulaProcessor project;
    set (project, nebula::id::lfo (1, "Bank"), "Leaps");
    project.setStateInformation (data.getData(), static_cast<int> (data.getSize()));
    check (project.settings().lfos[0]);
    project.parameter (nebula::id::lfo (1, "Shape")).setValueNotifyingHost (1.0f);
    CHECK (project.settings().lfos[0].shape == LfoShape::square);

    set (project, nebula::id::lfo (1, "Bank"), "3-3-2");
    const auto saved = Preset::fromJson (project.capturePreset ("New", "Zoe").toJson());
    REQUIRE (saved.has_value());
    p.loadPreset (*saved);
    CHECK (p.settings().lfos[0].shape == LfoShape::threeThreeTwo);
    CHECK_FALSE (p.differsFrom (*saved));
}

TEST_CASE ("an LFO from alpha 1 keeps its target and its DEPTH")
{
    using nebula::ModTarget;
    const auto old = Preset::fromJson (R"({ "nebulaPreset": 1, "name": "Old", "artist": "Zoe", "values": { "lfo1Target": "Density", "lfo2Depth": 50, "lfo2Target": "Off" } })");
    REQUIRE (old.has_value());
    NebulaProcessor p;
    CHECK (p.settings().lfos[0].depth == 1.0f);   // a new LFO starts at full depth
    p.loadPreset (*old);
    CHECK (p.settings().lfos[0].depth == 0.5f);   // left out, so it is what it was then
    CHECK (p.settings().lfos[0].target == ModTarget::density);
    CHECK (p.settings().lfos[1].depth == 1.0f);   // it moves nothing
    CHECK (p.lfoAmounts().get (0, ModTarget::density) == 1.0f);
    CHECK_FALSE (p.differsFrom (*old));

    // Once its amount is set, it leaves the old parameter, and is never counted twice.
    p.setLfoAmount (0, ModTarget::density, 0.6f);
    CHECK (shown (p, nebula::id::lfo (1, "Target")) == "Off");
    CHECK (p.lfoAmounts().get (0, ModTarget::density) == 0.6f);
    CHECK (p.lfoAmounts().count (0) == 1);
    CHECK (p.differsFrom (*old));
    p.setLfoAmount (0, ModTarget::density, 1.0f);
    CHECK_FALSE (p.differsFrom (*old));
    set (p, nebula::id::lfo (1, "Target"), "Density");   // automation of the old parameter
    CHECK (p.settings().lfos[0].target == ModTarget::off);
    CHECK (p.lfoAmounts().count (0) == 1);
    p.setLfoAmount (0, ModTarget::density, {});
    CHECK (p.lfoAmounts().count (0) == 0);

    // The same in a project, which has no word of connections either.
    set (p, nebula::id::lfo (2, "Target"), "Pan");
    set (p, nebula::id::lfo (2, "Depth"), "-20");
    p.setLfoAmount (0, ModTarget::size, 0.5f);
    juce::MemoryBlock data;
    p.getStateInformation (data);
    auto xml = juce::AudioProcessor::getXmlFromBinary (data.getData(), static_cast<int> (data.getSize()));
    REQUIRE (xml != nullptr);
    CHECK (xml->hasAttribute ("connections"));
    xml->removeAttribute ("connections");
    xml->removeChildElement (xml->getChildByAttribute ("id", "lfo1Depth"), true);
    juce::AudioProcessor::copyXmlToBinary (*xml, data);
    NebulaProcessor opened;
    opened.setStateInformation (data.getData(), static_cast<int> (data.getSize()));
    CHECK (opened.settings().lfos[0].depth == 0.5f);
    CHECK (opened.settings().lfos[1].depth == doctest::Approx (-0.2));
    CHECK (opened.settings().lfos[1].target == ModTarget::pan);
    CHECK (opened.lfoAmounts().count (0) == 0);
}

TEST_CASE ("wrong amounts in a file are left out")
{
    const auto read = Preset::fromJson (R"({ "nebulaPreset": 1, "name": "Odd", "artist": "Zoe", "values": {}, "connections": { "lfo1": { "size": 900, "pan": "far", "nothing": 3 }, "lfo2": [1, 2], "lfo3": {} } })");
    REQUIRE (read.has_value());
    REQUIRE (read->connections.has_value());
    CHECK (read->connections->count (0) == 1);
    CHECK (read->connections->get (0, nebula::ModTarget::size) == 1.0f);
    CHECK (read->connections->count (1) == 0);
}

TEST_CASE ("a project tells an artist's preset from a saved one, and one from alpha 3 only had saved ones")
{
    Preset artists { .name = "Same", .artist = "Zoe", .group = {}, .values = { { "size", 300.0 } }, .file = {} };
    REQUIRE (artists.isArtist());
    NebulaProcessor from, to;
    from.loadPreset (artists);
    juce::MemoryBlock project;
    from.getStateInformation (project);
    to.setStateInformation (project.getData(), static_cast<int> (project.getSize()));
    CHECK (to.preset().isArtist());
    CHECK (to.preset().isSameAs (artists));

    auto xml = juce::AudioProcessor::getXmlFromBinary (project.getData(), static_cast<int> (project.getSize()));
    REQUIRE (xml != nullptr);
    REQUIRE (xml->hasAttribute ("presetIsArtist"));
    xml->removeAttribute ("presetIsArtist");
    juce::AudioProcessor::copyXmlToBinary (*xml, project);
    to.setStateInformation (project.getData(), static_cast<int> (project.getSize()));
    CHECK (to.preset().own);
}

TEST_CASE ("the project remembers its preset, and tells whether it was changed")
{
    juce::MemoryBlock project;
    {
        NebulaProcessor p;
        CHECK (p.preset().isInit());
        auto preset = p.capturePreset ("Mine", "Zoe");
        preset.values.set ("size", 300.0);
        p.loadPreset (preset);
        set (p, nebula::id::mix, "12");
        p.getStateInformation (project);
    }
    NebulaProcessor p;
    p.setStateInformation (project.getData(), static_cast<int> (project.getSize()));
    CHECK (p.preset().name == "Mine");
    CHECK (p.preset().artist == "Zoe");
    CHECK (p.preset().own);
    CHECK (p.differsFrom (p.preset()));
    CHECK (shown (p, nebula::id::mix) == "12");   // the change is kept
    p.loadPreset (p.preset());
    CHECK_FALSE (p.differsFrom (p.preset()));
    CHECK (shown (p, nebula::id::size) == "300");
}

TEST_CASE ("every built-in preset names real parameters with values they accept, and no two are alike")
{
    const TemporaryFolder temporary;
    const PresetLibrary library { temporary.presets };
    CHECK (library.presets().size() >= 55);
    std::set<juce::String> names;
    for (const auto& preset : library.presets())
    {
        CAPTURE (preset.name.toStdString());
        CHECK (names.insert (preset.name + "/" + preset.artist).second);
        CHECK ((preset.group.isNotEmpty() || ! preset.isFactory()));
        NebulaProcessor p;
        p.loadPreset (preset);
        std::set<juce::String> known;
        for (auto* each : p.getParameters())
        {
            const auto& parameter = *dynamic_cast<juce::RangedAudioParameter*> (each);
            const auto id = parameter.getParameterID();
            known.insert (id);
            if (const auto* stored = preset.values.getVarPointer (id))
            {
                CAPTURE (id.toStdString());
                const auto now = nebula::presetValue (parameter);
                if (now.isDouble())
                    CHECK (static_cast<double> (*stored) == doctest::Approx (static_cast<double> (now)).epsilon (0.002));
                else
                    CHECK (stored->toString() == now.toString());
            }
        }
        for (const auto& value : preset.values)
        {
            CAPTURE (value.name.toString().toStdString());
            CHECK (known.count (value.name.toString()) == 1);
        }
    }
}

namespace
{
// A window whose presets folder is a temporary one.
struct PresetWindow
{
    TemporaryFolder temporary;
    NebulaProcessor processor;
    nebula::ui::NebulaEditor editor { processor, temporary.presets };

    static juce::Component* search (juce::Component& in, const juce::String& id)
    {
        for (auto* child : in.getChildren())
        {
            if (child->getComponentID() == id)
                return child;
            if (auto* deeper = search (*child, id))
                return deeper;
        }
        return nullptr;
    }
    template <typename Type> Type& get (const juce::String& id)
    {
        auto* found = dynamic_cast<Type*> (search (editor, id));
        REQUIRE_MESSAGE (found != nullptr, id.toStdString());
        return *found;
    }
    nebula::ui::PresetBrowser& browser()
    {
        nebula::ui::PresetBrowser* found = nullptr;
        for (auto* c = search (editor, "showInFolder"); c != nullptr && found == nullptr; c = c->getParentComponent())
            found = dynamic_cast<nebula::ui::PresetBrowser*> (c);
        REQUIRE (found != nullptr);
        return *found;
    }
    void click (const juce::String& id)
    {
        auto& button = get<juce::Button> (id);
        REQUIRE (button.isEnabled());
        button.onClick();
        browser().handleUpdateNowIfNeeded();
    }
    bool isVisible (const juce::String& id)
    {
        auto* c = search (editor, id);
        while (c != nullptr && c != &editor && c->isVisible())
            c = c->getParentComponent();
        return c == &editor;
    }
};
}

TEST_CASE ("the presets take the place of MAIN's controls, and a click on a name loads it")
{
    PresetWindow w;
    CHECK (w.isVisible ("size"));
    w.click ("presets");
    CHECK_FALSE (w.isVisible ("size"));
    CHECK (w.isVisible ("preset:Three Moons"));
    w.click ("preset:Three Moons");
    CHECK (w.processor.preset().name == "Three Moons");
    CHECK (shown (w.processor, nebula::id::algorithm) == "Orbit");
    CHECK (w.isVisible ("preset:Three Moons"));   // it stays open
    w.click ("main");
    CHECK (w.isVisible ("size"));
    CHECK_FALSE (w.isVisible ("preset:Three Moons"));
}

TEST_CASE ("a click beside the presets closes them, but keeps a form that is being filled")
{
    PresetWindow w;
    w.editor.setVisible (true);
    const auto clickAt = [&] (int x, int y)
    {
        const float scale = static_cast<float> (w.editor.getWidth()) / static_cast<float> (nebula::ui::designWidth);
        const auto place = juce::Point { x, y }.toFloat() * scale;
        auto* under = w.editor.getComponentAt (place.toInt());
        REQUIRE (under != nullptr);
        CHECK (dynamic_cast<juce::Button*> (under) == nullptr);
        const auto at = under->getLocalPoint (&w.editor, place);
        const auto now = juce::Time::getCurrentTime();
        under->mouseDown ({ juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys::leftButtonModifier, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, under, under, now, at, now, 1, false });
    };

    for (const auto place : { juce::Point { 720, 250 }, juce::Point { 80, 600 }, juce::Point { 720, 708 } })
    {
        w.click ("presets");
        REQUIRE (w.browser().isOpen());
        clickAt (place.x, place.y);
        CHECK_FALSE (w.browser().isOpen());
        CHECK (w.isVisible ("size"));
    }

    // Not a click on the panel itself, between the names or on its edge, nor the arrows, which show the next preset in it.
    w.click ("presets");
    clickAt (326, 460);
    clickAt (720, 688);
    w.click ("next preset");
    CHECK (w.browser().isOpen());

    w.click ("save");
    w.get<juce::TextEditor> ("presetName").setText ("Brume");
    clickAt (720, 250);
    CHECK (w.browser().isSaving());
    CHECK (w.get<juce::TextEditor> ("presetName").getText() == "Brume");
    w.click ("cancelSave");
    clickAt (720, 250);
    CHECK_FALSE (w.browser().isOpen());
}

TEST_CASE ("ADV closes the presets and hides them from the header")
{
    PresetWindow w;
    w.click ("presets");
    w.click ("adv");
    for (const char* id : { "presets", "save", "previous preset", "next preset", "preset:Three Moons" })
        CHECK_FALSE (w.isVisible (id));
    w.click ("main");
    CHECK (w.isVisible ("presets"));
    CHECK (w.isVisible ("size"));
}

TEST_CASE ("the arrows go through every preset and around")
{
    PresetWindow w;
    const PresetLibrary library { w.temporary.presets };
    for (const auto& preset : library.presets())
    {
        w.click ("next preset");
        CHECK (w.processor.preset().isSameAs (preset));
    }
    w.click ("next preset");
    CHECK (w.processor.preset().isInit());
    w.click ("previous preset");
    CHECK (w.processor.preset().isSameAs (library.presets().back()));
}

TEST_CASE ("SAVE writes what is heard, warns before it replaces, and shows the file")
{
    PresetWindow w;
    auto& browser = w.browser();
    juce::File shownFile;
    browser.reveal = [&] (const juce::File& file) { shownFile = file; };

    w.click ("presets");
    w.click ("showInFolder");
    CHECK (shownFile == w.temporary.presets);
    CHECK (shownFile.getChildFile ("User").isDirectory());
    CHECK (shownFile.isDirectory());

    set (w.processor, nebula::id::size, "321");
    w.click ("save");
    auto& name = w.get<juce::TextEditor> ("presetName");
    auto& artist = w.get<juce::TextEditor> ("presetArtist");
    auto& confirm = w.get<juce::Button> ("confirmSave");
    CHECK_FALSE (confirm.isEnabled());
    name.setText ("Brume");
    artist.setText ("oka");
    name.onTextChange();
    CHECK (confirm.getButtonText() == "SAVE");
    w.click ("confirmSave");
    CHECK_FALSE (browser.isSaving());
    CHECK (w.processor.preset().name == "Brume");
    CHECK_FALSE (w.processor.differsFrom (w.processor.preset()));
    CHECK (w.isVisible ("preset:Brume"));
    w.click ("showInFolder");
    CHECK (shownFile == w.temporary.presets.getChildFile ("User/oka/Brume.nebula"));

    // The same name again.
    set (w.processor, nebula::id::size, "500");
    CHECK (w.processor.differsFrom (w.processor.preset()));
    w.click ("save");
    CHECK (name.getText() == "Brume");
    CHECK (confirm.getButtonText() == "REPLACE");
    w.click ("cancelSave");
    CHECK (static_cast<double> (Preset::fromJson (shownFile.loadFileAsString())->values["size"]) == 321.0);
    w.click ("save");
    w.click ("confirmSave");
    CHECK (static_cast<double> (Preset::fromJson (shownFile.loadFileAsString())->values["size"]) == 500.0);

    // After a Factory preset the name is free, and the artist is remembered.
    w.click ("next preset");
    REQUIRE (w.processor.preset().isFactory());
    w.click ("save");
    CHECK (name.getText().isEmpty());
    CHECK (artist.getText() == "oka");
}

TEST_CASE ("a preset from before tags gets them from SAVE, without a change to its sound")
{
    PresetWindow w;
    const auto file = w.temporary.presets.getChildFile ("Artist/Mina/Old Friend.nebula");
    REQUIRE (file.getParentDirectory().createDirectory().wasOk());
    // As alpha 3 wrote them, but with neither TEXTURE nor MONO LOW, whose defaults have changed since.
    file.replaceWithText (R"({"nebulaPreset": 1, "name": "Old Friend", "artist": "Mina", "values": {"size": 333, "mix": 80, "outLevel": -3.5,
        "siftOn": true, "siftAmount": 61, "lfo1Target": "Position", "lfo1Shape": "Triangle", "lfo1Depth": 40}, "connections": {"lfo2": {"siftTilt": 35}}})");
    w.click ("presets");
    w.click ("preset:USER");
    CHECK (PresetWindow::search (w.editor, "preset:Mina") == nullptr);
    w.click ("preset:Old Friend");
    CHECK (w.processor.preset().tags.isEmpty());
    CHECK_FALSE (w.processor.differsFrom (w.processor.preset()));
    CHECK (shown (w.processor, nebula::id::texture) == "25");
    CHECK (shown (w.processor, nebula::id::monoLow) == "Off");
    std::vector<float> before;
    for (auto* parameter : w.processor.getParameters())
        before.push_back (parameter->getValue());
    const auto moved = w.processor.lfoAmounts();

    w.click ("save");
    CHECK (w.get<juce::TextEditor> ("presetName").getText() == "Old Friend");
    CHECK (w.get<juce::TextEditor> ("presetArtist").getText() == "Mina");
    w.get<juce::Button> ("mark:VOCALS").setToggleState (true, juce::dontSendNotification);
    w.get<juce::TextEditor> ("presetDescription").setText ("Soft and close", true);
    CHECK (w.get<juce::Button> ("confirmSave").getButtonText() == "REPLACE");
    w.click ("confirmSave");

    const auto written = Preset::fromJson (file.loadFileAsString());
    REQUIRE (written.has_value());
    CHECK (written->tags == juce::StringArray { "VOCALS" });
    CHECK (written->description == "Soft and close");
    NebulaProcessor other;
    other.loadPreset (*written);
    for (int i = 0; i < other.getParameters().size(); ++i)
        CHECK (other.getParameters()[i]->getValue() == doctest::Approx (before[static_cast<std::size_t> (i)]).epsilon (0.001));
    CHECK (other.lfoAmounts().isCloseTo (moved));
}

TEST_CASE ("a new Nebula is on Init, and a project keeps its own settings and name")
{
    PresetWindow w;
    CHECK (w.processor.preset().isInit());
    CHECK_FALSE (w.processor.differsFrom (w.processor.preset()));
    CHECK (shown (w.processor, nebula::id::texture) == "0");
    CHECK (shown (w.processor, nebula::id::monoLow) == "40");

    // Init brings all of it back, from any preset.
    // Kept off the stack: with the window's own, three of them nearly fill the 1 MB of Windows.
    const auto untouchedOwner = std::make_unique<NebulaProcessor>();
    auto& untouched = *untouchedOwner;
    w.click ("presets");
    w.click ("preset:Supernova");
    w.click ("preset:Init");
    CHECK (w.processor.preset().isInit());
    for (int i = 0; i < untouched.getParameters().size(); ++i)
        CHECK (w.processor.getParameters()[i]->getValue() == doctest::Approx (untouched.getParameters()[i]->getValue()).epsilon (0.0005));

    // A copy in the DAW.
    set (w.processor, nebula::id::size, "432");
    juce::MemoryBlock project;
    w.processor.getStateInformation (project);
    const auto copyOwner = std::make_unique<NebulaProcessor>();
    auto& copy = *copyOwner;
    copy.setStateInformation (project.getData(), static_cast<int> (project.getSize()));
    CHECK (copy.preset().isInit());
    CHECK (shown (copy, nebula::id::size) == "432");
    CHECK (copy.differsFrom (copy.preset()));
}

TEST_CASE ("projects and presets from before Init keep TEXTURE at 25 % and MONO LOW off")
{
    NebulaProcessor p;
    p.loadPreset (*Preset::fromJson (R"({ "nebulaPreset": 1, "name": "Old", "artist": "Zoe", "values": { "size": 300 } })"));
    CHECK (shown (p, nebula::id::texture) == "25");
    CHECK (shown (p, nebula::id::monoLow) == "Off");
    CHECK_FALSE (p.differsFrom (p.preset()));

    // A project as alpha 3 saved it, without a preset: named Init only if it is the same.
    const auto open = [] (const char* texture, const char* monoLow)
    {
        NebulaProcessor from;
        juce::MemoryBlock data;
        from.getStateInformation (data);
        auto xml = juce::AudioProcessor::getXmlFromBinary (data.getData(), static_cast<int> (data.getSize()));
        xml->setAttribute ("preset", "");
        xml->removeChildElement (xml->getChildByAttribute ("id", "bypass"), true);
        for (const auto& [name, value] : { std::pair { "texture", texture }, std::pair { "monoLow", monoLow } })
            if (auto* child = xml->getChildByAttribute ("id", name); juce::String (value).isEmpty())
                xml->removeChildElement (child, true);
            else
                child->setAttribute ("value", value);
        juce::AudioProcessor::copyXmlToBinary (*xml, data);
        auto to = std::make_unique<NebulaProcessor>();
        to->getBypassParameter()->setValueNotifyingHost (1.0f);
        to->setStateInformation (data.getData(), static_cast<int> (data.getSize()));
        CHECK_FALSE (to->isBypassed());
        return to;
    };
    for (const char* missingOrNot : { "25", "" })
    {
        const auto old = open (missingOrNot, juce::String (missingOrNot).isEmpty() ? "" : "20");
        CHECK (shown (*old, nebula::id::texture) == "25");
        CHECK (shown (*old, nebula::id::monoLow) == "Off");
        CHECK (old->preset().name.isEmpty());
    }
    CHECK (open ("0", "40")->preset().isInit());
}

TEST_CASE ("every Factory preset has tags, a description and a MONO LOW that is on")
{
    const TemporaryFolder temporary;
    const PresetLibrary library { temporary.presets };
    for (const auto& preset : library.presets())
    {
        CAPTURE (preset.name.toStdString());
        CHECK_FALSE (preset.tags.isEmpty());
        CHECK (preset.description.isNotEmpty());
        CHECK (static_cast<double> (preset.values["monoLow"]) >= 40.0);
    }
}

TEST_CASE ("tags and a description are optional, and what is unknown is left out")
{
    const auto read = Preset::fromJson (R"({ "nebulaPreset": 1, "name": "x", "values": {}, "tags": ["pads", "Whales", 3, "DRUMS", "PADS"], "description": " One\nline " })");
    REQUIRE (read.has_value());
    CHECK (read->tags == juce::StringArray { "DRUMS", "PADS" });
    CHECK (read->description == "Oneline");
    const auto again = Preset::fromJson (read->toJson());
    CHECK (again->tags == read->tags);
    CHECK (again->description == read->description);
    CHECK (Preset::fromJson (R"({ "nebulaPreset": 1, "name": "x", "values": {}, "tags": "DRUMS", "description": 4 })")->tags.isEmpty());
    CHECK (Preset::fromJson (R"({ "nebulaPreset": 1, "name": "x", "values": {}, "description": ")" + juce::String::repeatedString ("a", 90) + "\" }")->description.length() == 58);
}

TEST_CASE ("a tag filters the presets and the arrows, and the form saves tags and a description")
{
    PresetWindow w;
    const auto toggle = [&] (const juce::String& id)
    {
        auto& button = w.get<juce::Button> (id);
        button.setToggleState (! button.getToggleState(), juce::dontSendNotification);
        juce::NullCheckedInvocation::invoke (button.onClick);
        w.browser().handleUpdateNowIfNeeded();
    };
    w.click ("presets");
    toggle ("tag:PADS");
    CHECK (w.isVisible ("preset:Weightless"));
    CHECK (PresetWindow::search (w.editor, "preset:Pulsar") == nullptr);
    CHECK (w.isVisible ("preset:Init"));
    for (int i = 0; i < 5; ++i)
    {
        w.click ("next preset");
        CHECK (w.processor.preset().tags.contains ("PADS"));
    }
    toggle ("tag:DRUMS");
    CHECK (PresetWindow::search (w.editor, "preset:Weightless") == nullptr);
    CHECK (w.isVisible ("preset:Pulsar"));

    w.click ("save");
    CHECK_FALSE (w.isVisible ("tag:DRUMS"));
    w.get<juce::TextEditor> ("presetName").setText ("Brume");
    w.get<juce::TextEditor> ("presetArtist").setText ("oka");
    w.get<juce::TextEditor> ("presetName").onTextChange();
    toggle ("mark:KEYS");
    w.get<juce::TextEditor> ("presetDescription").setText ("Soft fog");
    w.click ("confirmSave");
    CHECK (w.isVisible ("preset:Brume"));   // the filter is off again
    const auto saved = Preset::fromJson (w.temporary.presets.getChildFile ("User/oka/Brume.nebula").loadFileAsString());
    REQUIRE (saved.has_value());
    CHECK (saved->tags == juce::StringArray { "KEYS" });
    CHECK (saved->description == "Soft fog");

    // Saving it again starts from what it has.
    w.click ("save");
    CHECK (w.get<juce::TextEditor> ("presetDescription").getText() == "Soft fog");
    CHECK (w.get<juce::Button> ("mark:KEYS").getToggleState());
    w.click ("preset:Init");   // leaves the form
    CHECK_FALSE (w.browser().isSaving());
    CHECK (w.processor.preset().isInit());
}

TEST_CASE ("Factory comes first, from Space to Extremes")
{
    const TemporaryFolder temporary;
    const PresetLibrary library { temporary.presets };
    juce::StringArray groups;
    for (const auto& preset : library.presets())
        if (preset.isFactory())
            groups.addIfNotAlreadyThere (preset.group);
    CHECK (groups.joinIntoString (" ") == "Space Motion Rhythm Traces Extremes");
}

TEST_CASE ("no preset stores CLEAN LOW or changes it, and a project keeps it")
{
    NebulaProcessor p;
    p.parameter (nebula::id::cleanLowOn).setValueNotifyingHost (1.0f);
    auto& hz = p.parameter (nebula::id::cleanLow);
    hz.setValueNotifyingHost (hz.convertTo0to1 (90.0f));
    auto saved = p.capturePreset ("Mine", "Me");
    CHECK_FALSE (saved.values.contains ("cleanLowOn"));
    CHECK_FALSE (saved.values.contains ("cleanLow"));
    // Not even one that names it.
    saved.values.set ("cleanLowOn", false);
    saved.values.set ("cleanLow", 300.0);
    p.loadPreset (saved);
    CHECK (p.settings().cleanLowHz == doctest::Approx (90.0f));
    p.parameter (nebula::id::cleanLowOn).setValueNotifyingHost (0.0f);
    CHECK_FALSE (p.differsFrom (saved));
    p.parameter (nebula::id::cleanLowOn).setValueNotifyingHost (1.0f);

    juce::MemoryBlock data;
    p.getStateInformation (data);
    NebulaProcessor again;
    again.setStateInformation (data.getData(), static_cast<int> (data.getSize()));
    CHECK (again.settings().cleanLowHz == doctest::Approx (90.0f));
}

TEST_CASE ("a random sound names real settings with values they accept, and leaves level, key and time alone")
{
    NebulaProcessor p;
    set (p, nebula::id::mix, "73");
    set (p, nebula::id::inLevel, "-4");
    set (p, nebula::id::outLevel, "2");
    set (p, nebula::id::pitch, "5");
    set (p, nebula::id::monoLow, "90");
    set (p, nebula::id::recastScale, "MINOR");
    set (p, nebula::id::recastKey, "A");
    set (p, nebula::id::recastRetune, "200");
    p.parameter (nebula::id::sync).setValueNotifyingHost (1.0f);
    p.parameter (nebula::id::cleanLowOn).setValueNotifyingHost (1.0f);
    p.parameter (nebula::id::freeze).setValueNotifyingHost (1.0f);
    p.parameter (nebula::id::bypass).setValueNotifyingHost (1.0f);
    std::set<juce::String> known;
    for (auto* each : p.getParameters())
        known.insert (dynamic_cast<juce::RangedAudioParameter*> (each)->getParameterID());
    for (int seed = 0; seed < 300; ++seed)
    {
        CAPTURE (seed);
        juce::Random random { static_cast<juce::int64> (static_cast<juce::uint64> (seed + 1) * 0x5deece66d1234567u) };
        const auto sound = nebula::randomSound (p.capturePreset ({}, {}), p.locks, random);
        p.loadPreset (sound);
        for (const auto& value : sound.values)
        {
            const auto id = value.name.toString();
            CAPTURE (id.toStdString());
            REQUIRE (known.count (id) == 1);
            const auto now = nebula::presetValue (p.parameter ({ id, 1 }));
            if (now.isDouble())
                CHECK (std::abs (static_cast<double> (value.value) - static_cast<double> (now)) <= 0.51 * p.parameter ({ id, 1 }).getNormalisableRange().interval + 0.001);
            else
                CHECK (value.value.toString() == now.toString());
        }
        CHECK (p.lfoAmounts().count (0) > 0);
        CHECK (shown (p, nebula::id::mix) == "73");
        CHECK (shown (p, nebula::id::inLevel) == "-4.0");
        CHECK (shown (p, nebula::id::outLevel) == "2.0");
        CHECK (shown (p, nebula::id::pitch) == "+5");
        CHECK (shown (p, nebula::id::monoLow) == "90");
        CHECK (shown (p, nebula::id::recastScale) == "MINOR");
        CHECK (shown (p, nebula::id::recastKey) == "A");
        CHECK (shown (p, nebula::id::recastRetune).getIntValue() == 200);
        for (const auto& id : { nebula::id::sync, nebula::id::cleanLowOn, nebula::id::freeze, nebula::id::bypass })
            CHECK (p.parameter (id).getValue() == 1.0f);
    }
}

TEST_CASE ("a random sound leaves alone what is locked, and what it needs to be heard")
{
    NebulaProcessor p;
    const auto sizeTarget = nebula::ModTarget::size, glowTarget = nebula::ModTarget::glow;
    set (p, nebula::id::size, "333");
    set (p, nebula::id::sizeNote, "1/2");
    set (p, nebula::id::algorithm, "Halo");
    set (p, nebula::id::haloGlow, "91");
    p.parameter (nebula::id::combOn).setValueNotifyingHost (1.0f);
    set (p, nebula::id::combFreq, "777");
    p.parameter (nebula::id::sinkOn).setValueNotifyingHost (0.0f);
    set (p, nebula::id::lfo (2, "Rate"), "3.21");
    p.setLfoAmount (1, sizeTarget, 0.42f);
    p.setLfoAmount (0, glowTarget, 0.17f);
    p.locks.toggle ({ "size", "haloGlow", "combFreq", "sinkDepth", "mix" });
    p.locks.set (p.locks.all());   // as from a project: MIX cannot be locked
    CHECK_FALSE (p.locks.has ("mix"));
    const auto start = p.capturePreset ({}, {});
    std::set<juce::String> densities, diffuses, rings;
    for (int seed = 0; seed < 100; ++seed)
    {
        CAPTURE (seed);
        juce::Random random { static_cast<juce::int64> (static_cast<juce::uint64> (seed + 1) * 0x5deece66d1234567u) };
        p.loadPreset (nebula::randomSound (p.capturePreset ({}, {}), p.locks, random));
        for (const char* id : { "size", "sizeNote", "algorithm", "haloGlow", "combOn", "combFreq", "sinkOn", "sinkDepth", "lfo2Rate" })
        {
            CAPTURE (id);
            CHECK (nebula::presetValue (p.parameter ({ id, 1 })).toString() == start.values[id].toString());
        }
        CHECK (p.lfoAmounts().get (1, sizeTarget).value_or (0.0f) == doctest::Approx (0.42f));
        CHECK_FALSE (p.lfoAmounts().get (0, sizeTarget).has_value());
        CHECK (p.lfoAmounts().get (0, glowTarget).value_or (0.0f) == doctest::Approx (0.17f));
        densities.insert (shown (p, nebula::id::density));
        diffuses.insert (shown (p, nebula::id::haloDiffuse));
        rings.insert (shown (p, nebula::id::combRing));
    }
    CHECK (densities.size() > 20);
    CHECK (diffuses.size() > 20);
    CHECK (rings.size() > 20);

    // Everything locked: only TEXTURE, which has no panel, still moves.
    for (const char* title : { "GRAIN ENGINE", "POSITION", "SPATIAL", "ALGORITHM", "MODULATION", "SPECTRAL" })
        if (! p.locks.hasAll (nebula::Locks::ofPanel (title)))
            p.locks.toggle (nebula::Locks::ofPanel (title));
    p.locks.toggle ({ "recastAmount", "recastNotes", "recastBright" });
    p.locks.toggle ({ "combFreq", "combRing", "combAmount" });
    p.locks.toggle ({ "sinkDepth", "sinkTail" });
    const auto before = p.capturePreset ({}, {});
    for (int i = 0; i < 30; ++i)
        p.loadPreset (nebula::randomSound (p.capturePreset ({}, {}), p.locks, juce::Random::getSystemRandom()));
    for (const auto& value : before.values)
        if (value.name.toString() != "texture")
        {
            CAPTURE (value.name.toString().toStdString());
            CHECK (nebula::presetValue (p.parameter ({ value.name.toString(), 1 })).toString() == value.value.toString());
        }
    CHECK (p.lfoAmounts().isCloseTo (*before.connections));

    // Locks go with the project, and no preset changes them.
    juce::MemoryBlock data;
    p.getStateInformation (data);
    NebulaProcessor again;
    again.setStateInformation (data.getData(), static_cast<int> (data.getSize()));
    CHECK (again.locks.all() == p.locks.all());
    again.loadPreset (nebula::initPreset());
    CHECK (again.locks.all() == p.locks.all());
}

TEST_CASE ("whatever is locked, a random sound keeps it, with the LFOs that move it")
{
    NebulaProcessor p;
    juce::Random random { 0x5deece66d1234567 };
    const auto& all = nebula::Locks::everything();
    for (int round = 0; round < 300; ++round)
    {
        CAPTURE (round);
        for (auto* parameter : p.getParameters())
            parameter->setValueNotifyingHost (random.nextFloat());
        for (int lfo = 0; lfo < nebula::numLfos; ++lfo)
            for (std::size_t t = 1; t < nebula::numModTargets; ++t)
                p.setLfoAmount (lfo, static_cast<nebula::ModTarget> (t), random.nextInt (4) == 0 ? std::optional { random.nextFloat() } : std::nullopt);
        p.locks.clear();
        juce::StringArray some;
        for (int left = random.nextInt (12); left > 0; --left)
            some.addIfNotAlreadyThere (all[random.nextInt (all.size())]);
        p.locks.set (some);
        const auto before = p.capturePreset ({}, {});
        const auto keepsMovement = p.locks.has (nebula::Locks::movement);
        p.loadPreset (nebula::randomSound (before, p.locks, random));
        const auto after = p.capturePreset ({}, {});
        for (const auto& value : before.values)
        {
            const auto id = value.name.toString();
            CAPTURE (id.toStdString());
            const auto setting = id.endsWith ("Note") ? id.dropLastCharacters (4) : id;
            const bool isShape = id.startsWith ("lfo") && ! nebula::Locks::canLock (setting);
            if (p.locks.has (setting) || (keepsMovement && isShape))
                CHECK (after.values[value.name].toString() == value.value.toString());
        }
        for (int lfo = 0; lfo < nebula::numLfos; ++lfo)
            for (std::size_t t = 1; t < nebula::numModTargets; ++t)
                if (const auto target = static_cast<nebula::ModTarget> (t); keepsMovement || p.locks.has (nebula::parameterOf (target)))
                    CHECK (after.connections->get (lfo, target) == before.connections->get (lfo, target));
    }
}

TEST_CASE ("no lock stays on unseen, and the host learns of each click")
{
    struct Listener final : juce::AudioProcessorListener
    {
        void audioProcessorParameterChanged (juce::AudioProcessor*, int, float) override {}
        void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails& d) override { count += d.nonParameterStateChanged ? 1 : 0; }
        int count = 0;
    } listener;
    NebulaProcessor p;
    p.addListener (&listener);
    p.locks.toggle ({ "size" });
    CHECK (listener.count == 1);
    p.locks.clear();
    CHECK (listener.count == 2);
    p.removeListener (&listener);

    p.locks.toggle (nebula::Locks::ofPanel ("MODULATION"));
    for (const char* id : { "lfo1Rate", "lfo1Depth", "lfo2Rate" })
        p.locks.toggle ({ id });
    CHECK (p.locks.has (nebula::Locks::movement));   // a name of the panel is still violet
    p.locks.toggle ({ "lfo2Depth" });
    CHECK (p.locks.isEmpty());

    p.locks.toggle (nebula::Locks::ofPanel ("ALGORITHM"));
    p.locks.toggle ({ "driftReach" });
    p.locks.toggle ({ "driftRate" });
    CHECK (p.locks.has ("algorithm"));
    p.locks.toggle ({ "driftWander" });
    CHECK (p.locks.isEmpty());

    // One that was locked alone stays when another algorithm's is freed.
    p.locks.toggle ({ "haloGlow" });
    p.locks.toggle ({ "tideFlow" });
    p.locks.toggle ({ "tideFlow" });
    CHECK (p.locks.has ("haloGlow"));
}

TEST_CASE ("a click on the name of a setting or of a panel locks it")
{
    using nebula::ui::NameLock;
    PresetWindow w;
    CHECK (PresetWindow::search (w.editor, "lock:mix") == nullptr);
    CHECK (PresetWindow::search (w.editor, "lock:pitch") == nullptr);
    CHECK (PresetWindow::search (w.editor, "lock:monoLow") == nullptr);
    for (const auto& id : nebula::Locks::everything())   // every other knob has one
        if (dynamic_cast<nebula::ui::Knob*> (PresetWindow::search (w.editor, id)) != nullptr)
            CHECK (PresetWindow::search (w.editor, "lock:" + id) != nullptr);
    auto& size = w.get<NameLock> ("lock:size");
    auto& knob = w.get<nebula::ui::Knob> ("size");
    CHECK (size.getHelpText() == "Click to lock");
    // The name takes the click, and the ring still belongs to the knob.
    CHECK (knob.getComponentAt (size.getBounds().getCentre()) == &size);
    CHECK (knob.getComponentAt (knob.getWidth() / 2, 60) == &knob);
    w.click ("lock:size");
    CHECK (size.isLocked());
    CHECK (size.getHelpText() == "Locked, click to unlock");
    set (w.processor, nebula::id::size, "333");
    auto& die = w.get<nebula::ui::DieButton> ("random");
    w.editor.showLocks();
    CHECK (die.getHelpText() == "A new sound, except what is locked");
    for (int i = 0; i < 5; ++i)
    {
        die.clicked();
        die.advance (nebula::ui::DieButton::throwSeconds);
        CHECK (shown (w.processor, nebula::id::size) == "333");
    }

    // A title adds what is not locked yet, then frees it all.
    w.click ("lock:GRAIN ENGINE");
    CHECK (w.get<NameLock> ("lock:GRAIN ENGINE").isLocked());
    CHECK (w.processor.locks.has ("jitter"));
    CHECK (w.processor.locks.has ("size"));
    w.click ("lock:GRAIN ENGINE");
    CHECK (w.processor.locks.isEmpty());
    w.editor.showLocks();
    CHECK (die.getHelpText() == "A new sound on every throw");
}

TEST_CASE ("RANDOM throws its die, then draws a sound, and the left arrow takes back each throw")
{
    PresetWindow w;
    w.click ("presets");
    CHECK (PresetWindow::search (w.editor, "preset:Random") == nullptr);
    w.click ("preset:Three Moons");
    w.click ("presets");
    set (w.processor, nebula::id::size, "333");
    const auto values = [&]
    {
        std::vector<float> all;
        for (auto* parameter : w.processor.getParameters())
            all.push_back (parameter->getValue());
        return all;
    };
    const auto isAt = [&] (const std::vector<float>& wanted)
    {
        const auto now = values();
        for (std::size_t i = 0; i < now.size(); ++i)
            if (std::abs (now[i] - wanted[i]) > 0.0005f)
                return false;
        return true;
    };
    const auto start = values();
    auto& die = w.get<nebula::ui::DieButton> ("random");
    const auto throwDie = [&]
    {
        const int before = die.face();
        die.clicked();
        CHECK (die.face() != before);
        const auto sound = values();
        die.advance (0.5f * nebula::ui::DieButton::throwSeconds);
        CHECK (isAt (sound));   // not before the die has settled
        die.advance (nebula::ui::DieButton::throwSeconds);
        CHECK (die.face() != before);
    };
    throwDie();
    const auto first = values();
    CHECK_FALSE (isAt (start));
    CHECK (w.processor.preset().name == "Random");
    throwDie();
    CHECK_FALSE (isAt (first));
    w.click ("previous preset");
    CHECK (isAt (first));
    w.click ("previous preset");
    CHECK (isAt (start));
    CHECK (w.processor.preset().name == "Three Moons");
    CHECK (w.processor.differsFrom (w.processor.preset()));   // its SIZE was moved before the draw

    // A second click during a throw gives the first sound at once, and then its own.
    die.clicked();
    die.clicked();
    CHECK_FALSE (isAt (start));
    die.advance (nebula::ui::DieButton::throwSeconds);
    w.click ("previous preset");
    w.click ("previous preset");
    CHECK (isAt (start));

    // After another preset, the arrow steps through the presets as usual.
    throwDie();
    w.click ("presets");
    w.click ("preset:Three Moons");
    w.click ("previous preset");
    CHECK (w.processor.preset().name != "Random");
    CHECK (w.processor.preset().name != "Three Moons");
}

// Set NEBULA_SNAPSHOTS to a folder to look at the presets.
static void saveSnapshot (juce::Component& c, const juce::String& name)
{
    const auto image = c.createComponentSnapshot (c.getLocalBounds());
    REQUIRE (image.isValid());
    if (const auto folder = juce::SystemStats::getEnvironmentVariable ("NEBULA_SNAPSHOTS", {}); folder.isNotEmpty())
    {
        juce::FileOutputStream out { juce::File { folder }.getChildFile (name + ".png") };
        out.setPosition (0);
        juce::PNGImageFormat {}.writeImageToStream (image, out);
    }
}

TEST_CASE ("ARTIST holds what comes with Nebula, by artist, and never what is saved")
{
    const TemporaryFolder temporary;
    const auto shipped = [] (const char* name, const char* artist, const char* group = "") { return Preset { .name = name, .artist = artist, .group = group, .values = {}, .file = {} }; };
    PresetLibrary library { temporary.presets, { shipped ("Dust", "Zoe"), shipped ("Tar", "Ana"), shipped ("Fog", "Zoe"), shipped ("Plain", "", "Space") } };
    NebulaProcessor p;
    nebula::ui::PresetBrowser browser { p, library };
    const auto has = [&] (const char* name) { return PresetWindow::search (browser, "preset:" + juce::String { name }) != nullptr; };
    const auto click = [&] (const char* id)
    {
        auto* button = dynamic_cast<juce::Button*> (PresetWindow::search (browser, id));
        REQUIRE_MESSAGE (button != nullptr, id);
        button->onClick();
        browser.handleUpdateNowIfNeeded();
    };
    const auto type = [&] (const char* id, const char* text)
    {
        auto* field = dynamic_cast<juce::TextEditor*> (PresetWindow::search (browser, id));
        REQUIRE (field != nullptr);
        field->setText (text, false);
        field->onTextChange();
    };

    browser.setSize (nebula::ui::designWidth, nebula::ui::designHeight);
    browser.open (false);
    CHECK (has ("Plain"));
    CHECK (has ("Ana"));
    CHECK (has ("Zoe"));
    CHECK_FALSE (has ("Dust"));
    click ("preset:Zoe");
    CHECK (has ("Dust"));
    CHECK (has ("Fog"));
    CHECK_FALSE (has ("Tar"));
    click ("preset:Dust");
    CHECK (p.preset().isArtist());
    saveSnapshot (browser, "presets-artist");

    // Saved under the same name and artist, it goes beside the artist's own, which stays as it was.
    browser.open (true);
    auto* name = dynamic_cast<juce::TextEditor*> (PresetWindow::search (browser, "presetName"));
    REQUIRE (name != nullptr);
    CHECK (name->getText().isEmpty());
    type ("presetName", "Dust");
    type ("presetArtist", "Zoe");
    CHECK (dynamic_cast<juce::Button*> (PresetWindow::search (browser, "confirmSave"))->getButtonText() == "SAVE");
    saveSnapshot (browser, "presets-form");
    click ("confirmSave");
    CHECK (p.preset().own);
    CHECK (has ("Dust"));
    CHECK_FALSE (has ("Fog"));   // USER is open
    saveSnapshot (browser, "presets-user");
    click ("preset:Zoe");
    CHECK (has ("Dust"));
    CHECK (has ("Fog"));

    // Someone new to the plugin saves: no artist appears.
    browser.open (true);
    type ("presetName", "Mine");
    type ("presetArtist", "Me");
    click ("confirmSave");
    CHECK (has ("Mine"));
    CHECK (has ("Dust"));
    CHECK_FALSE (has ("Me"));

    juce::StringArray order;
    for (const auto& preset : browser.steps())
        order.add (preset.name + "/" + preset.artist);
    CHECK (order.joinIntoString (" ") == "Init/ Plain/ Dust/Zoe Mine/Me Tar/Ana Dust/Zoe Fog/Zoe");
}
