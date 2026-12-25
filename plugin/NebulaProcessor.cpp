#include "NebulaProcessor.h"

#include "Interlude.h"
#include "NebulaEditor.h"

namespace
{
constexpr int stateVersion = 1;
constexpr double bypassSeconds = 0.02;
const juce::Identifier versionProperty { "version" };
const juce::Identifier windowWidthProperty { "windowWidth" };
const juce::Identifier nebulaModeProperty { "nebulaMode" };
const juce::Identifier fxPanelProperty { "fxPanel" };
const juce::Identifier locksProperty { "locks" };
const juce::Identifier presetProperty { "preset" };
const juce::Identifier presetIsArtistProperty { "presetIsArtist" };   // it came with Nebula, and is not one the person saved
const juce::Identifier connectionsProperty { "connections" };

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
    locks.onChange = [this] { updateHostDisplay (ChangeDetails {}.withNonParameterStateChanged (true)); };
    // The parameter's own default is 50 %, which projects and presets of alpha 1 count on when they leave it out.
    for (int number = 1; number <= nebula::numLfos; ++number)
        parameter (nebula::id::lfo (number, "Depth")).setValueNotifyingHost (1.0f);
}

NebulaProcessor::~NebulaProcessor() = default;

nebula::Interlude& NebulaProcessor::beginInterlude()
{
    endInterlude();
    auto made = std::make_unique<nebula::Interlude> (getSampleRate() > 0.0 ? getSampleRate() : 48000.0);
    auto& result = *made;
    const juce::SpinLock::ScopedLockType lock { interludeLock };
    interlude = std::move (made);
    playsInterlude = true;
    return result;
}

void NebulaProcessor::endInterlude()
{
    if (interlude == nullptr)
        return;
    interlude->letGo (0.01f);
    for (int i = 0; i < 12 && ! interlude->hasEnded() && interlude->now() > -nebula::Interlude::lead; ++i)
        juce::Thread::sleep (5);
    std::unique_ptr<nebula::Interlude> old;
    {
        const juce::SpinLock::ScopedLockType lock { interludeLock };
        old = std::move (interlude);
        playsInterlude = false;
    }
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
    latest.setSize (2, engine.mostLatency());
    latest.clear();
    nextLatest = 0;
    switchedOff = false;
    dry.setSize (2, 512);
    bypassed.reset (sampleRate, bypassSeconds);
    bypassed.setCurrentAndTargetValue (isBypassed() ? 1.0f : 0.0f);
    updateTail();
}

// PITCH needs time, and only while it is in use. JUCE passes the news on from the message thread.
void NebulaProcessor::updateLatency()
{
    if (engine.latency() != getLatencySamples())
        setLatencySamples (engine.latency());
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
    swapWithLatest (audio, audio);
}

// Keeps the input, and hands out what came in latency samples before. Both may be the same memory.
void NebulaProcessor::swapWithLatest (juce::AudioBuffer<float>& late, const juce::AudioBuffer<float>& input)
{
    const int inputs = getMainBusNumInputChannels(), outputs = getMainBusNumOutputChannels();
    const int size = latest.getNumSamples(), later = size - engine.latency();
    for (int i = 0; i < input.getNumSamples(); ++i)
    {
        const float in[] { input.getSample (0, i), input.getSample (inputs - 1, i) };
        const int due = nextLatest + later >= size ? nextLatest + later - size : nextLatest + later;
        for (int c = 0; c < outputs; ++c)
            late.setSample (c, i, latest.getSample (c, due));
        for (int c = 0; c < 2; ++c)
            latest.setSample (c, nextLatest, in[c]);
        nextLatest = nextLatest + 1 == latest.getNumSamples() ? 0 : nextLatest + 1;
    }
}

