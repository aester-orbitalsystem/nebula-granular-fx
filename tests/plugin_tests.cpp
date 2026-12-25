#include "About.h"
#include "NebulaProcessor.h"

#define DOCTEST_CONFIG_IMPLEMENT
#include <doctest.h>

int main (int argc, char** argv)
{
    const juce::ScopedJuceInitialiser_GUI juce;
    return doctest::Context (argc, argv).run();
}

namespace
{
struct Host final : juce::AudioPlayHead
{
    juce::Optional<PositionInfo> getPosition() const override { return position; }
    juce::Optional<PositionInfo> position;
};

void set (NebulaProcessor& p, const juce::String& id, const juce::String& text)
{
    for (auto* parameter : p.getParameters())
        if (auto* named = dynamic_cast<juce::AudioProcessorParameterWithID*> (parameter); named != nullptr && named->paramID == id)
        {
            named->setValueNotifyingHost (named->getValueForText (text));
            CHECK (named->getCurrentValueAsText() == text);
            return;
        }
    FAIL ("no parameter called " << id.toStdString());
}

// Where each grain starts for the host, which makes up for the latency, with a constant input and grains that do not overlap.
juce::String starts (NebulaProcessor& p, Host& host, double bpm, double from)
{
    constexpr int block = 512;
    p.setPlayHead (&host);
    p.setPlayConfigDetails (2, 2, 48000, block);
    p.prepareToPlay (48000, block);
    juce::StringArray found;
    float last = 0.0f;
    juce::MidiBuffer midi;
    for (int pos = 0; pos < 144000; pos += block)
    {
        if (bpm > 0)
        {
            juce::AudioPlayHead::PositionInfo info;
            info.setBpm (bpm);
            info.setTimeSignature (juce::AudioPlayHead::TimeSignature { 3, 4 });
            info.setPpqPosition (from + pos * bpm / 60.0 / 48000.0);
            info.setIsPlaying (true);
            host.position = info;
        }
        juce::AudioBuffer<float> audio (2, block);
        for (int c = 0; c < 2; ++c)
            juce::FloatVectorOperations::fill (audio.getWritePointer (c), 0.5f, block);
        p.processBlock (audio, midi);
        for (int i = 0; i < block; ++i)
        {
            const float v = audio.getSample (0, i);
            if (v != 0.0f && last == 0.0f) found.add (juce::String (pos + i - 1 - p.getLatencySamples()));
            last = v;
        }
    }
    return found.joinIntoString (" ");
}

void makeSynced (NebulaProcessor& p, const juce::String& density)
{
    set (p, "sync", "On");
    set (p, "sizeNote", "1/64");
    set (p, "densityNote", density);
    set (p, "positionNote", "0");
    set (p, "texture", "0");
    set (p, "mix", "100");
}
}

TEST_CASE ("the plugin follows the host's tempo, position and time signature")
{
    NebulaProcessor p;
    Host host;
    makeSynced (p, "1/4");
    CHECK (starts (p, host, 100, 2.5).toStdString() == "14400 43200 72000 100800 129600");
    NebulaProcessor bars;
    makeSynced (bars, "1 BAR");
    CHECK (starts (bars, host, 180, 1.0).toStdString() == "32000 80000 128000");
}

TEST_CASE ("the plugin runs at 120 BPM when the host reports nothing")
{
    NebulaProcessor p;
    Host host;
    makeSynced (p, "1/2");
    CHECK (starts (p, host, 0, 0).toStdString() == "0 48000 96000 144000");
}

TEST_CASE ("an LFO moves the grain rate in time with the host")
{
    NebulaProcessor p;
    Host host;
    makeSynced (p, "1/4");
    set (p, "lfo2Target", "Density");
    set (p, "lfo2Shape", "Square");
    set (p, "lfo2RateNote", "1 BAR");
    set (p, "lfo2Depth", "50");
    // 3/4 at 180 BPM: 1/8 for the first half of each bar, then 1/2, counted from the start of the song.
    CHECK (starts (p, host, 180, 0).toStdString() == "0 8000 16000 32000 48000 56000 64000 96000 104000 112000 128000 144000");
}

