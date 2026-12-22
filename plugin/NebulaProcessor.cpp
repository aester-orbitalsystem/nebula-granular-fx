#include "NebulaProcessor.h"

#include "NebulaEditor.h"

namespace
{
constexpr int stateVersion = 1;
const juce::Identifier versionProperty { "version" };
const juce::Identifier windowWidthProperty { "windowWidth" };
const juce::Identifier nebulaModeProperty { "nebulaMode" };

// Every value is optional, because hosts differ. The engine keeps its last tempo for a zero.
nebula::Transport readTransport (juce::AudioPlayHead* playHead)
{
    nebula::Transport t { .bpm = 0.0 };
    const auto position = playHead != nullptr ? playHead->getPosition() : juce::Optional<juce::AudioPlayHead::PositionInfo> {};
    if (! position.hasValue())
        return t;
    t.bpm = position->getBpm().orFallback (0.0);
    if (const auto signature = position->getTimeSignature(); signature.hasValue() && signature->denominator > 0)
        t.quartersPerBar = 4.0 * signature->numerator / signature->denominator;
    if (const auto quarters = position->getPpqPosition(); quarters.hasValue())
    {
        t.playing = position->getIsPlaying();
        t.position = *quarters;
    }
    t.barStart = position->getPpqPositionOfLastBarStart().orFallback (0.0);
    if (const auto loop = position->getLoopPoints(); loop.hasValue())
    {
        t.looping = position->getIsLooping();
        t.loopStart = loop->ppqStart;
        t.loopEnd = loop->ppqEnd;
    }
    return t;
}
}

NebulaProcessor::NebulaProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo())
                          .withOutput ("Output", juce::AudioChannelSet::stereo())),
      state (*this, nullptr, "Nebula", nebula::createParameterLayout())
{
    engine.setVisualFeed (&feed);
}

juce::RangedAudioParameter& NebulaProcessor::parameter (const juce::ParameterID& id) const
{
    auto* found = state.getParameter (id.getParamID());
    jassert (found != nullptr);
    return *found;
}

void NebulaProcessor::prepareToPlay (double sampleRate, int)
{
    engine.setParams (parameters.read());
    engine.prepare ({ .sampleRate = sampleRate });
    updateTail();
}

void NebulaProcessor::updateTail()
{
    // The extra half second covers texture spread and the transposer.
    tailSeconds = (engine.effectivePositionMs() + engine.effectiveReachMs() + engine.effectiveSizeMs()) / 1000.0f + 0.5f;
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
    const auto transport = readTransport (getPlayHead());
    tempo = transport.bpm;
    engine.setTransport (transport);
    engine.setParams (parameters.read());
    updateTail();
    engine.process (audio.getArrayOfReadPointers(), getMainBusNumInputChannels(),
                    audio.getArrayOfWritePointers(), getMainBusNumOutputChannels(), audio.getNumSamples());
}

juce::AudioProcessorEditor* NebulaProcessor::createEditor()
{
    return new nebula::ui::NebulaEditor (*this);
}

double NebulaProcessor::getTailLengthSeconds() const
{
    return parameters.read().freeze ? std::numeric_limits<double>::infinity() : tailSeconds.load();
}

void NebulaProcessor::getStateInformation (juce::MemoryBlock& data)
{
    auto tree = state.copyState();
    tree.setProperty (versionProperty, stateVersion, nullptr);
    tree.setProperty (windowWidthProperty, windowWidth.load(), nullptr);
    tree.setProperty (nebulaModeProperty, nebulaMode.load(), nullptr);
    if (const auto xml = tree.createXml())
        copyXmlToBinary (*xml, data);
}

void NebulaProcessor::setStateInformation (const void* data, int size)
{
    if (const auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (state.state.getType()))
        {
            windowWidth = xml->getIntAttribute (windowWidthProperty, windowWidth);
            nebulaMode = juce::jlimit (0, 2, xml->getIntAttribute (nebulaModeProperty, nebulaMode));
            state.replaceState (juce::ValueTree::fromXml (*xml));
        }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new NebulaProcessor();
}
