#include "NebulaProcessor.h"

#include "NebulaEditor.h"

namespace
{
constexpr int stateVersion = 1;
const juce::Identifier versionProperty { "version" };
const juce::Identifier windowWidthProperty { "windowWidth" };
const juce::Identifier nebulaModeProperty { "nebulaMode" };
const juce::Identifier presetProperty { "preset" };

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
    setLatencySamples (engine.latency());
    latest.setSize (2, engine.latency());
    latest.clear();
    nextLatest = 0;
    switchedOff = false;
    updateTail();
}

void NebulaProcessor::updateTail()
{
    tailSeconds = static_cast<float> (engine.tailSeconds());
}

bool NebulaProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto mono = juce::AudioChannelSet::mono();
    const auto stereo = juce::AudioChannelSet::stereo();
    const auto in = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();
    return (in == mono || in == stereo) && (out == stereo || out == in);
}

void NebulaProcessor::keepInput (const juce::AudioBuffer<float>& audio)
{
    const int inputs = getMainBusNumInputChannels();
    for (int i = 0; i < audio.getNumSamples(); ++i)
    {
        for (int c = 0; c < 2; ++c)
            latest.setSample (c, nextLatest, audio.getSample (std::min (c, inputs - 1), i));
        nextLatest = nextLatest + 1 == latest.getNumSamples() ? 0 : nextLatest + 1;
    }
}

void NebulaProcessor::resume()
{
    for (int c = 0; c < 2; ++c)   // the oldest first
    {
        auto* samples = latest.getWritePointer (c);
        std::rotate (samples, samples + nextLatest, samples + latest.getNumSamples());
    }
    nextLatest = 0;
    engine.resume (latest.getReadPointer (0), latest.getReadPointer (1));
    switchedOff = false;
}

// The host goes on making up for the latency, so the sound has to leave as late as when Nebula is on.
void NebulaProcessor::processBlockBypassed (juce::AudioBuffer<float>& audio, juce::MidiBuffer&)
{
    switchedOff = true;
    const int inputs = getMainBusNumInputChannels(), outputs = getMainBusNumOutputChannels();
    for (int i = 0; i < audio.getNumSamples(); ++i)
    {
        const float in[] { audio.getSample (0, i), audio.getSample (inputs - 1, i) };
        for (int c = 0; c < outputs; ++c)
            audio.setSample (c, i, latest.getSample (c, nextLatest));
        for (int c = 0; c < 2; ++c)
            latest.setSample (c, nextLatest, in[c]);
        nextLatest = nextLatest + 1 == latest.getNumSamples() ? 0 : nextLatest + 1;
    }
}

void NebulaProcessor::processBlock (juce::AudioBuffer<float>& audio, juce::MidiBuffer&)
{
    const juce::ScopedNoDenormals noDenormals;
    const auto transport = readTransport (getPlayHead());
    tempo = transport.bpm;
    engine.setTransport (transport);
    engine.setParams (parameters.read());
    updateTail();
    if (switchedOff)
        resume();
    keepInput (audio);
    engine.process (audio.getArrayOfReadPointers(), getMainBusNumInputChannels(),
                    audio.getArrayOfWritePointers(), getMainBusNumOutputChannels(), audio.getNumSamples());
}

template <typename Visit>
void NebulaProcessor::visitPresetParameters (Visit&& visit) const
{
    for (auto* p : getParameters())
        if (auto* parameter = dynamic_cast<juce::RangedAudioParameter*> (p); parameter != nullptr && nebula::belongsToPresets (*parameter))
            visit (*parameter);
}

nebula::Preset NebulaProcessor::preset() const
{
    const juce::ScopedLock lock { presetLock };
    return currentPreset;
}

void NebulaProcessor::setPreset (const nebula::Preset& p)
{
    {
        const juce::ScopedLock lock { presetLock };
        currentPreset = p;
    }
    updateHostDisplay (ChangeDetails {}.withNonParameterStateChanged (true));
}

void NebulaProcessor::loadPreset (const nebula::Preset& p)
{
    visitPresetParameters ([&] (juce::RangedAudioParameter& parameter)
    {
        const float place = nebula::placeInPreset (parameter, p);
        if (juce::approximatelyEqual (parameter.getValue(), place))
            return;
        parameter.beginChangeGesture();
        parameter.setValueNotifyingHost (place);
        parameter.endChangeGesture();
    });
    setPreset (p);
}

nebula::Preset NebulaProcessor::capturePreset (const juce::String& name, const juce::String& artist) const
{
    nebula::Preset p;
    p.name = name;
    p.artist = artist;
    visitPresetParameters ([&] (juce::RangedAudioParameter& parameter) { p.values.set (parameter.getParameterID(), nebula::presetValue (parameter)); });
    return p;
}

bool NebulaProcessor::differsFrom (const nebula::Preset& p) const
{
    bool differs = false;
    visitPresetParameters ([&] (juce::RangedAudioParameter& parameter)
    {
        differs = differs || std::abs (parameter.getValue() - nebula::placeInPreset (parameter, p)) > 0.0005f;
    });
    return differs;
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
    const auto current = preset();
    tree.setProperty (presetProperty, current.name.isEmpty() ? juce::String {} : current.toJson(), nullptr);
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
            {
                auto restored = nebula::Preset::fromJson (xml->getStringAttribute (presetProperty)).value_or (nebula::Preset {});
                const juce::ScopedLock lock { presetLock };
                currentPreset = std::move (restored);
            }
            state.replaceState (juce::ValueTree::fromXml (*xml));
        }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new NebulaProcessor();
}