TEST_CASE ("SYNC settings are saved, and a project from before SYNC opens in FREE")
{
    NebulaProcessor a, b;
    makeSynced (a, "1/8T");
    set (a, "lfo1Target", "Mix");
    set (a, "lfo1Shape", "Ramp down");
    set (a, "lfo1Depth", "-35");
    juce::MemoryBlock data;
    a.getStateInformation (data);
    b.setStateInformation (data.getData(), static_cast<int> (data.getSize()));
    for (int i = 0; i < a.getParameters().size(); ++i)
        CHECK (a.getParameters()[i]->getCurrentValueAsText() == b.getParameters()[i]->getCurrentValueAsText());

    auto old = juce::AudioProcessor::getXmlFromBinary (data.getData(), static_cast<int> (data.getSize()));
    REQUIRE (old != nullptr);
    for (const char* id : { "sync", "sizeNote", "densityNote", "positionNote" })
    {
        auto* child = old->getChildByAttribute ("id", id);
        REQUIRE (child != nullptr);
        old->removeChildElement (child, true);
    }
    juce::MemoryBlock oldData;
    juce::AudioProcessor::copyXmlToBinary (*old, oldData);
    NebulaProcessor c;
    c.setStateInformation (oldData.getData(), static_cast<int> (oldData.getSize()));
    for (auto* parameter : c.getParameters())
        if (auto* named = dynamic_cast<juce::AudioProcessorParameterWithID*> (parameter); named != nullptr && named->paramID == "sync")
            CHECK (named->getCurrentValueAsText() == "Off");
}

TEST_CASE ("a project from before FX opens with every effect off, and the old parameters keep their numbers")
{
    NebulaProcessor a, b;
    const juce::StringArray fx { "siftOn", "siftAmount", "siftTilt", "siftSize", "smearOn", "smearAmount", "smearLength", "smearLengthNote", "combOn", "combFreq",
                                 "combRing", "combRingNote", "combAmount", "sinkOn", "sinkCycle", "sinkDepth", "sinkTail", "sinkTailNote",
                                 "recastOn", "recastMatter", "recastAmount", "recastNotes", "recastBright", "auroraOn", "auroraWidth", "auroraRate" };
    const auto& all = a.getParameters();
    // Every new parameter goes after the older ones: first FX, then the bank of the LFOs, then CLEAN LOW, then BYPASS, then the scale of RECAST.
    auto added = fx;
    for (const char* id : { "lfo1Bank", "lfo1Lean", "lfo1Smooth", "lfo1Wild", "lfo2Bank", "lfo2Lean", "lfo2Smooth", "lfo2Wild", "cleanLowOn", "cleanLow" })
        added.add (id);
    added.add ("bypass");
    for (const char* id : { "recastScale", "recastKey", "recastRetune" })
        added.add (id);
    REQUIRE (all.size() > added.size());
    for (int i = 0; i < added.size(); ++i)
        CHECK (dynamic_cast<juce::AudioProcessorParameterWithID*> (all[all.size() - added.size() + i])->paramID == added[i]);

    for (const char* id : { "siftOn", "smearOn", "combOn", "sinkOn", "recastOn", "auroraOn" })
        set (b, id, "On");
    set (b, "sinkCycle", "32 BARS");
    juce::MemoryBlock data;
    a.getStateInformation (data);
    auto old = juce::AudioProcessor::getXmlFromBinary (data.getData(), static_cast<int> (data.getSize()));
    for (const auto& id : fx)
        old->removeChildElement (old->getChildByAttribute ("id", id), true);
    juce::AudioProcessor::copyXmlToBinary (*old, data);
    b.setStateInformation (data.getData(), static_cast<int> (data.getSize()));
    for (int i = 0; i < all.size(); ++i)
        CHECK (all[i]->getCurrentValueAsText() == b.getParameters()[i]->getCurrentValueAsText());
}

