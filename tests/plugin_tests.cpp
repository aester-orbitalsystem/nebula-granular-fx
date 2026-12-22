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

// Where each grain starts, with a constant input and grains that do not overlap.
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
            if (v != 0.0f && last == 0.0f) found.add (juce::String (pos + i - 1));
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
