#pragma once

#include "GrainEngine.h"
#include "Parameters.h"

#include <juce_audio_processors/juce_audio_processors.h>

class NebulaProcessor final : public juce::AudioProcessor
{
public:
    NebulaProcessor();

    void prepareToPlay (double sampleRate, int maximumBlockSize) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) override;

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
    double hostTempo() const { return tempo; }        // 0 until the host reports one
    nebula::VisualFeed& visualFeed() { return feed; }
    std::atomic<int> windowWidth { 0 };               // saved with the project; 0 = never opened
    std::atomic<int> nebulaMode { 0 };                // a NebulaMode, saved too

private:
    void updateTail();

    juce::AudioProcessorValueTreeState state;
    nebula::ParameterReader parameters { state };
    nebula::VisualFeed feed;
    nebula::GrainEngine engine;
    std::atomic<float> tailSeconds { 1.0f };
    std::atomic<double> tempo { 0.0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NebulaProcessor)
};