TEST_CASE ("SQUARE is in the menu of RECAST, and the matters before it keep the places that hosts have stored")
{
    NebulaProcessor p;
    for (auto* parameter : p.getParameters())
        if (auto* matter = dynamic_cast<juce::AudioParameterChoice*> (parameter); matter != nullptr && matter->paramID == "recastMatter")
        {
            CHECK (matter->choices == juce::StringArray { "SINE", "ORGAN", "SAW", "SQUARE" });
            CHECK (matter->getAllValueStrings() == matter->choices);
            CHECK (matter->getCurrentChoiceName() == "SAW");
            CHECK (juce::exactlyEqual (static_cast<juce::AudioProcessorParameter*> (matter)->getDefaultValue(), 1.0f));
            for (const auto& [place, name] : { std::pair { 0.0f, "SINE" }, { 0.5f, "ORGAN" }, { 1.0f, "SAW" }, { 0.75f, "SQUARE" } })
            {
                CAPTURE (name);
                matter->setValueNotifyingHost (place);
                CHECK (matter->getCurrentChoiceName() == name);
                CHECK (juce::exactlyEqual (static_cast<juce::AudioProcessorParameter*> (matter)->getValue(), place));
                CHECK (matter->getCurrentValueAsText() == name);
            }
            juce::MemoryBlock data;
            p.getStateInformation (data);
            NebulaProcessor other;
            other.setStateInformation (data.getData(), static_cast<int> (data.getSize()));
            CHECK (other.getParameters()[matter->getParameterIndex()]->getCurrentValueAsText() == "SQUARE");
            return;
        }
    FAIL ("no MATTER");
}

TEST_CASE ("the FREEZE menu makes the plugin repeat the last bar")
{
    const auto firstOutput = [] (const char* mode)
    {
        NebulaProcessor p;
        set (p, "mix", "100");
        set (p, "texture", "0");
        set (p, "position", "0");
        set (p, "freezeMode", mode);
        p.setPlayConfigDetails (2, 2, 48000, 480);
        p.prepareToPlay (48000, 480);
        juce::MidiBuffer midi;
        // One burst in a bar of two seconds, then FREEZE one second later.
        double late = 0.0;
        for (int block = 0; block < 500; ++block)
        {
            if (block == 250)
                set (p, "freeze", "On");
            juce::AudioBuffer<float> audio (2, 480);
            audio.clear();
            if (block >= 150 && block < 160)
                for (int c = 0; c < 2; ++c)
                    juce::FloatVectorOperations::fill (audio.getWritePointer (c), 0.5f, 480);
            p.processBlock (audio, midi);
            if (block >= 300)
                late += static_cast<double> (audio.getMagnitude (0, 480));
        }
        return late;
    };
    CHECK (firstOutput ("Hold") < 1.0e-3);
    CHECK (firstOutput ("Loop bar") > 0.5);
}

TEST_CASE ("START and LENGTH decide when FREEZE begins and what it repeats")
{
    // The level over eight seconds of a loop. The only sound is a burst of 40 ms, and a bar lasts 2 seconds.
    const auto loopedLevel = [] (const char* start, const char* length, int pressed, int burst)
    {
        NebulaProcessor p;
        for (auto [id, value] : { std::pair { "mix", "100" }, { "texture", "0" }, { "position", "0" }, { "freezeMode", "Loop bar" },
                                  { "freezeStart", start }, { "freezeLength", length } })
            set (p, id, value);
        p.setPlayConfigDetails (2, 2, 48000, 480);
        p.prepareToPlay (48000, 480);
        juce::MidiBuffer midi;
        double sum = 0.0;
        for (int block = 0; block < 1850; ++block)
        {
            if (block == pressed)
                set (p, "freeze", "On");
            juce::AudioBuffer<float> audio (2, 480);
            audio.clear();
            if (block >= burst && block < burst + 4)
                for (int c = 0; c < 2; ++c)
                    juce::FloatVectorOperations::fill (audio.getWritePointer (c), 0.5f, 480);
            p.processBlock (audio, midi);
            if (block >= 1050)
                sum += static_cast<double> (audio.getMagnitude (0, 480));
        }
        return sum;
    };
    // Pressed at 8.04 seconds. What comes just before the line is in the loop, what comes just after is not.
    for (auto [start, line] : { std::pair { "Free", 804 }, { "1/16", 813 }, { "1/8", 825 }, { "1/4", 850 }, { "1/2", 900 }, { "1 BAR", 1000 } })
    {
        CAPTURE (start);
        CHECK (loopedLevel (start, "1/4", 804, line - 7) > 1.0);
        CHECK (loopedLevel (start, "1/4", 804, line + 3) < 1.0e-3);
    }
    const double once = loopedLevel ("1 BAR", "4 BARS", 804, 980);
    CHECK (once > 0.5);
    for (auto [length, times] : { std::pair { "1/4", 16 }, { "1/2", 8 }, { "1 BAR", 4 }, { "2 BARS", 2 } })
    {
        CAPTURE (length);
        CHECK (loopedLevel ("1 BAR", length, 804, 980) == doctest::Approx (times * once).epsilon (0.1));
    }
}

