#pragma once

#include "GrainEngine.h"
#include "Locks.h"
#include "Parameters.h"
#include "Presets.h"
#include "UpdateCheck.h"
#include "ui/NebulaOpening.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace nebula { class Interlude; }

class NebulaProcessor final : public juce::AudioProcessor
{
public:
    NebulaProcessor();
    ~NebulaProcessor() override;

    void prepareToPlay (double sampleRate, int maximumBlockSize) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) override;
    void processBlockBypassed (juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) override;

    // BYPASS in the window and the host's own switch are one parameter. The host then calls processBlock all the time, and
    // Nebula goes on working unheard, so it comes back as if it had never been away.
    juce::AudioProcessorParameter* getBypassParameter() const override;
    bool isBypassed() const { return parameter (nebula::id::bypass).getValue() >= 0.5f; }
    void panic();   // from the window: ends all sound at once and lets go of FREEZE. No other setting changes.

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

    // The preset loaded or saved last. A new instance has Init. Its name is empty in projects from before Init that had
    // none. The project stores it, so the window
    // can still name it and tell whether it was changed since.
    nebula::Preset preset() const;
    void loadPreset (const nebula::Preset&);
    nebula::Preset capturePreset (const juce::String& name, const juce::String& artist) const;
    void setPreset (const nebula::Preset&);   // without changing the sound
    bool differsFrom (const nebula::Preset&) const;

    // An interlude plays on top of the sound, see Interlude.h. Message thread.
    nebula::Interlude& beginInterlude();
    void endInterlude();   // fades it out if it still sounds, which takes a few hundredths of a second

    nebula::Locks locks;                              // what RANDOM leaves alone, saved with the project
    nebula::ui::NebulaOpening nebulaOpening;
    std::atomic<int> windowWidth { 0 };               // saved with the project; 0 = never opened
    std::atomic<int> nebulaMode { 0 };                // a NebulaMode, saved too
    std::atomic<int> fxPanel { 0 };                   // the one that is open in FX beside SPECTRAL, saved too
    juce::SharedResourcePointer<nebula::UpdateCheck> updates;   // here, so that closing the window never waits for it

private:
    void processOwn (juce::AudioBuffer<float>&);
    void updateLatency();
    void updateTail();
    void keepInput (const juce::AudioBuffer<float>&);
    void swapWithLatest (juce::AudioBuffer<float>& late, const juce::AudioBuffer<float>& input);
    void processAndFade (juce::AudioBuffer<float>&);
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
    juce::AudioBuffer<float> dry;     // for BYPASS, a part of a block at a time
    juce::LinearSmoothedValue<float> bypassed { 0.0f };
    std::atomic<bool> panicWanted { false };
    std::atomic<float> tailSeconds { 1.0f };
    std::atomic<double> tempo { 0.0 };
    juce::CriticalSection presetLock;   // hosts may save and restore on any thread, never the audio thread
    nebula::Preset currentPreset = nebula::initPreset();

    juce::SpinLock interludeLock;   // the audio thread only tries it
    std::unique_ptr<nebula::Interlude> interlude;
    std::atomic<bool> playsInterlude { false };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NebulaProcessor)
};