void NebulaProcessor::processAndFade (juce::AudioBuffer<float>& audio)
{
    const int outputs = getMainBusNumOutputChannels();
    for (int from = 0; from < audio.getNumSamples();)
    {
        const int n = juce::jmin (dry.getNumSamples(), audio.getNumSamples() - from);
        juce::AudioBuffer<float> part { audio.getArrayOfWritePointers(), audio.getNumChannels(), from, n };
        swapWithLatest (dry, part);
        engine.process (part.getArrayOfReadPointers(), getMainBusNumInputChannels(), part.getArrayOfWritePointers(), outputs, n);
        for (int i = 0; i < n; ++i)
        {
            const float amount = bypassed.getNextValue();
            for (int c = 0; c < outputs; ++c)
                part.setSample (c, i, amount >= 1.0f ? dry.getSample (c, i) : part.getSample (c, i) + amount * (dry.getSample (c, i) - part.getSample (c, i)));
        }
        from += n;
    }
}

juce::AudioProcessorParameter* NebulaProcessor::getBypassParameter() const { return &parameter (nebula::id::bypass); }

void NebulaProcessor::panic()
{
    if (auto& freeze = parameter (nebula::id::freeze); freeze.getValue() > 0.0f)
    {
        freeze.beginChangeGesture();
        freeze.setValueNotifyingHost (0.0f);
        freeze.endChangeGesture();
    }
    panicWanted = true;   // last, so that the audio thread then finds FREEZE off
}

void NebulaProcessor::processBlock (juce::AudioBuffer<float>& audio, juce::MidiBuffer&)
{
    const juce::ScopedNoDenormals noDenormals;
    processOwn (audio);
    if (! playsInterlude || isNonRealtime())   // never in an export
        return;
    if (const juce::SpinLock::ScopedTryLockType lock { interludeLock }; lock.isLocked() && interlude != nullptr)
        interlude->add (audio, getMainBusNumOutputChannels(), getSampleRate());
}

void NebulaProcessor::processOwn (juce::AudioBuffer<float>& audio)
{
    const auto transport = readTransport (getPlayHead());
    tempo = transport.bpm;
    engine.setTransport (transport);
    const bool panics = panicWanted.exchange (false);
    engine.setParams (parameters.read());
    if (panics)
        engine.panic();
    updateTail();
    if (switchedOff)
        resume();
    bypassed.setTargetValue (isBypassed() ? 1.0f : 0.0f);
    if (bypassed.isSmoothing() || bypassed.getTargetValue() > 0.0f)
    {
        processAndFade (audio);
        return updateLatency();
    }
    keepInput (audio);
    engine.process (audio.getArrayOfReadPointers(), getMainBusNumInputChannels(),
                    audio.getArrayOfWritePointers(), getMainBusNumOutputChannels(), audio.getNumSamples());
    updateLatency();
}

template <typename Visit>
void NebulaProcessor::visitPresetParameters (Visit&& visit) const
{
    for (auto* p : getParameters())
        if (auto* parameter = dynamic_cast<juce::RangedAudioParameter*> (p); parameter != nullptr && nebula::belongsToPresets (*parameter))
            visit (*parameter);
}

nebula::LfoAmounts NebulaProcessor::lfoAmounts() const
{
    const auto old = [this] (int number) {
        const auto& p = parameter (nebula::id::lfo (number, "Target"));
        return nebula::targetOf (p.convertFrom0to1 (p.getValue()));
    };
    return nebula::withOldTargets (connections.read(), { old (1), old (2) });
}

void NebulaProcessor::setLfoAmount (int lfo, nebula::ModTarget target, std::optional<float> amount)
{
    if (amount.has_value())
        connections.set (lfo, target, amount);   // first, because it then stands for the old parameter
    if (auto& old = parameter (nebula::id::lfo (lfo + 1, "Target")); nebula::targetOf (old.convertFrom0to1 (old.getValue())) == target)
    {
        old.beginChangeGesture();
        old.setValueNotifyingHost (0.0f);
        old.endChangeGesture();
    }
    if (! amount.has_value())
        connections.set (lfo, target, {});
}