TEST_CASE ("the opening belongs to one loading of the plugin, not to its windows or projects")
{
    NebulaProcessor first, second;
    CHECK_FALSE (first.nebulaOpening.seen);
    CHECK (first.nebulaOpening.form != second.nebulaOpening.form);

    first.nebulaOpening.seen = true;
    const auto form = first.nebulaOpening.form;
    for (int i = 0; i < 2; ++i)
        delete first.createEditor();
    juce::MemoryBlock project;
    first.getStateInformation (project);
    first.setStateInformation (project.getData(), static_cast<int> (project.getSize()));
    CHECK (first.nebulaOpening.seen);
    CHECK (first.nebulaOpening.form == form);

    second.setStateInformation (project.getData(), static_cast<int> (project.getSize()));
    CHECK_FALSE (second.nebulaOpening.seen);
}

TEST_CASE ("the plugin knows its version, and what to put in a report")
{
    CHECK (nebula::pluginVersion().matchesWildcard ("?*.?*.?*", false));
    NebulaProcessor p;
    CHECK (nebula::setupOf (p, {}).audio == "Not running");
    CHECK (nebula::setupOf (p, {}).graphics == "Unavailable");
    p.setPlayConfigDetails (2, 2, 44100, 512);
    CHECK (nebula::setupOf (p, {}).audio == "44.1 kHz, 512 samples");
    p.setPlayConfigDetails (2, 2, 48000, 480);
    // Drivers add how the card is plugged in.
    const auto setup = nebula::setupOf (p, "GeForce RTX 3060/PCIe/SSE2");
    CHECK (setup.audio == "48 kHz, 480 samples");
    CHECK (setup.graphics == "GeForce RTX 3060");
    CHECK (setup.daw.isNotEmpty());
    CHECK (setup.system.isNotEmpty());

    const auto details = nebula::detailsOf (setup, 60);
    CHECK (details.startsWith ("Nebula " + nebula::pluginVersion() + "\n"));
    for (const auto& line : { "DAW: " + setup.daw, "System: " + setup.system, "Graphics: " + setup.graphics + ", 60 frames/s", "Audio: " + setup.audio })
        CHECK_MESSAGE (details.contains (line), line.toStdString());
    // Nothing that says who it is.
    CHECK_FALSE (details.containsChar (0x40));
    CHECK_FALSE (details.contains (juce::File::getSpecialLocation (juce::File::userHomeDirectory).getFullPathName() + "/"));
    CHECK_FALSE (details.contains (juce::SystemStats::getComputerName()));
}

TEST_CASE ("the two buttons open different pages, with the setup after the # where no web server sees it")
{
    const juce::String site = "https://aester-orbitalsystem.github.io/nebula-feedback/#";
    const auto problem = nebula::problemForm ({ .daw = "FL Studio 25.1 & more", .system = "Windows 11", .graphics = "Card #1", .audio = "48 kHz, 480 samples" }).toString (true);
    REQUIRE (problem.startsWith (site));
    CHECK (problem.indexOfChar ('#') == problem.lastIndexOfChar ('#'));

    // What the page does: it takes off one layer, cuts at each &, and takes off the other layer.
    const auto parts = juce::StringArray::fromTokens (juce::URL::removeEscapeChars (problem.substring (site.length())), "&", "");
    REQUIRE (parts.size() == 6);
    CHECK (parts[0] == "problem");
    const auto part = [&] (int i) { return juce::URL::removeEscapeChars (parts[i]); };
    CHECK (part (1) == "version=" + nebula::pluginVersion());
    CHECK (part (2) == "daw=FL Studio 25.1 & more");
    CHECK (part (3) == "system=Windows 11");
    CHECK (part (4) == "graphics=Card #1");
    CHECK (part (5) == "audio=48 kHz, 480 samples");

    const auto idea = nebula::ideaForm().toString (true);
    CHECK (juce::URL::removeEscapeChars (juce::URL::removeEscapeChars (idea)) == site + "idea&version=" + nebula::pluginVersion());
}

