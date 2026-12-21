#include "NebulaProcessor.h"

namespace
{
constexpr int stateVersion = 1;
const juce::Identifier versionProperty { "version" };
}

NebulaProcessor::NebulaProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo())
                          .withOutput ("Output", juce::AudioChannelSet::stereo())),
      state (*this, nullptr, "Nebula", nebula::createParameterLayout())
{
}

void NebulaProcessor::prepareToPlay (double sampleRate, int)
{
    engine.setParams (parameters.read());
    engine.prepare ({ .sampleRate = sampleRate });
}

bool NebulaProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto mono = juce::AudioChannelSet::mono();
    const auto stereo = juce::AudioChannelSet::stereo();
    const auto in = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();
    return (in == mono || in == stereo) && (out == stereo || out == in);
}

void NebulaProcessor::processBlock (juce::AudioBuffer<float>& audio, juce::MidiBuffer&)
{
    const juce::ScopedNoDenormals noDenormals;
    engine.setParams (parameters.read());
    engine.process (audio.getArrayOfReadPointers(), getMainBusNumInputChannels(),
                    audio.getArrayOfWritePointers(), getMainBusNumOutputChannels(), audio.getNumSamples());
}

juce::AudioProcessorEditor* NebulaProcessor::createEditor()
{
    // Plain controls for testing the sound. The MAIN and ADV views replace this.
    return new juce::GenericAudioProcessorEditor (*this);
}

double NebulaProcessor::getTailLengthSeconds() const
{
    const auto p = parameters.read();
    if (p.freeze)
        return std::numeric_limits<double>::infinity();
    return (p.positionMs + p.sizeMs) / 1000.0 + 0.5; // texture spread and transposer delay
}

void NebulaProcessor::getStateInformation (juce::MemoryBlock& data)
{
    auto tree = state.copyState();
    tree.setProperty (versionProperty, stateVersion, nullptr);
    if (const auto xml = tree.createXml())
        copyXmlToBinary (*xml, data);
}

void NebulaProcessor::setStateInformation (const void* data, int size)
{
    if (const auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (state.state.getType()))
            state.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new NebulaProcessor();
}