void NebulaProcessor::lfoAmountsChanged() { updateHostDisplay (ChangeDetails {}.withNonParameterStateChanged (true)); }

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
    connections.write (p.connections.value_or (nebula::LfoAmounts {}));
    setPreset (p);
}

nebula::Preset NebulaProcessor::capturePreset (const juce::String& name, const juce::String& artist) const
{
    nebula::Preset p;
    p.name = name;
    p.artist = artist;
    p.own = true;
    visitPresetParameters ([&] (juce::RangedAudioParameter& parameter) { p.values.set (parameter.getParameterID(), nebula::presetValue (parameter)); });
    p.connections = connections.read();
    return p;
}

bool NebulaProcessor::differsFrom (const nebula::Preset& p) const
{
    const auto moved = lfoAmounts();
    bool differs = ! moved.isCloseTo (nebula::movedInPreset (p, parameter (nebula::id::lfo (1, "Target")), parameter (nebula::id::lfo (2, "Target"))));
    visitPresetParameters ([&] (juce::RangedAudioParameter& parameter)
    {
        // What the LFOs move is compared above, and the DEPTH of one that moves nothing makes no difference.
        for (int lfo = 0; lfo < nebula::numLfos; ++lfo)
            if (const auto id = parameter.getParameterID(); id == nebula::id::lfo (lfo + 1, "Target").getParamID() || (moved.count (lfo) == 0 && id == nebula::id::lfo (lfo + 1, "Depth").getParamID()))
                return;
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
    return parameters.read().freeze || playsInterlude ? std::numeric_limits<double>::infinity() : tailSeconds.load();
}

void NebulaProcessor::getStateInformation (juce::MemoryBlock& data)
{
    auto tree = state.copyState();
    tree.setProperty (versionProperty, stateVersion, nullptr);
    tree.setProperty (windowWidthProperty, windowWidth.load(), nullptr);
    tree.setProperty (nebulaModeProperty, nebulaMode.load(), nullptr);
    tree.setProperty (fxPanelProperty, fxPanel.load(), nullptr);
    tree.setProperty (locksProperty, locks.all().joinIntoString (" "), nullptr);
    tree.setProperty (connectionsProperty, juce::JSON::toString (connections.read().toVar(), true), nullptr);
    const auto current = preset();
    tree.setProperty (presetIsArtistProperty, current.isArtist(), nullptr);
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
            fxPanel = xml->getIntAttribute (fxPanelProperty, fxPanel);
            locks.set (juce::StringArray::fromTokens (xml->getStringAttribute (locksProperty), false));
            {
                auto restored = nebula::Preset::fromJson (xml->getStringAttribute (presetProperty)).value_or (nebula::Preset {});
                // Until 0.1.0-alpha.3, every preset with an artist was a saved one.
                restored.own = restored.artist.isNotEmpty() && ! xml->getBoolAttribute (presetIsArtistProperty);
                const juce::ScopedLock lock { presetLock };
                currentPreset = std::move (restored);
            }
            // What is not a number, in a damaged project, starts at its default like what is missing.
            auto stored = juce::ValueTree::fromXml (*xml);
            for (int i = stored.getNumChildren(); --i >= 0;)
                if (! std::isfinite (static_cast<float> (stored.getChild (i)["value"])))
                    stored.removeChild (i, nullptr);
            nebula::keepOldDefaults (stored);
            state.replaceState (stored);
            connections.write (nebula::LfoAmounts::fromVar (juce::JSON::parse (xml->getStringAttribute (connectionsProperty))));
            // Projects from before Init have no preset until one is loaded.
            if (preset().name.isEmpty() && ! differsFrom (nebula::initPreset()))
            {
                const juce::ScopedLock lock { presetLock };
                currentPreset = nebula::initPreset();
            }
        }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new NebulaProcessor();
}
