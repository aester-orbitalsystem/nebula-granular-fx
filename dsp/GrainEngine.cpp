#include "GrainEngine.h"

#include <algorithm>
#include <cmath>

namespace nebula
{

namespace
{
constexpr double textureSpreadSeconds = 0.3;
// Frozen grains that all start at the same place sound like a buzz at the grain rate.
constexpr double freezeSpreadSeconds = 0.08;
// SYNC starts fewer grains than asked, still on the grid, before it goes over this overlap.
constexpr double mostSyncedOverlap = 64.0;
constexpr double mixRampSeconds = 0.02;
// Grains that DRIFT places this far apart no longer add up like copies. Bass takes longer and noise less,
// so this is a middle value, chosen on recordings of guitars and ambient sound.
constexpr double unrelatedSeconds = 0.004;
// DRIFT moves into the past more slowly than time passes, so the reading as a whole still goes forwards.
// With REVERSE it may go backwards, up to normal speed.
constexpr double fastestDrift = 0.9;
constexpr double fastestReverseDrift = 2.0;

float limit (float value, float low, float high, float fallback)
{
    return std::isfinite (value) ? std::clamp (value, low, high) : fallback;
}

// Grains reading the same moment add up in level; unrelated grains add up in power.
float gainForOverlap (float overlap, float texture, bool frozen, double spreadSeconds = 0.0)
{
    const float apart = static_cast<float> (spreadSeconds / unrelatedSeconds);
    const float related = frozen ? 0.0f : std::max (0.0f, 1.0f - 4.0f * texture - apart);
    const float sumOfRelated = 0.5f * overlap;                  // mean of a Hann window
    const float sumOfUnrelated = std::sqrt (0.375f * overlap);  // mean square of a Hann window
    return 1.0f / std::max (1.0f, sumOfUnrelated + related * (sumOfRelated - sumOfUnrelated));
}
}

void GrainEngine::prepare (const EngineConfig& newConfig)
{
    config = newConfig;
    clock.prepare (config.sampleRate);
    recorder.prepare (static_cast<std::size_t> (std::ceil (config.bufferSeconds * config.sampleRate)));
    grains.assign (static_cast<std::size_t> (std::max (1, config.maxGrains)), Grain {});
    transpose.prepare (config.sampleRate, maxSegment);
    limiter.prepare (config.sampleRate);
    mix.prepare (std::max (1, static_cast<int> (mixRampSeconds * config.sampleRate)));
    setParams (params);
    reset();
}

void GrainEngine::reset()
{
    recorder.reset();
    std::fill (grains.begin(), grains.end(), Grain {});
    scheduler.reset();
    clock.reset();
    for (auto& phase : phases)
        phase.reset();
    driftPhase.reset();
    turn = 0;
    modulation = {};
    untilModulation = 0;
    updateTiming();
    clock.restart();
    random.seed (config.seed);
    transpose.reset();
    limiter.reset();
    mix.jumpToTarget();
    started = 0;
}

void GrainEngine::setParams (const EngineParams& p)
{
    const EngineParams defaults;
    params.sizeMs = limit (p.sizeMs, 5.0f, 4000.0f, defaults.sizeMs);
    params.density = limit (p.density, 0.1f, 256.0f, defaults.density);
    params.positionMs = limit (p.positionMs, 0.0f, 120000.0f, defaults.positionMs);
    params.pitchSemitones = limit (p.pitchSemitones, -24.0f, 24.0f, defaults.pitchSemitones);
    params.texture = limit (p.texture, 0.0f, 1.0f, defaults.texture);
    params.mix = limit (p.mix, 0.0f, 1.0f, defaults.mix);
    params.freeze = p.freeze;
    params.sizeNote = p.sizeNote;
    params.densityNote = p.densityNote;
    params.positionNote = p.positionNote;
    params.algorithm = p.algorithm;
    params.drift = p.drift;
    params.drift.reachMs = limit (p.drift.reachMs, 0.0f, 120000.0f, defaults.drift.reachMs);
    params.drift.rateHz = limit (p.drift.rateHz, 0.001f, 20.0f, defaults.drift.rateHz);
    params.drift.wander = limit (p.drift.wander, 0.0f, 1.0f, defaults.drift.wander);
    driftPhase.setCyclesPerSample (params.drift.rateHz / config.sampleRate);
    const bool syncStarts = p.sync && ! params.sync;
    params.sync = p.sync;

    for (std::size_t i = 0; i < params.lfos.size(); ++i)
    {
        const LfoParams fallback;
        auto& lfo = params.lfos[i];
        lfo = p.lfos[i];
        lfo.rateHz = limit (lfo.rateHz, 0.001f, 100.0f, fallback.rateHz);
        lfo.depth = limit (lfo.depth, -1.0f, 1.0f, fallback.depth);
        lfo.phase = limit (lfo.phase, 0.0f, 1.0f, fallback.phase);
        phases[i].setCyclesPerSample (lfo.rateHz / config.sampleRate);
    }

    transpose.setSemitones (params.pitchSemitones);
    updateTiming();
    if (syncStarts)
        clock.restart();
}

void GrainEngine::setTransport (const Transport& transport)
{
    clock.setTransport (transport);
    updateTiming();
}

Modulation GrainEngine::modulationAt (double samplesAhead) const
{
    Modulation sum;
    for (std::size_t i = 0; i < params.lfos.size(); ++i)
    {
        const auto& lfo = params.lfos[i];
        double cycles = phases[i].cycles();
        if (params.sync)
        {
            const double length = lfo.rateNote.inQuarters (clock.quartersPerBar());
            cycles = length > 0.01 && length < 1.0e6 ? clock.songPosition (samplesAhead) / length : 0.0;
        }
        sum.add (lfo.target, lfo.depth * lfoValue (lfo.shape, cycles + lfo.phase));
    }
    return sum;
}

// Runs at fixed samples and at grain starts, so the result does not depend on the host's buffer size.
void GrainEngine::updateModulation()
{
    // A grain starts on the first sample after its line. Looking one sample ahead puts a jump of the
    // LFO on that same line. Grains also start early when the transposer delays them.
    const double early = transpose.isEngaged() ? transpose.latency() : 0.0;
    auto now = modulationAt (early + 1.0);
    now.mix = modulationAt (1.0).mix;
    if (now == modulation)
        return;
    modulation = now;
    updateTiming();
}

// Halving keeps a length on the grid.
double GrainEngine::halvedToFit (double quarters, double longestSamples) const
{
    double samples = quarters / clock.quartersPerSample();
    while (samples > longestSamples)
        samples *= 0.5;
    return samples;
}

// Works out the grain length, rate and delay in samples, from milliseconds or from notes, and applies
// modulation. In SYNC, modulated notes move in steps that stay on the grid.
void GrainEngine::updateTiming()
{
    const double longest = static_cast<double> (std::max<std::int64_t> (recorder.capacity(), 2) / 2);
    const double samplesPerMs = config.sampleRate / 1000.0;
    double length = 0.0;
    const double positionScale = std::max (0.0, 1.0 + static_cast<double> (modulation.position));
    if (params.sync)
    {
        const double bar = clock.quartersPerBar();
        length = halvedToFit (params.sizeNote.inQuarters (bar) * std::exp2 (std::round (modulation.size)), longest);
        wantedDelay = halvedToFit (params.positionNote.inQuarters (bar) * std::round (4.0 * positionScale) / 4.0,
                                   static_cast<double> (std::max<std::int64_t> (recorder.capacity() - maxSegment, 1)));

        // Denser means a shorter step.
        double step = params.densityNote.inQuarters (bar) * std::exp2 (-std::round (modulation.density));
        const double lengthInQuarters = length * clock.quartersPerSample();
        while (lengthInQuarters > step * mostSyncedOverlap * (1.0 + 1.0e-6))
            step *= 2.0;
        clock.setStep (step);
        grainInterval = step / clock.quartersPerSample();
        overlap = length / grainInterval;
    }
    else
    {
        const double sizeMs = std::clamp (params.sizeMs * std::exp2 (static_cast<double> (modulation.size)), 5.0, 4000.0);
        length = std::min (sizeMs * samplesPerMs, longest);
        wantedDelay = params.positionMs * positionScale * samplesPerMs;
        // Modulation alone does not push the density past what the voices can play.
        const double densest = std::max (static_cast<double> (params.density), 64.0);
        overlap = std::clamp (params.density * std::exp2 (static_cast<double> (modulation.density)), 0.1, densest);
    }

    grainLength = std::max (2, static_cast<int> (std::round (length)));
    if (! params.sync)
    {
        grainInterval = grainLength / overlap;
        scheduler.setGrainsPerSample (overlap / grainLength);
    }
    texture = std::clamp (params.texture + modulation.texture, 0.0f, 1.0f);
    wetAmount = std::clamp (params.mix + modulation.mix, 0.0f, 1.0f);
    mix.setTarget (wetAmount);
    grainGain = gainForOverlap (static_cast<float> (overlap), texture, params.freeze);
    updateDrift();
}

void GrainEngine::updateDrift()
{
    reach = 0.0;
    if (params.algorithm != Algorithm::drift)
        return;

    const auto& drift = params.drift;
    const double reachScale = std::max (0.0, 1.0 + static_cast<double> (modulation.reach));
    wander = std::clamp (drift.wander + modulation.wander, 0.0f, 1.0f);
    if (params.sync)
    {
        const double bar = clock.quartersPerBar();
        reach = drift.reachNote.inQuarters (bar) * reachScale / clock.quartersPerSample();
        driftCycles = clock.quartersPerSample() / std::max (0.01, drift.rateNote.inQuarters (bar));
    }
    else
    {
        reach = drift.reachMs * reachScale * config.sampleRate / 1000.0;
        driftCycles = drift.rateHz / config.sampleRate;
    }
    const double fastest = drift.reverse ? fastestReverseDrift : fastestDrift;
    reach = std::min (reach, fastest / (driftCycles * drift::steepest (wander, params.sync)));

    // Rhythmic steps in SYNC. Halving a step that is too long for REACH keeps it on the grid.
    reachStep = params.sync ? grainInterval : 0.0;
    while (reach >= 1.0 && reachStep > reach * (1.0 + 1.0e-6))
        reachStep *= 0.5;
}

GrainEngine::Shift GrainEngine::nextShift()
{
    const auto number = params.sync ? clock.playedLine() : turn++;
    if (reach < 1.0)
        return {};

    // In SYNC everything comes from the line's place in the song, so loops repeat exactly.
    const double cycles = params.sync ? clock.playedPosition() / std::max (0.01, params.drift.rateNote.inQuarters (clock.quartersPerBar()))
                                      : driftPhase.cycles();
    std::array<drift::Point, drift::numCurrents> currents;
    for (int i = 0; i < drift::numCurrents; ++i)
        currents[static_cast<std::size_t> (i)] = drift::currentAt (i, cycles, wander, params.sync);
    const auto [nearest, furthest] = std::minmax_element (currents.begin(), currents.end(),
                                                          [] (const auto& a, const auto& b) { return a.place < b.place; });
    const auto& current = currents[static_cast<std::size_t> (number & (drift::numCurrents - 1))];

    Shift shift;
    shift.delay = current.place * reach;
    if (reachStep > 0.0)
        shift.delay = reachStep * std::min (std::round (shift.delay / reachStep), std::floor (reach / reachStep + 1.0e-6));
    // Currents that move as one still place each grain a little further than the last.
    const double moved = std::abs (current.slope) * driftCycles * grainLength;
    shift.spreadSeconds = ((furthest->place - nearest->place) + moved) * reach / config.sampleRate;
    shift.backwards = params.drift.reverse && current.slope > 0.0;
    return shift;
}

double GrainEngine::longestDelay() const
{
    // While recording, the segment being written must not reach the oldest grain.
    if (params.freeze)
        return static_cast<double> (std::max<std::int64_t> (recorder.isFrozen() ? recorder.heldHistory() : recorder.capacity(), grainLength));
    return static_cast<double> (recorder.capacity() - maxSegment);
}

double GrainEngine::grainDelay() const
{
    double wanted = wantedDelay;
    double shortest = 0.0;
    if (params.freeze)
        shortest = grainLength;                          // a grain must end before the freeze point
    else if (transpose.isEngaged())
        wanted = std::max (0.0, wanted - transpose.latency());  // the transposer adds the rest
    return std::clamp (wanted, shortest, longestDelay());
}

double GrainEngine::spreadSeconds (bool frozen) const
{
    const double fromTexture = texture * textureSpreadSeconds;
    if (! frozen)
        return fromTexture;
    // Slow synced grains cannot buzz, so they repeat the frozen sound exactly.
    const double interval = grainInterval / config.sampleRate;
    const double buzz = params.sync ? std::clamp ((0.06 - interval) / 0.03, 0.0, 1.0) : 1.0;
    return std::max (fromTexture, freezeSpreadSeconds * buzz);
}

// The transposer delays the grains, so synced grains start early by the same amount.
void GrainEngine::updateLookahead()
{
    clock.setLookahead (transpose.isEngaged() ? transpose.latency() : 0.0);
}

void GrainEngine::updateFreeze()
{
    const auto readsHeld = [] (const Grain& g) { return g.active() && g.readsHeld; };

    if (recorder.isFrozen() && ! params.freeze)
        recorder.release();

    if (recorder.isReleased())
    {
        // Pressed again while old frozen grains still sound: end them quickly to free the buffer.
        if (params.freeze)
            for (auto& g : grains)
                if (readsHeld (g))
                    g.stopEarly();
        if (std::none_of (grains.begin(), grains.end(), readsHeld))
            recorder.follow();
    }

    if (params.freeze && recorder.canFreeze (static_cast<std::int64_t> (grainDelay())))
        recorder.freeze();
}

void GrainEngine::startGrain()
{
    // Always draw the same number of values, so one control never reshuffles the others.
    const float timing = random.next();
    const float place = random.next();
    const float side = random.next();
    if (params.sync)
        clock.grainStarted();
    else
        scheduler.grainStarted (texture, timing);
    const auto shift = nextShift();

    const auto slot = std::find_if (grains.begin(), grains.end(), [] (const Grain& g) { return ! g.active(); });
    if (slot == grains.end())
        return;

    const bool frozen = recorder.isFrozen();
    const double delay = std::min (grainDelay() + shift.delay + spreadSeconds (frozen) * config.sampleRate * place, longestDelay());
    const float pan = texture * (2.0f * side - 1.0f);

    *slot = Grain {};
    slot->startTime = (frozen ? recorder.heldTime() : recorder.now()) - static_cast<std::int64_t> (std::llround (delay));
    slot->length = grainLength;
    slot->readsHeld = frozen;
    // The end of its excerpt has to be recorded before a grain can start there, and its start must not be
    // overwritten before the grain gets to it.
    slot->backwards = shift.backwards && delay >= grainLength && (frozen || delay + grainLength <= longestDelay());
    const float gain = shift.spreadSeconds > 0.0 ? gainForOverlap (static_cast<float> (overlap), texture, params.freeze, shift.spreadSeconds)
                                                 : grainGain;
    slot->gainLeft = gain * std::sqrt (1.0f - pan);
    slot->gainRight = gain * std::sqrt (1.0f + pan);
    ++started;
    reportGrain (delay, pan);
}

void GrainEngine::reportGrain (double delay, float pan)
{
    if (feed == nullptr || ! feed->wantsData())
        return;
    const double added = ! recorder.isFrozen() && transpose.isEngaged() ? transpose.latency() : 0.0;
    feed->grainStarted ({ static_cast<float> ((delay + added) / config.sampleRate), pan });
}

void GrainEngine::reportValues()
{
    if (feed != nullptr && feed->wantsData())
        feed->setValues ({ config.sampleRate, effectiveSizeMs(), static_cast<float> (overlap), texture, wetAmount,
                           params.pitchSemitones, params.freeze });
}

void GrainEngine::process (const float* const* input, int numInputs,
                           float* const* output, int numOutputs, int numSamples)
{
    // Split at every grain start, so the result does not depend on the host's buffer size.
    for (int offset = 0; offset < numSamples;)
    {
        updateLookahead();
        const bool grainIsDue = params.sync ? clock.isDue() : scheduler.isDue();
        if (untilModulation == 0 || grainIsDue)
            updateModulation();
        if (untilModulation == 0)
            untilModulation = modulationInterval;
        updateFreeze();
        const int most = std::min ({ maxSegment, untilModulation, numSamples - offset });
        int n = most;
        if (params.sync)
        {
            while (clock.isDue())
                startGrain();
            n = clock.distance (most);
        }
        else
        {
            while (scheduler.isDue())
                startGrain();
            n = scheduler.advance (most);
        }
        clock.advance (n);
        for (auto& phase : phases)
            phase.advance (n);
        driftPhase.advance (n);
        untilModulation -= n;
        processSegment (input, numInputs, output, numOutputs, offset, n);
        offset += n;
    }
    reportValues();
    if (feed != nullptr)
        feed->setModulation (modulation);
}

void GrainEngine::processSegment (const float* const* input, int numInputs,
                                  float* const* output, int numOutputs, int offset, int numSamples)
{
    const float* inLeft = input[0] + offset;
    const float* inRight = input[numInputs > 1 ? 1 : 0] + offset;
    for (int i = 0; i < numSamples; ++i)
        recorder.write (inLeft[i], inRight[i]);
    recorder.catchUp (numSamples);

    float wetLeft[maxSegment] {}, wetRight[maxSegment] {}, mono[maxSegment];
    for (auto& grain : grains)
        if (grain.active())
            grain.render (recorder.source (grain.readsHeld), wetLeft, wetRight, numSamples);
    transpose.process (wetLeft, wetRight, numSamples);

    for (int i = 0; i < numSamples; ++i)
    {
        limiter.process (wetLeft[i], wetRight[i]);
        const float wet = mix.next();
        const float dry = 1.0f - wet;
        const float dryLeft = std::isfinite (inLeft[i]) ? inLeft[i] : 0.0f;
        const float dryRight = std::isfinite (inRight[i]) ? inRight[i] : 0.0f;
        const float left = dry * dryLeft + wet * wetLeft[i];
        const float right = dry * dryRight + wet * wetRight[i];
        mono[i] = 0.5f * (left + right);
        if (numOutputs > 1)
        {
            output[0][offset + i] = left;
            output[1][offset + i] = right;
        }
        else
        {
            output[0][offset + i] = mono[i];
        }
    }
    if (feed != nullptr && feed->wantsData())
        feed->addAudio (mono, numSamples);
}

int GrainEngine::activeGrains() const
{
    return static_cast<int> (std::count_if (grains.begin(), grains.end(), [] (const Grain& g) { return g.active(); }));
}

float GrainEngine::effectiveSizeMs() const
{
    return static_cast<float> (grainLength * 1000.0 / config.sampleRate);
}

float GrainEngine::effectiveReachMs() const { return static_cast<float> (reach * 1000.0 / config.sampleRate); }

float GrainEngine::effectivePositionMs() const
{
    const double added = ! params.freeze && transpose.isEngaged() ? transpose.latency() : 0.0;
    return static_cast<float> ((grainDelay() + added) * 1000.0 / config.sampleRate);
}

} // namespace nebula