TEST_CASE ("the plugin tells the host how late it is")
{
    NebulaProcessor plugin;
    plugin.prepareToPlay (48000.0, 512);
    CHECK (plugin.getLatencySamples() == 144);   // 3 ms, for the limiters
}

TEST_CASE ("PITCH tells the host its delay, and gives it back once the song has stopped")
{
    NebulaProcessor saved;
    set (saved, "pitch", "+7");
    saved.prepareToPlay (48000.0, 512);
    const int late = saved.getLatencySamples();
    CHECK (late > 48 * 200);
    CHECK (late < 48 * 300);

    Host host;
    NebulaProcessor p;
    p.setPlayHead (&host);
    p.setPlayConfigDetails (2, 2, 48000, 512);
    p.prepareToPlay (48000.0, 512);
    juce::AudioBuffer<float> audio (2, 512);
    juce::MidiBuffer midi;
    const auto play = [&] (bool song, double seconds)
    {
        juce::AudioPlayHead::PositionInfo info;
        info.setBpm (120.0);
        info.setPpqPosition (0.0);
        info.setIsPlaying (song);
        host.position = info;
        for (int i = 0; i < static_cast<int> (seconds * 48000.0 / 512.0); ++i)
        {
            audio.clear();
            p.processBlock (audio, midi);
        }
        return p.getLatencySamples();
    };
    CHECK (play (true, 0.5) == 144);
    set (p, "pitch", "-3");
    CHECK (play (true, 0.5) == late);
    set (p, "pitch", "0");
    CHECK (play (true, 4.0) == late);   // a host stumbles when the delay changes while it plays
    CHECK (play (false, 0.5) == 144);
}

TEST_CASE ("a plugin switched off in the host stays in time with the other tracks")
{
    for (const auto& [channels, pitch] : { std::pair { 1, "0" }, std::pair { 2, "0" }, std::pair { 2, "+7" } })
    {
        CAPTURE (channels);
        CAPTURE (pitch);
        NebulaProcessor p;
        set (p, "pitch", pitch);
        set (p, "mix", "0");   // on or off, only the dry sound leaves
        p.setPlayConfigDetails (channels, 2, 48000, 64);
        p.prepareToPlay (48000, 64);
        const int late = p.getLatencySamples();
        const auto in = [] (int at) { return at < 0 ? 0.0f : 0.5f * std::sin (0.05f * static_cast<float> (at)); };
        juce::MidiBuffer midi;
        float worst = 0.0f;
        for (int pos = 0; pos < 48000; pos += 64)
        {
            juce::AudioBuffer<float> audio (2, 64);
            audio.clear();
            for (int c = 0; c < channels; ++c)
                for (int i = 0; i < 64; ++i)
                    audio.setSample (c, i, in (pos + i));
            if ((pos / 6400) % 2 == 0)
                p.processBlock (audio, midi);
            else
                p.processBlockBypassed (audio, midi);
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < 64; ++i)
                    worst = std::max (worst, std::abs (audio.getSample (c, i) - in (pos + i - late)));
        }
        CHECK (worst < 1.0e-4f);
    }
}

TEST_CASE ("BYPASS lets the dry sound through as late as before, and comes and goes without a click")
{
    for (int channels : { 1, 2 })
        for (int block : { 64, 1500 })   // longer than what it fades at once
        {
            CAPTURE (channels);
            CAPTURE (block);
            NebulaProcessor p;
            set (p, "mix", "100");
            set (p, "pitch", channels == 1 ? "0" : "+7");
            set (p, "outLevel", "-inf");   // on, it is silent. IN and OUT do not count while it is bypassed.
            p.setPlayConfigDetails (channels, 2, 48000, block);
            p.prepareToPlay (48000, block);
            const int late = p.getLatencySamples();
            const auto in = [] (int at) { return at < 0 ? 0.0f : 0.5f * std::sin (0.05f * static_cast<float> (at)); };
            juce::MidiBuffer midi;
            float worst = 0.0f, loudest = 0.0f, step = 0.0f, last = 0.0f;
            for (int pos = 0; pos < 48000; pos += block)
            {
                const bool on = pos >= 12000 && pos < 36000;
                p.getBypassParameter()->setValueNotifyingHost (on ? 1.0f : 0.0f);
                juce::AudioBuffer<float> audio (2, block);
                audio.clear();
                for (int c = 0; c < channels; ++c)
                    for (int i = 0; i < block; ++i)
                        audio.setSample (c, i, in (pos + i));
                p.processBlock (audio, midi);
                for (int i = 0; i < block; ++i)
                {
                    const float now = audio.getSample (1, i);
                    step = std::max (step, std::abs (now - std::exchange (last, now)));
                    if (pos >= 12000 + block + 960 && on)
                        worst = std::max (worst, std::abs (now - in (pos + i - late)));
                    if (pos < 12000 || pos >= 36000 + block + 960)
                        loudest = std::max (loudest, std::abs (now));
                }
            }
            CHECK (worst == 0.0f);
            CHECK (loudest < 1.0e-6f);
            CHECK (step < 0.03f);   // the sine itself makes steps of 0.025
        }
}

