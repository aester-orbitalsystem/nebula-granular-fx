#pragma once

#include "GrainEngine.h"
#include "Parameters.h"
#include "Presets.h"
#include "UpdateCheck.h"
#include "ui/NebulaOpening.h"

#include <juce_audio_processors/juce_audio_processors.h>

class NebulaProcessor final : public juce::AudioProcessor
{
public:
    NebulaProcessor();

    void prepareToPlay (double sampleRate, int maximumBlockSize) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) override;
    void processBlockBypassed (juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override;

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& data) override;
    void setStateInformation (const void* data, int size) override;

    // For the window.
    juce::RangedAudioParameter& parameter (const juce::ParameterID&) const;
    nebula::EngineParams settings() const { return parameters.read(); }

    // What the LFOs move. Not parameters, so the host cannot automate them and its list stays short.
    nebula::LfoAmounts lfoAmounts() const;
    void setLfoAmount (int lfo, nebula::ModTarget, std::optional<float> amount);   // nothing removes it
    void lfoAmountsChanged();   // tells the host that the project changed; once per gesture

    double hostTempo() const { return tempo; }        // 0 until the host reports one
    nebula::VisualFeed& visualFeed() { return feed; }

    // The preset loaded or saved last. Its name is empty if there is none. The project stores it, so the window
    // can still name it and tell whether it was changed since.
    nebula::Preset preset() const;
    void loadPreset (const nebula::Preset&);
    nebula::Preset capturePreset (const juce::String& name, const juce::String& artist) const;
    void setPreset (const nebula::Preset&);   // without changing the sound
    bool differsFrom (const nebula::Preset&) const;

    nebula::ui::NebulaOpening nebulaOpening;
    std::atomic<int> windowWidth { 0 };               // saved with the project; 0 = never opened
    std::atomic<int> nebulaMode { 0 };                // a NebulaMode, saved too
    std::atomic<int> fxPanel { 0 };                   // the one that is open in FX beside SPECTRAL, saved too
    juce::SharedResourcePointer<nebula::UpdateCheck> updates;   // here, so that closing the window never waits for it

private:
    void updateTail();
    void keepInput (const juce::AudioBuffer<float>&);
    void resume();
    template <typename Visit> void visitPresetParameters (Visit&&) const;

    juce::AudioProcessorValueTreeState state;
    nebula::SharedLfoAmounts connections;
    nebula::ParameterReader parameters { state, connections };
    nebula::VisualFeed feed;
    nebula::GrainEngine engine;
    juce::AudioBuffer<float> latest;   // the end of the input, as long as the latency, for when the host switches Nebula off
    int nextLatest = 0;
    bool switchedOff = false;
    std::atomic<float> tailSeconds { 1.0f };
    std::atomic<double> tempo { 0.0 };
    juce::CriticalSection presetLock;   // hosts may save and restore on any thread, never the audio thread
    nebula::Preset currentPreset;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NebulaProcessor)
};