TEST_CASE ("BYPASS is saved in the project, and not in presets")
{
    NebulaProcessor from;
    from.getBypassParameter()->setValueNotifyingHost (1.0f);
    juce::MemoryBlock project;
    from.getStateInformation (project);
    NebulaProcessor to;
    to.setStateInformation (project.getData(), static_cast<int> (project.getSize()));
    CHECK (to.isBypassed());
    CHECK_FALSE (to.differsFrom (to.preset()));
    to.loadPreset (nebula::initPreset());
    CHECK (to.isBypassed());
    CHECK_FALSE (to.capturePreset ("a", "b").values.contains ("bypass"));
}

// A project can come from a stranger, or from a disk that lost part of it.
TEST_CASE ("a damaged or hostile project neither crashes nor breaks the sound")
{
    NebulaProcessor from;
    juce::MemoryBlock good;
    from.getStateInformation (good);
    const auto xml = juce::AudioProcessor::getXmlFromBinary (good.getData(), static_cast<int> (good.getSize()));
    REQUIRE (xml != nullptr);
    const auto soundsAfter = [] (const juce::MemoryBlock& project)
    {
        NebulaProcessor p;
        p.setPlayConfigDetails (2, 2, 48000.0, 512);
        p.prepareToPlay (48000.0, 512);
        p.setStateInformation (project.getData(), static_cast<int> (project.getSize()));
        const std::unique_ptr<juce::AudioProcessorEditor> editor { p.createEditor() };
        CHECK (editor->getWidth() < 10000);
        for (auto* parameter : p.getParameters())
        {
            CHECK (parameter->getValue() >= 0.0f);
            CHECK (parameter->getValue() <= 1.0f);
        }
        juce::AudioBuffer<float> buffer { 2, 512 };
        juce::MidiBuffer midi;
        juce::Random random { 1 };
        bool isFinite = true;
        for (int block = 0; block < 40; ++block)
        {
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < 512; ++i)
                    buffer.setSample (c, i, random.nextFloat() - 0.5f);
            p.processBlock (buffer, midi);
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < 512; ++i)
                    isFinite = isFinite && std::abs (buffer.getSample (c, i)) <= 4.0f;
        }
        CHECK (isFinite);
    };

    for (const auto* value : { "nan", "inf", "-inf", "1e300", "-1e300", "-1", "2147483647", "", "text" })
    {
        CAPTURE (juce::String { value }.toStdString());
        juce::XmlElement hostile { *xml };
        for (auto* e : hostile.getChildIterator())
            e->setAttribute ("value", value);
        for (const auto* name : { "windowWidth", "nebulaMode", "fxPanel", "connections", "preset" })
            hostile.setAttribute (name, value);
        juce::MemoryBlock project;
        juce::AudioProcessor::copyXmlToBinary (hostile, project);
        soundsAfter (project);
    }
    juce::Random random { 5 };
    for (int i = 0; i < 40; ++i)
    {
        CAPTURE (i);
        auto broken = good;
        for (int n = 0; n < 8; ++n)
            broken[static_cast<std::size_t> (random.nextInt (static_cast<int> (broken.getSize())))] = static_cast<char> (random.nextInt (256));
        if (i % 4 == 0)
            broken.setSize (static_cast<std::size_t> (random.nextInt (static_cast<int> (broken.getSize()))));
        soundsAfter (broken);
    }
}
