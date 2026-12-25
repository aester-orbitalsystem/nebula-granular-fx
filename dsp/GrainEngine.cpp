#include "GrainEngine.h"
#include "modulation/LfoShapes.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <numeric>
#include <utility>

namespace nebula
{

namespace
{
// Frozen grains that all start at the same place sound like a buzz at the grain rate.
constexpr double freezeSpreadSeconds = 0.08;
// Between two passes of a repeated part.
constexpr double loopFadeSeconds = 0.02;
// FREEZE does not wait for the next line when it comes this soon after one: hosts can send automation one block late.
constexpr double lateFreezeSeconds = 0.03;
constexpr double shortestFreezeStep = 0.01;   // quarter notes
// SYNC starts fewer grains than asked, still on the grid, before it goes over this overlap.
constexpr double mostSyncedOverlap = 64.0;
constexpr double mixRampSeconds = 0.02;
constexpr double panicFadeSeconds = 0.008;
// Grains reading further apart than about this no longer add up like copies. Bass takes longer and noise
// less, so this is a middle value, chosen on recordings of guitars and ambient sound.
constexpr double relatedSeconds = 0.002;
constexpr float textureLevels = 0.7f;    // how much quieter some grains get
constexpr double reverseSpreadSeconds = 0.02;
constexpr double alignReachSeconds = 0.012;
constexpr double alignSpanSeconds = 0.02;
// Where a grain can go on from those already playing: this far to both sides, compared over this long.
constexpr double continueReachSeconds = 0.025, frozenReachSeconds = 0.02;
constexpr double continueSpanSeconds = 0.08, repeatSpanSeconds = 0.03;   // the second for exact repeats
constexpr double shortestSpanSeconds = 0.008;
constexpr double continueRate = 11025.0;         // samples compared per second
constexpr int mostCompared = GrainsAhead::most, mostCandidates = 4096;
constexpr int furthestSearch = 4096;             // samples ahead of a grain, to prepare its search
constexpr float continueSmoothing = 0.3f;        // for each grain
constexpr double alignIntervalSeconds = 0.005;   // grains closer than this are not aligned, to save CPU
constexpr float mostStretch = 0.9f;
constexpr double longestTailSeconds = 60.0;
constexpr double alignPauseSeconds = 0.02;        // a satellite looks for its phase this often at most
constexpr float clearlyAlike = 0.7f;              // it moves only for a sound that repeats this well,
constexpr float worthMoving = 0.2f;               // and only when that helps this much
constexpr double orbitTailSeconds = 0.1;
constexpr float alignedTexture = 0.1f;   // above this, grains are meant to be unrelated
constexpr double alignedRangeSeconds = 0.04;   // and with RANGE above this
// ROAM at full moves back by up to 2 seconds in FREE and 1 bar in SYNC, always slower than time passes.
constexpr double roamSeconds = 2.0;
constexpr double roamHz = 0.08;
constexpr double roamBars = 8.0;
constexpr double peakFallSeconds = 0.1;
// Limits of the effects, with what the LFOs add.
constexpr float lowestCombHz = 10.0f, highestCombHz = 8000.0f;
constexpr float mostSinkSemitones = 24.0f;
constexpr double shortestFxSeconds = 0.005, longestFxSeconds = 120.0;
constexpr double longestFxDelaySeconds = 0.5;


// DRIFT moves into the past more slowly than time passes, so the reading as a whole still goes forwards.
// With REVERSE it may go backwards, up to normal speed.
constexpr double fastestDrift = 0.9;
constexpr double fastestReverseDrift = 2.0;

float limit (float value, float low, float high, float fallback)
{
    return std::isfinite (value) ? std::clamp (value, low, high) : fallback;
}

// Grains reading the same moment in the same direction add up in level; unrelated grains add up in power.
// SHAPE does not matter here, because it keeps the mean and the energy of the window. continues says how well
// grains go on from each other where FREEZE, STRETCH or ROAM keeps them from reading the same moment.
float gainForOverlap (float overlap, double spreadSeconds, float reverse, bool frozen, float continues)
{
    const float related = (1.0f - reverse) * continues * (frozen ? 1.0f : static_cast<float> (std::exp (-spreadSeconds / relatedSeconds)));
    const float sumOfRelated = 0.5f * overlap;                  // mean of a Hann window
    const float sumOfUnrelated = std::sqrt (0.375f * overlap);  // mean square of a Hann window
    return 1.0f / std::max (1.0f, sumOfUnrelated + related * (sumOfRelated - sumOfUnrelated));
}

// Three satellites, each reading at its own moment. Those that read far apart add up in power, unless the
// sound is alike there, as in a held note. The grains of one satellite may be related in any case.
float gainForSatellites (float overlap, double gapSeconds, float alike, double spreadSeconds, float reverse, bool frozen, float continues)
{
    const float related = (1.0f - reverse) * continues * (frozen ? 1.0f : static_cast<float> (std::exp (-spreadSeconds / relatedSeconds)));
    const float sameMoment = frozen ? 0.0f : std::max (alike, static_cast<float> (std::exp (-gapSeconds / relatedSeconds)));
    const float sumOfRelated = 0.5f * overlap;
    const float sumOfUnrelated = std::sqrt (0.375f * overlap);
    const float sumOfSatellites = std::max (sumOfUnrelated, sumOfRelated / std::numbers::sqrt3_v<float>);
    const float sum = sumOfSatellites + sameMoment * (sumOfRelated - sumOfSatellites);
    return 1.0f / std::max (1.0f, sumOfUnrelated + related * (sum - sumOfUnrelated));
}

// Random level for one grain. The average energy stays the same.
float variedLevel (float texture, float random)
{
    const float depth = textureLevels * texture;
    return (1.0f - depth * random) / std::sqrt (1.0f - depth + depth * depth / 3.0f);
}
}

void GrainEngine::prepare (const EngineConfig& newConfig)
{
    config = newConfig;
    prepareLfoShapes();
    clock.prepare (config.sampleRate);
    recorder.prepare (static_cast<std::size_t> (std::ceil (config.bufferSeconds * config.sampleRate)), static_cast<int> (loopFadeSeconds * config.sampleRate));
    grains.assign (static_cast<std::size_t> (std::max (1, config.maxGrains)), Grain {});
    grainsAhead.prepare (grains.size());
    // The longest excerpt that continuation compares: what is playing, and how far a grain may move.
    likenessSearch.prepare (static_cast<int> ((std::max (continueSpanSeconds, repeatSpanSeconds) + 2.0 * std::max (continueReachSeconds, frozenReachSeconds)) * config.sampleRate)
                            / std::max (1, static_cast<int> (config.sampleRate / continueRate)) + 16);
    transpose.prepare (config.sampleRate, maxSegment);
    effects.prepare (config.sampleRate, maxSegment);
    lateGrains.prepare (config.sampleRate, static_cast<int> (longestFxDelaySeconds * config.sampleRate));
    meter.prepare (config.sampleRate);
    grainMeter.prepare (config.sampleRate);
    for (std::size_t i = 0; i < satelliteMeters.size(); ++i)
        satelliteMeters[i].prepare (config.sampleRate, 0.25 * static_cast<double> (i + 1));
    limiter.prepare (config.sampleRate);
    outLimiter.prepare (config.sampleRate);
    waiting.assign (static_cast<std::size_t> (limiter.latency() + transpose.latency()), {});
    field.prepare (config.sampleRate);
    cleanLow.prepare (config.sampleRate, transpose.latency());
    grainsToShow.resize (VisualFeed::grainCapacity);
    firstToShow = numToShow = 0;
    roamPhase.setCyclesPerSample (roamHz / config.sampleRate);
    fadeLength = std::max (1, static_cast<int> (panicFadeSeconds * config.sampleRate));
    peakDecay = static_cast<float> (std::exp (-1.0 / (peakFallSeconds * config.sampleRate)));
    memory.prepare (config.sampleRate);
    orbitMixer.prepare (config.sampleRate);
    haloMixer.prepare (config.sampleRate);
    tideMixer.prepare (config.sampleRate);
    afterimageMixer.prepare (config.sampleRate);
    for (auto* ramp : { &mix, &inGain, &outGain })
        ramp->prepare (std::max (1, static_cast<int> (mixRampSeconds * config.sampleRate)));
    auto again = params;
    again.freeze = wantsFreeze;   // it may still wait for its line
    setParams (again);
    reset();
    if (feed != nullptr)   // a window can open before the first sound
        feed->setValues ({ config.sampleRate, effectiveSizeMs(), static_cast<float> (overlap), params.texture, params.mix,
                           params.pitchSemitones, params.freeze, params.stretch });
}

void GrainEngine::reset()
{
    recorder.reset();
    std::fill (grains.begin(), grains.end(), Grain {});
    grainsAhead.clear();
    lastSearch = -1;
    scheduler.reset();
    clock.reset();
    for (auto* set : { &phases, &livingPhases })
        for (auto& phase : *set)
            phase.reset();
    seenJumps = clock.jumps();
    driftPhase.reset();
    orbitPhase.reset();
    tidePhase.reset();
    afterimagePhase.reset();
    driftTurns = orbitTurns = tideTurns = imageTurns = {};
    orbitMixer.reset();
    orbitTail = 0;
    turn = 0;
    modulation = {};
    untilModulation = 0;
    updateTiming();
    clock.restart();
    random.seed (config.seed);
    transpose.reset();
    effects.reset();
    updateFx();
    lateGrains.reset (effects.latency());
    meter.reset();
    isHearing = false;
    limiter.reset();
    outLimiter.reset();
    std::fill (waiting.begin(), waiting.end(), Waiting { {}, {}, mixGains (wetAmount), params.outGain });
    nextWaiting = 0;
    boostLeft = 0;
    field.reset();
    cleanLow.reset();
    roamPhase.reset();
    peak = wetPeak = 0.0f;
    untilPeak = 0;
    for (auto* ramp : { &mix, &inGain, &outGain })
        ramp->jumpToTarget();
    started = 0;
    memory.reset();
    haloMixer.reset();
    tideMixer.reset();
    afterimageMixer.reset();
    stretchTime = 0.0;
    lanes.fill ({});
    panicking = Panic::none;
}

void GrainEngine::panic()
{
    if (panicking != Panic::none)
        return;
    panicking = Panic::fading;
    fadeLeft = fadeLength;
}

// Unlike reset(), it leaves the clocks, the LFOs and the limiters, which the dry sound goes through too.
void GrainEngine::emptyAll()
{
    panicking = Panic::emptying;
    params.freeze = wantsFreeze;   // no waiting for the next line
    recorder.startToClear();
    std::fill (grains.begin(), grains.end(), Grain {});
    grainsAhead.clear();
    lastSearch = -1;
    lanes.fill ({});
    stretchTime = 0.0;
    memory.reset();
    orbitMixer.reset();
    orbitTail = 0;
    haloMixer.reset();
    tideMixer.reset();
    afterimageMixer.reset();
    updateTiming();
    transpose.empty();
    numToShow = 0;
    effects.reset();
    updateFx();
    lateGrains.reset (effects.latency());
    field.reset();
    cleanLow.emptyProcessed();
    updateLookahead();
}

void GrainEngine::setParams (const EngineParams& p)
{
    const EngineParams defaults;
    params.sizeMs = limit (p.sizeMs, 5.0f, 4000.0f, defaults.sizeMs);
    params.density = limit (p.density, 0.1f, 256.0f, defaults.density);
    params.positionMs = limit (p.positionMs, 0.0f, 120000.0f, defaults.positionMs);
    params.pitchSemitones = limit (p.pitchSemitones, -24.0f, 24.0f, defaults.pitchSemitones);
    params.texture = limit (p.texture, 0.0f, 1.0f, defaults.texture);
    params.spread = limit (p.spread, 0.0f, 1.0f, defaults.spread);
    params.jitter = limit (p.jitter, 0.0f, 1.0f, defaults.jitter);
    params.rangeMs = limit (p.rangeMs, 0.0f, 120000.0f, defaults.rangeMs);
    params.rangeNote = p.rangeNote;
    params.roam = limit (p.roam, 0.0f, 1.0f, defaults.roam);
    params.width = limit (p.width, 0.0f, 2.0f, defaults.width);
    params.pan = limit (p.pan, -1.0f, 1.0f, defaults.pan);
    params.monoLowHz = limit (p.monoLowHz, 0.0f, StereoField::highestHz, defaults.monoLowHz);
    params.cleanLowHz = limit (p.cleanLowHz, 0.0f, CleanLow::highestHz, defaults.cleanLowHz);
    cleanLow.set (params.cleanLowHz);
    params.inGain = limit (p.inGain, 0.0f, 4.0f, defaults.inGain);
    params.outGain = limit (p.outGain, 0.0f, 4.0f, defaults.outGain);
    inGain.setTarget (params.inGain);
    outGain.setTarget (params.outGain);
    params.mix = limit (p.mix, 0.0f, 1.0f, defaults.mix);
    params.freezeLoops = p.freezeLoops;
    params.freezeStart = p.freezeStart;
    params.freezeLength = p.freezeLength;
    wantsFreeze = p.freeze;
    if (freezeStep() < shortestFreezeStep)
        params.freeze = wantsFreeze;
    params.shape = limit (p.shape, -1.0f, 1.0f, defaults.shape);
    params.reverse = limit (p.reverse, 0.0f, 1.0f, defaults.reverse);
    params.memory = limit (p.memory, 0.0f, 1.0f, defaults.memory);
    params.stretch = limit (p.stretch, 0.0f, mostStretch, defaults.stretch);
    params.stretchMs = limit (p.stretchMs, 50.0f, 8000.0f, defaults.stretchMs);
    params.stretchNote = p.stretchNote;
    params.sizeNote = p.sizeNote;
    params.densityNote = p.densityNote;
    params.positionNote = p.positionNote;
    params.algorithm = p.algorithm;
    params.drift = p.drift;
    params.drift.reachMs = limit (p.drift.reachMs, 0.0f, 120000.0f, defaults.drift.reachMs);
    params.drift.rateHz = limit (p.drift.rateHz, 0.001f, 20.0f, defaults.drift.rateHz);
    params.drift.wander = limit (p.drift.wander, 0.0f, 1.0f, defaults.drift.wander);
    params.orbit = p.orbit;
    params.orbit.radius = limit (p.orbit.radius, 0.0f, 1.0f, defaults.orbit.radius);
    params.orbit.rateHz = limit (p.orbit.rateHz, 0.001f, 20.0f, defaults.orbit.rateHz);
    params.orbit.gapMs = limit (p.orbit.gapMs, 0.0f, 120000.0f, defaults.orbit.gapMs);
    params.orbit.resonance = std::clamp (p.orbit.resonance, Resonance::oneOneOne, Resonance::twoThreeFour);
    params.halo = p.halo;
    params.halo.glow = limit (p.halo.glow, 0.0f, 1.0f, defaults.halo.glow);
    params.halo.diffuse = limit (p.halo.diffuse, 0.0f, 1.0f, defaults.halo.diffuse);
    params.halo.bloomMs = limit (p.halo.bloomMs, 50.0f, 60000.0f, defaults.halo.bloomMs);
    params.halo.tint = limit (p.halo.tint, -1.0f, 1.0f, defaults.halo.tint);
    params.tide = p.tide;
    params.tide.flowMs = limit (p.tide.flowMs, 0.0f, 120000.0f, defaults.tide.flowMs);
    params.tide.rateHz = limit (p.tide.rateHz, 0.001f, 20.0f, defaults.tide.rateHz);
    params.tide.swell = limit (p.tide.swell, 0.0f, 1.0f, defaults.tide.swell);
    params.tide.waves = limit (p.tide.waves, tide::fewestWaves, tide::mostWaves, defaults.tide.waves);
    params.afterimage = p.afterimage;
    params.afterimage.expose = limit (p.afterimage.expose, 0.0f, 1.0f, defaults.afterimage.expose);
    params.afterimage.rateHz = limit (p.afterimage.rateHz, 0.001f, 20.0f, defaults.afterimage.rateHz);
    params.afterimage.lingerMs = limit (p.afterimage.lingerMs, 50.0f, 600000.0f, defaults.afterimage.lingerMs);
    params.afterimage.blur = limit (p.afterimage.blur, 0.0f, 1.0f, defaults.afterimage.blur);
    params.recast = p.recast;
    params.recast.matter = std::clamp (p.recast.matter, Matter::sine, Matter::square);
    params.recast.amount = limit (p.recast.amount, 0.0f, 1.0f, defaults.recast.amount);
    params.recast.notes = std::clamp (p.recast.notes, 1, fx::mostNotes);
    params.recast.bright = limit (p.recast.bright, 0.0f, 1.0f, defaults.recast.bright);
    params.recast.scale = std::clamp (p.recast.scale, Scale::off, Scale::minorPenta);
    params.recast.key = std::clamp (p.recast.key, 0, 11);
    params.recast.retuneMs = limit (p.recast.retuneMs, 0.0f, 500.0f, defaults.recast.retuneMs);
    params.aurora = p.aurora;
    params.aurora.width = limit (p.aurora.width, 0.0f, 1.0f, defaults.aurora.width);
    params.aurora.rate = limit (p.aurora.rate, 0.0f, 1.0f, defaults.aurora.rate);
    params.sift = p.sift;
    params.sift.amount = limit (p.sift.amount, 0.0f, 1.0f, defaults.sift.amount);
    params.sift.tilt = limit (p.sift.tilt, -1.0f, 1.0f, defaults.sift.tilt);
    params.sift.size = static_cast<int> (std::bit_ceil (static_cast<unsigned> (std::clamp (p.sift.size, 512, 4096))));
    params.smear = p.smear;
    params.smear.amount = limit (p.smear.amount, 0.0f, 1.0f, defaults.smear.amount);
    params.smear.lengthMs = limit (p.smear.lengthMs, 20.0f, 60000.0f, defaults.smear.lengthMs);
    params.comb = p.comb;
    params.comb.hz = limit (p.comb.hz, lowestCombHz, highestCombHz, defaults.comb.hz);
    params.comb.ringMs = limit (p.comb.ringMs, 5.0f, 60000.0f, defaults.comb.ringMs);
    params.comb.amount = limit (p.comb.amount, 0.0f, 1.0f, defaults.comb.amount);
    params.sink = p.sink;
    params.sink.semitones = limit (p.sink.semitones, 0.0f, mostSinkSemitones, defaults.sink.semitones);
    params.sink.tailMs = limit (p.sink.tailMs, 20.0f, 120000.0f, defaults.sink.tailMs);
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
        lfo.lean = limit (lfo.lean, -1.0f, 1.0f, fallback.lean);
        lfo.smooth = limit (lfo.smooth, 0.0f, 1.0f, fallback.smooth);
        lfo.wild = limit (lfo.wild, 0.0f, 1.0f, fallback.wild);
        lfo.shape = std::clamp (lfo.shape, LfoShape::sine, LfoShape::leaps);
        for (auto& amount : lfo.amounts)
            amount = limit (amount, -1.0f, 1.0f, 0.0f);
        phases[i].setCyclesPerSample (lfo.rateHz / config.sampleRate);
        livingPhases[i].setCyclesPerSample (lfo.rateHz / config.sampleRate);
    }

    transpose.setSemitones (params.pitchSemitones);
    updateTiming();
    if (syncStarts)
        clock.restart();
}

void GrainEngine::setTransport (const Transport& transport)
{
    clock.setTransport (transport);
    transpose.setPlaying (transport.playing);
    updateTiming();
}

double GrainEngine::lfoCycles (std::size_t lfo, double samplesAhead) const
{
    if (! params.sync)
        return isLiving (params.lfos[lfo].shape) ? livingPhases[lfo].cyclesSinceReset() : phases[lfo].cycles();
    const double length = params.lfos[lfo].rateNote.inQuarters (clock.quartersPerBar());
    return length > 0.01 && length < 1.0e6 ? clock.songPosition (samplesAhead) / length : 0.0;
}

// In FREE, a living LFO takes its passage from the place in the song too, so that an export repeats what was heard.
void GrainEngine::followSong()
{
    if (std::exchange (seenJumps, clock.jumps()) == clock.jumps())
        return;
    for (std::size_t i = 0; i < livingPhases.size(); ++i)
        livingPhases[i].restartAt (clock.seconds() * params.lfos[i].rateHz);
}

Modulation GrainEngine::modulationAt (double samplesAhead) const
{
    Modulation sum;
    for (std::size_t i = 0; i < params.lfos.size(); ++i)
    {
        const auto& lfo = params.lfos[i];
        const float value = lfo.depth * lfoValue (lfo, i, lfoCycles (i, samplesAhead));
        sum.add (lfo.target, value);
        for (std::size_t t = 0; t < numModTargets; ++t)
            if (lfo.amounts[t] != 0.0f)
                sum.add (static_cast<ModTarget> (t), lfo.amounts[t] * value);
    }
    return sum;
}

// Runs at fixed samples and at grain starts, so the result does not depend on the host's buffer size.
void GrainEngine::updateModulation()
{
    // A grain starts on the first sample after its line. Looking one sample ahead puts a jump of the
    // LFO on that same line. Grains also start early when something after them adds a delay.
    const double early = wetDelay();
    auto now = modulationAt (early + 1.0);
    const double late = lateForPitch();
    const auto heard = modulationAt (1.0 - late);
    now.mix = modulationAt (1.0).mix;   // it waits with the dry sound
    // The effects change what is heard now, or a little later behind those with a delay. PITCH gives them older sound.
    const auto spectral = effects.latency() > 0 ? modulationAt (effects.latency() + 1.0 - late) : heard;
    now.siftAmount = spectral.siftAmount;
    now.siftTilt = spectral.siftTilt;
    now.smearAmount = spectral.smearAmount;
    now.smearLength = spectral.smearLength;
    now.recastAmount = spectral.recastAmount;
    now.recastNotes = spectral.recastNotes;
    now.recastBright = spectral.recastBright;
    now.auroraWidth = spectral.auroraWidth;
    now.auroraRate = spectral.auroraRate;
    now.combFreq = heard.combFreq;
    now.combRing = heard.combRing;
    now.combAmount = heard.combAmount;
    now.sinkDepth = heard.sinkDepth;
    now.sinkTail = heard.sinkTail;
    if (! followRates (now) && now == modulation)
        return;
    modulation = now;
    updateTiming();
}

bool GrainEngine::isMoved (ModTarget target) const
{
    return std::any_of (params.lfos.begin(), params.lfos.end(), [target] (const LfoParams& lfo) { return lfo.moves (target); });
}

// One turn of RATE in SYNC, in quarter notes.
double GrainEngine::turnOf (const NoteLength& note) const { return std::max (0.01, note.inQuarters (clock.quartersPerBar())); }

// Changes the synced rates on the lines of the song. True if one changed.
bool GrainEngine::followRates (const Modulation& m)
{
    const auto follow = [this] (SyncedRate& rate, ModTarget target, float octaves, const NoteLength& note, double samplesAhead)
    {
        const int before = rate.octave();
        rate.follow (params.sync && isMoved (target), static_cast<int> (std::lround (octaves)), turnOf (note), clock.songPosition (samplesAhead));
        return rate.octave() != before;
    };
    const double early = wetDelay() + 1.0;
    const bool drifts = follow (driftTurns, ModTarget::driftRate, m.driftRate, params.drift.rateNote, early);
    const bool orbits = follow (orbitTurns, ModTarget::orbitRate, m.orbitRate, params.orbit.rateNote, early);
    const bool tides = follow (tideTurns, ModTarget::tideRate, m.tideRate, params.tide.rateNote, tideAhead());
    const bool images = follow (imageTurns, ModTarget::imageRate, m.imageRate, params.afterimage.rateNote, early);
    return drifts || orbits || tides || images;
}

// The rates in FREE, in Hz.
void GrainEngine::updateRates()
{
    const auto moved = [] (float hz, float octaves) { return hz * std::exp2 (static_cast<double> (octaves)); };
    driftHz = moved (params.drift.rateHz, modulation.driftRate);
    orbitHz = moved (params.orbit.rateHz, modulation.orbitRate);
    tideHz = moved (params.tide.rateHz, modulation.tideRate);
    imageHz = moved (params.afterimage.rateHz, modulation.imageRate);
    driftPhase.setCyclesPerSample (driftHz / config.sampleRate);
    orbitPhase.setCyclesPerSample (orbitHz / orbit::turnsPerCycle / config.sampleRate);
    tidePhase.setCyclesPerSample (tideHz / config.sampleRate);
    afterimagePhase.setCyclesPerSample (imageHz / config.sampleRate);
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
    updateRates();
    updateOrbit();
    updateHalo();
    updateTide();
    if (params.sync)
    {
        const double bar = clock.quartersPerBar();
        length = halvedToFit (params.sizeNote.inQuarters (bar) * std::exp2 (std::round (modulation.size)), longest);
        wantedDelay = halvedToFit (params.positionNote.inQuarters (bar) * std::round (4.0 * positionScale) / 4.0,
                                   static_cast<double> (std::max<std::int64_t> (recorder.capacity() - maxSegment, 1)));

        // Denser means a shorter step.
        double step = params.densityNote.inQuarters (bar) * std::exp2 (-std::round (modulation.density));
        const double lengthInQuarters = length * clock.quartersPerSample();
        const double mostOverlap = playsTogether() ? mostSyncedOverlap / orbit::numSatellites : mostSyncedOverlap;
        while (lengthInQuarters > step * mostOverlap * (1.0 + 1.0e-6))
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
    spread = std::clamp (texture + params.spread + modulation.spread, 0.0f, 1.0f);
    ownJitter = std::clamp (params.jitter + modulation.jitter, 0.0f, 1.0f);
    jitter = std::clamp (texture + params.jitter + modulation.jitter, 0.0f, 1.0f);
    const double rangeScale = std::max (0.0, 1.0 + static_cast<double> (modulation.range));
    range = params.sync ? halvedToFit (params.rangeNote.inQuarters (clock.quartersPerBar()) * std::round (4.0 * rangeScale) / 4.0, longest)
                        : std::min (params.rangeMs * rangeScale * samplesPerMs, longest);
    // Halving a step that is too long for RANGE keeps it on the grid.
    rangeStep = grainInterval;
    while (range >= 1.0 && rangeStep > range * (1.0 + 1.0e-6))
        rangeStep *= 0.5;
    roam = std::clamp (params.roam + modulation.roam, 0.0f, 1.0f);
    width = std::clamp (params.width + modulation.width, 0.0f, 2.0f);
    pan = std::clamp (params.pan + modulation.pan, -1.0f, 1.0f);
    // Off is the lowest place of MONO LOW, and an LFO can raise it from there.
    const double lowest = StereoField::lowestHz;
    const double monoLow = std::max (lowest, static_cast<double> (params.monoLowHz)) * std::exp2 (static_cast<double> (modulation.monoLow));
    field.set (width, pan, modulation.monoLow == 0.0f ? params.monoLowHz : monoLow <= lowest ? 0.0f : static_cast<float> (monoLow));
    wetAmount = std::clamp (params.mix + modulation.mix, 0.0f, 1.0f);
    mix.setTarget (wetAmount);
    shape = std::clamp (params.shape + modulation.shape, -1.0f, 1.0f);
    reverse = std::clamp (params.reverse + modulation.reverse, 0.0f, 1.0f);
    stretch = std::clamp (params.stretch + modulation.stretch, 0.0f, mostStretch);
    returned = std::clamp (params.memory + modulation.memory, 0.0f, 1.0f);
    memory.set (returned, params.freeze);
    updateDrift();
    updateAfterimage();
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
        driftCycles = clock.quartersPerSample() / (turnOf (drift.rateNote) * std::exp2 (-driftTurns.octave()));
    }
    else
    {
        reach = drift.reachMs * reachScale * config.sampleRate / 1000.0;
        driftCycles = driftHz / config.sampleRate;
    }
    const double fastest = drift.reverse ? fastestReverseDrift : fastestDrift;
    reach = std::min (reach, fastest / (driftCycles * drift::steepest (wander, params.sync)));

    // Rhythmic steps in SYNC. Halving a step that is too long for REACH keeps it on the grid.
    reachStep = params.sync ? grainInterval : 0.0;
    while (reach >= 1.0 && reachStep > reach * (1.0 + 1.0e-6))
        reachStep *= 0.5;
}

void GrainEngine::updateAfterimage()
{
    const auto& a = params.afterimage;
    const double secondsPerQuarter = 1.0 / (clock.quartersPerSample() * config.sampleRate);
    const double between = params.sync ? a.rateNote.inQuarters (clock.quartersPerBar()) * std::exp2 (-imageTurns.octave()) * secondsPerQuarter : 1.0 / imageHz;
    const double lingers = params.sync ? a.lingerNote.inQuarters (clock.quartersPerBar()) * secondsPerQuarter : a.lingerMs / 1000.0;
    const double linger = lingers * octaves (modulation.linger);
    nowPlaying.expose = std::clamp (a.expose + modulation.expose, 0.0f, 1.0f);
    afterimageMixer.set ({ .on = params.algorithm == Algorithm::afterimage,
                           .expose = nowPlaying.expose,
                           .blur = std::clamp (a.blur + modulation.blur, 0.0f, 1.0f),
                           .secondsBetween = between,
                           .lingerSeconds = linger,
                           .grainSeconds = grainLength / config.sampleRate });
}

// Runs at fixed samples, so the result does not depend on the host's buffer size.
void GrainEngine::moveAfterimage()
{
    // The number comes from the place in the song in SYNC, so a loop repeats the same images.
    const double cycles = params.sync ? imageTurns.cycles (clock.songPosition (wetDelay() + 1.0), turnOf (params.afterimage.rateNote))
                                      : afterimagePhase.cyclesSinceReset();
    const auto now = grainTime();
    // An image never shows what the grains have not played yet.
    const auto heard = now - static_cast<std::int64_t> (std::min (grainDelay(), 0.5 * static_cast<double> (recorder.capacity())));
    afterimageMixer.advance (recorder.source (recorder.isFrozen()), now, heard, static_cast<std::int64_t> (std::floor (cycles)), recorder.isFrozen() && holds());
    if (const auto* grain = afterimageMixer.startedGrain(); grain != nullptr)
        reportGrain (std::min (static_cast<double> (now - grain->start), longestDelay()), grain->pan, grainLength, 1.0f, false, false);
}

void GrainEngine::updateOrbit()
{
    radius = 0.0f;
    gap = 0.0;
    if (params.algorithm != Algorithm::orbit)
        return;
    radius = std::clamp (params.orbit.radius + modulation.radius, 0.0f, 1.0f);
    const double scale = std::max (0.0, 1.0 + static_cast<double> (modulation.gap));
    // The outer satellite reads two gaps back.
    const double longest = static_cast<double> (std::max<std::int64_t> (recorder.capacity(), 4)) / 4.0;
    gap = params.sync ? halvedToFit (params.orbit.gapNote.inQuarters (clock.quartersPerBar()) * std::round (4.0 * scale) / 4.0, longest)
                      : std::min (params.orbit.gapMs * scale * config.sampleRate / 1000.0, longest);
}

void GrainEngine::updateHalo()
{
    const auto& halo = params.halo;
    const double seconds = params.sync ? halo.bloomNote.inQuarters (clock.quartersPerBar()) / clock.quartersPerSample() / config.sampleRate
                                       : halo.bloomMs / 1000.0;
    auto& now = nowPlaying;
    now.glow = std::clamp (halo.glow + modulation.glow, 0.0f, 1.0f);
    now.diffuse = std::clamp (halo.diffuse + modulation.diffuse, 0.0f, 1.0f);
    now.bloomSeconds = static_cast<float> (std::clamp (seconds * octaves (modulation.bloom), 0.05, 60.0));
    now.tint = std::clamp (halo.tint + modulation.tint, -1.0f, 1.0f);
    haloMixer.set (params.algorithm == Algorithm::halo, now.glow, now.diffuse, now.bloomSeconds, now.tint);
}

void GrainEngine::updateTide()
{
    const auto& tide = params.tide;
    const double scale = std::max (0.0, 1.0 + static_cast<double> (modulation.flow));
    const double flow = params.sync ? halvedToFit (tide.flowNote.inQuarters (clock.quartersPerBar()) * std::round (4.0 * scale) / 4.0,
                                                   tide::mostFlowSeconds * config.sampleRate) / config.sampleRate
                                    : tide.flowMs * scale / 1000.0;
    // An LFO that passes through 0 must not switch TIDE off and on.
    const bool flows = params.sync ? tide.flowNote.inQuarters (clock.quartersPerBar()) > 0.0 : tide.flowMs > 0.0f;
    const bool on = params.algorithm == Algorithm::tide && (flows || tide.swell > 0.0f || isMoved (ModTarget::swell));
    auto& now = nowPlaying;
    now.flowSeconds = static_cast<float> (flow);
    now.swell = std::clamp (tide.swell + modulation.swell, 0.0f, 1.0f);
    now.waves = std::clamp (tide.waves * std::max (0.0f, 1.0f + modulation.waves), tide::fewestWaves, tide::mostWaves);
    tideMixer.set (on, flow, now.swell, now.waves);
}

// Runs at fixed samples, so the result does not depend on the host's buffer size.
void GrainEngine::updateFx()
{
    const auto share = [] (float value, float moved, float lowest = 0.0f) { return std::clamp (value + moved, lowest, 1.0f); };
    const auto seconds = [this] (float ms, const NoteLength& note, float moved)
    {
        const double length = params.sync ? note.inQuarters (clock.quartersPerBar()) / clock.quartersPerSample() / config.sampleRate : ms / 1000.0;
        return std::clamp (length * octaves (moved), shortestFxSeconds, longestFxSeconds);
    };
    const double turn = turnOf (params.sink.cycle);
    const double cycles = clock.songPosition (-lateForPitch()) / turn;
    fxValues = { .recast = { params.recast.on, params.recast.matter, share (params.recast.amount, modulation.recastAmount),
                             std::clamp (params.recast.notes + static_cast<int> (std::lround (modulation.recastNotes)), 1, fx::mostNotes), share (params.recast.bright, modulation.recastBright),
                             params.recast.scale, params.recast.key, params.recast.retuneMs },
                 .sift = { params.sift.on, share (params.sift.amount, modulation.siftAmount), share (params.sift.tilt, modulation.siftTilt, -1.0f), params.sift.size },
                 .smear = { params.smear.on, share (params.smear.amount, modulation.smearAmount), seconds (params.smear.lengthMs, params.smear.lengthNote, modulation.smearLength) },
                 .aurora = { params.aurora.on, share (params.aurora.width, modulation.auroraWidth), share (params.aurora.rate, modulation.auroraRate) },
                 .comb = { params.comb.on, std::clamp (params.comb.hz * std::exp2 (static_cast<double> (modulation.combFreq)), static_cast<double> (lowestCombHz), static_cast<double> (highestCombHz)),
                           seconds (params.comb.ringMs, params.comb.ringNote, modulation.combRing), share (params.comb.amount, modulation.combAmount) },
                 .sink = { params.sink.on, cycles - std::floor (cycles), clock.quartersPerSample() / turn,
                           std::clamp (params.sink.semitones + modulation.sinkDepth, 0.0f, mostSinkSemitones), seconds (params.sink.tailMs, params.sink.tailNote, modulation.sinkTail) } };
    effects.set (fxValues);
}

// Where the waves are when the next spectrum is heard.
double GrainEngine::tideCycles() const
{
    const double ahead = tideAhead();
    if (! params.sync)
        return tidePhase.cycles() + ahead * tideHz / config.sampleRate;
    return tideTurns.cycles (clock.songPosition (ahead), turnOf (params.tide.rateNote));
}

double GrainEngine::tideAhead() const { return tideMixer.samplesAhead() + effects.latency(); }

double GrainEngine::orbitCycles (double samplesAhead) const
{
    if (! params.sync)
        return orbitPhase.cycles() + samplesAhead * orbitHz / orbit::turnsPerCycle / config.sampleRate;
    return orbitTurns.cycles (clock.songPosition (samplesAhead + wetDelay()), turnOf (params.orbit.rateNote)) / orbit::turnsPerCycle;
}

// Runs at fixed samples, so the result does not depend on the host's buffer size.
void GrainEngine::moveSatellites()
{
    if (! isOrbiting() && orbitTail == 0)
        return orbitMixer.reset();
    const double cycles = orbitCycles (OrbitMixer::interval);
    for (int i = 0; i < orbit::numSatellites; ++i)
        satellites[static_cast<std::size_t> (i)] = orbit::placeAt (i, cycles, params.orbit.resonance, radius);
    orbitMixer.moveTo (satellites, radius);
}

// Which satellite carries the next grain. In SYNC the turns start again with every bar, which makes a
// 3-3-2 pattern of eighth notes in 4/4.
GrainEngine::Shift GrainEngine::nextShift()
{
    if (isOrbiting())
    {
        auto number = turn++;
        if (params.sync)
        {
            const double step = grainInterval * clock.quartersPerSample();
            const double bar = clock.quartersPerBar();
            const double at = clock.playedPosition();
            const bool restarts = bar / step > orbit::numSatellites - 1.0e-6;
            number = restarts ? std::llround ((at - std::floor (at / bar + 1.0e-9) * bar) / step) : clock.playedLine();
        }
        const int satellite = static_cast<int> (((number % orbit::numSatellites) + orbit::numSatellites) % orbit::numSatellites);
        return { .delay = satellite * gap, .satellite = satellite };
    }

    const auto number = params.sync ? clock.playedLine() : turn++;
    if (reach < 1.0)
        return {};

    // In SYNC everything comes from the line's place in the song, so loops repeat exactly.
    const double cycles = params.sync ? driftTurns.cycles (clock.playedPosition(), turnOf (params.drift.rateNote))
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
    if (holds())
        return static_cast<double> (std::max<std::int64_t> (recorder.isFrozen() ? recorder.heldHistory() : recorder.capacity(), longestLength()));
    const auto recorded = recorder.capacity() - maxSegment;
    return static_cast<double> (recorder.isFrozen() ? std::min (recorder.heldHistory(), recorded) : recorded);
}

double GrainEngine::grainDelay() const
{
    double wanted = wantedDelay;
    double shortest = 0.0;
    if (holds())
        shortest = grainLength;                          // a grain must end before the freeze point
    else
        wanted = std::max (0.0, wanted - wetDelay());
    return std::clamp (wanted, shortest, longestDelay());
}

double GrainEngine::spreadSeconds (bool frozen) const
{
    const double fromTexture = textureSeconds (texture);
    if (! frozen)
        return fromTexture;
    // Slow synced grains cannot buzz, so they repeat the frozen sound exactly.
    const double interval = grainInterval / config.sampleRate;
    const double buzz = params.sync ? std::clamp ((0.06 - interval) / 0.03, 0.0, 1.0) : 1.0;
    return std::max (fromTexture, freezeSpreadSeconds * buzz);
}

// How far apart the grains read, for their level. In SYNC, the share of grains that stay on the same step is
// still related.
double GrainEngine::unrelatedSeconds() const
{
    return params.sync ? relatedSeconds * std::log (1.0 + textureSteps * static_cast<double> (texture) + rangeSteps())
                       : textureSeconds (texture) + range / config.sampleRate;
}

// Only then does it help to line up the waves of the grains.
bool GrainEngine::readsOneMoment() const
{
    return texture < alignedTexture && range < alignedRangeSeconds * config.sampleRate;
}

double GrainEngine::longestRoam() const
{
    return static_cast<double> (roam) * (params.sync ? clock.quartersPerBar() / clock.quartersPerSample() : roamSeconds * config.sampleRate);
}

// Nothing here is random. In SYNC it comes from the place in the song and moves by steps of the grid. A held
// moment does not move.
double GrainEngine::roamDelay() const
{
    if (holds() && recorder.isFrozen())
        return frozenRoam;
    const double most = longestRoam();
    if (most < 1.0)
        return 0.0;
    if (! params.sync)
        return most * std::clamp (drift::sharedFree.at (roamPhase.cyclesSinceReset()).place, 0.0, 1.0);
    const double cycles = clock.songPosition (wetDelay() + 1.0) / (roamBars * clock.quartersPerBar());
    const double place = std::clamp (drift::sharedSynced.at (cycles).place, 0.0, 1.0);
    double step = grainInterval;
    while (step > most * (1.0 + 1.0e-6))
        step *= 0.5;
    return step * std::min (std::round (place * most / step), std::floor (most / step + 1.0e-6));
}

// PITCH does not count: the dry sound waits for it, and the host makes up for it.
double GrainEngine::wetDelay() const
{
    return (tideMixer.isEngaged() ? tideMixer.latency() : 0.0) + effects.latency();
}

double GrainEngine::lateForPitch() const { return transpose.isLate() ? transpose.latency() : 0.0; }

int GrainEngine::latency() const { return mostLatency() - (transpose.isLate() ? 0 : transpose.latency()); }

void GrainEngine::updateLookahead()
{
    clock.setLookahead (wetDelay());
}

// The change is heard on the line, also when something after the grains adds a delay. A loop has to begin on the
// line itself.
double GrainEngine::freezeLookahead() const
{
    return wantsFreeze && params.freezeLoops ? 0.0 : wetDelay();
}

void GrainEngine::startFreezeOnLine()
{
    if (! freezeWaits() || clock.sinceLine (freezeStep(), freezeLookahead()) > lateFreezeSeconds * config.sampleRate)
        return;
    params.freeze = wantsFreeze;
    updateTiming();
}

void GrainEngine::updateFreeze()
{
    if (panicking == Panic::emptying)
        return;
    startFreezeOnLine();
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

    if (params.freeze && recorder.canFreeze (historyForFreeze()))
    {
        frozenStretch = stretchDelay();
        frozenRoam = roamDelay();
        recorder.freeze();
        // So far the held buffer is the same as the live one, so grains go on from those already playing.
        for (auto& lane : lanes)
            lane.readsHeld = true;
    }

    if (! recorder.isFrozen())
        return;
    if (recorder.isLooping() && params.freezeLoops)
    {
        // A shorter part is the end of the one that plays. For a longer one, the sound is already gone.
        const double bar = clock.quartersPerBar();
        if (params.freezeLength.inQuarters (bar) < loopedLength.inQuarters (bar) && recorder.canChangeLoop())
            startLoop();
        return;
    }
    if (recorder.isLooping() == params.freezeLoops)
        return;
    if (params.freezeLoops && recorder.canStartLoop())
        startLoop();
    else if (! params.freezeLoops && recorder.canChangeLoop())
    {
        frozenStretch = stretchDelay();
        frozenRoam = roamDelay();
        std::int64_t end = recorder.heldTime();
        for (const auto& g : grains)
            if (readsHeld (g))
                end = std::max (end, g.startTime + g.length);
        recorder.stopLoop (end - recorder.heldTime());
    }
    updateTiming();
}

// What has to be recorded before FREEZE can begin.
std::int64_t GrainEngine::historyForFreeze() const
{
    return std::max ({ static_cast<std::int64_t> (grainDelay()), static_cast<std::int64_t> (longestLength()),
                       params.freezeLoops ? loopLength() + recorder.fadeLength() : std::int64_t { 0 } });
}

// FREEZE may have to wait for more sound, for the last grain of the freeze before or for a crossfade. A segment ends there, so the
// moment does not depend on the host's buffer size.
int GrainEngine::untilFreezeCanChange() const
{
    std::int64_t left = maxSegment;
    if (recorder.isReleased())
    {
        for (const auto& g : grains)
            if (g.active() && g.readsHeld)
                left = std::min (left, static_cast<std::int64_t> (g.fadeRemaining > 0 ? std::min (g.fadeRemaining, g.length - g.age) : g.length - g.age));
    }
    else if (recorder.isFrozen() && ! (recorder.isLooping() ? recorder.canChangeLoop() : recorder.canStartLoop()))
        left = recorder.untilLoopCanChange();
    else if (params.freeze && ! recorder.isFrozen())
        left = recorder.untilHistory (historyForFreeze());
    return static_cast<int> (std::clamp<std::int64_t> (left, 1, maxSegment));
}

void GrainEngine::startLoop()
{
    recorder.startLoop (loopLength());
    loopedLength = params.freezeLength;
}

// The chosen length, or half of it and so on when that is too long to keep. More than a bar is also halved while
// less than that has been recorded, so FREEZE never waits for more than a bar.
std::int64_t GrainEngine::loopLength() const
{
    const double bar = clock.quartersPerBar() / clock.quartersPerSample();
    const auto recorded = static_cast<double> (recorder.now() - recorder.fadeLength());
    double length = halvedToFit (params.freezeLength.inQuarters (clock.quartersPerBar()), static_cast<double> (recorder.capacity() / 2));
    while (length > recorded && length > bar * (1.0 + 1.0e-6))
        length *= 0.5;
    return std::llround (length);
}

// How much the grains differ in length, in octaves. In SYNC only JITTER itself does that, because TEXTURE keeps
// the lengths in time.
float GrainEngine::lengthJitter() const { return params.sync ? ownJitter : jitter; }

// Some grains get longer, up to twice.
int GrainEngine::longestLength() const
{
    const auto most = static_cast<double> (std::max<std::int64_t> (recorder.capacity(), 4) / 2);
    return static_cast<int> (std::min (grainLength * std::exp2 (static_cast<double> (lengthJitter())), most));
}

// How far STRETCH has fallen behind the present, in samples. A frozen sound does not move, so
// it stays where STRETCH had brought it.
double GrainEngine::stretchDelay() const
{
    if (holds() && recorder.isFrozen())
        return frozenStretch;
    if (stretch <= 0.0f)
        return 0.0;
    const double amount = static_cast<double> (stretch);
    if (! params.sync)
        return amount * stretchTime;
    const double window = params.stretchNote.inQuarters (clock.quartersPerBar()) * octaves (modulation.returns);
    if (! (window > 0.01 && window < 1.0e6))
        return 0.0;
    const double at = clock.songPosition (wetDelay() + 1.0);
    return amount * (at - std::floor (at / window) * window) / clock.quartersPerSample();
}

// Where the last grain searched, the next one will most likely search too. This does a part of that work ahead, or
// it would all fall into one small buffer.
void GrainEngine::prepareSearch()
{
    if (lastSearch < 0 || recorder.isFrozen() || isOrbiting() || panicking != Panic::none || recorder.now() - lastSearch > furthestSearch)
        return grainsAhead.clear();
    auto coming = scheduler;
    const int distance = params.sync ? clock.distance (furthestSearch) : coming.advance (furthestSearch);
    if (distance >= furthestSearch)
        return;
    const int coarse = std::max (1, static_cast<int> (config.sampleRate / continueRate));
    const double most = std::min (continueSpanSeconds * config.sampleRate, static_cast<double> (longestLength()));
    grainsAhead.prepare (grains, recorder.source (false), recorder.now(), recorder.now() + distance, coarse, static_cast<int> (most / coarse), -1, 1 + (distance - 1) / modulationInterval);
}

// Looks for the start between earliest and latest where a grain goes on best from everything its lane is
// already playing. The rest of those grains is worked out ahead, with their windows, and compared in stereo.
GrainEngine::Continuation GrainEngine::continuation (std::int64_t wanted, std::int64_t earliest, std::int64_t latest, int length, int satellite, double spanSeconds)
{
    const auto first = std::clamp (wanted, earliest, latest);
    const Continuation unmoved { .start = first };
    const bool held = recorder.isFrozen();
    const int coarse = std::max (1, static_cast<int> (config.sampleRate / continueRate));
    const double most = std::min ({ spanSeconds * config.sampleRate, static_cast<double> (length), static_cast<double> (grainTime() - latest) });
    int count = std::min (mostCompared, static_cast<int> (most / coarse));
    if (grainInterval < alignIntervalSeconds * config.sampleRate)
        return unmoved;

    if (count <= 0)
        return unmoved;
    // Frozen grains can go on from those that read the live recording, and the other way round.
    count = grainsAhead.finish (grains, recorder.source (false), recorder.source (true), recorder.now(), recorder.heldTime(), coarse, count, satellite);
    lastSearch = recorder.now();
    const auto &playedLeft = grainsAhead.left, &playedRight = grainsAhead.right, &envelope = grainsAhead.envelope;
    if (count * coarse < static_cast<int> (shortestSpanSeconds * config.sampleRate))
        return unmoved;
    float playedEnergy = 1.0e-9f;
    for (std::size_t k = 0; k < static_cast<std::size_t> (count); ++k)
        if (envelope[k] > 1.0e-6f)
            playedEnergy += (playedLeft[k] * playedLeft[k] + playedRight[k] * playedRight[k]) / envelope[k];

    // Whole groups, so the compiler can use vector instructions. What is added counts for nothing, because nothing
    // plays there.
    constexpr int together = 4;
    count = (count + 2 * together - 1) / (2 * together) * (2 * together);
    // 1 where the new grain reads exactly what is playing.
    const auto compare = [&] (const float* left, const float* right, const float* power)
    {
        struct Sums { std::array<float, static_cast<std::size_t> (together)> product {}, energy {}; };
        std::array<Sums, 2> sums;
        for (std::size_t from = 0; from < static_cast<std::size_t> (count);)
            for (auto& [product, energy] : sums)
            {
                for (std::size_t i = 0; i < product.size(); ++i)
                    product[i] += playedLeft[from + i] * left[from + i] + playedRight[from + i] * right[from + i];
                for (std::size_t i = 0; i < energy.size(); ++i)
                    energy[i] += envelope[from + i] * power[from + i];
                from += product.size();
            }
        float product = 0.0f, energy = 0.0f;
        for (const auto& half : sums)
        {
            product = std::accumulate (half.product.begin(), half.product.end(), product);
            energy = std::accumulate (half.energy.begin(), half.energy.end(), energy);
        }
        return product / std::sqrt (playedEnergy * (energy + 1.0e-9f));
    };
    const auto& source = recorder.source (held);
    std::array<float, mostCandidates> left, right, power;
    const auto copy = [&] (std::int64_t from, int frames)
    {
        for (int i = 0; i < frames; ++i)
        {
            left[static_cast<std::size_t> (i)] = source.readLeft (from + i * coarse);
            right[static_cast<std::size_t> (i)] = source.readRight (from + i * coarse);
        }
        for (std::size_t i = 0; i < static_cast<std::size_t> (frames); ++i)
            power[i] = left[i] * left[i] + right[i] * right[i];
    };
    const auto likeness = [&] (std::int64_t start)
    {
        copy (start, count);
        return compare (left.data(), right.data(), power.data());
    };
    Continuation best { .start = first, .alike = likeness (first) };
    best.unmoved = best.alike;
    const auto consider = [&] (std::int64_t start, float value)
    {
        if (value > best.alike)
        {
            best.alike = value;
            best.start = start;
        }
    };
    const int candidates = std::min (mostCandidates - count, static_cast<int> ((latest - earliest) / coarse) + 1);
    copy (earliest, candidates - 1 + count);
    const auto check = [&] (int i) { consider (earliest + i * coarse, compare (left.data() + i, right.data() + i, power.data() + i)); };
    likenessSearch.find ({ playedLeft.data(), playedRight.data(), envelope.data(), count }, { left.data(), right.data(), power.data(), candidates },
                         best.alike * std::sqrt (playedEnergy), check);
    const auto centre = best.start;
    for (auto start = std::max (earliest, centre - coarse + 1); start <= std::min (latest, centre + coarse - 1); ++start)
        consider (start, likeness (start));
    best.found = true;
    return best;
}

// Without this, overlapping grains cancel each other and STRETCH sounds hollow.
std::int64_t GrainEngine::alignedStart (Lane& lane, std::int64_t wanted, int length, int satellite)
{
    const auto now = grainTime();
    const auto reach = static_cast<std::int64_t> (continueReachSeconds * config.sampleRate);
    const auto earliest = wanted - reach;
    const auto latest = std::min (wanted + reach, now - static_cast<std::int64_t> (shortestSpanSeconds * config.sampleRate) - 1);
    if (latest < wanted || earliest < now - static_cast<std::int64_t> (longestDelay()))
        return wanted;
    const auto best = continuation (wanted, earliest, latest, length, satellite, continueSpanSeconds);
    if (best.found)
        lane.flows += continueSmoothing * (std::clamp (best.alike, 0.0f, 1.0f) - lane.flows);
    return best.start;
}

// Frozen grains read the same short moment again and again. Started just anywhere they would cancel each
// other and blur the sound. This moves each one, so it goes on where the wave of the others is.
std::int64_t GrainEngine::alignedFrozenStart (Lane& lane, std::int64_t wanted, int length, int satellite)
{
    const auto end = recorder.heldTime();
    const auto reach = static_cast<std::int64_t> (frozenReachSeconds * config.sampleRate);
    const auto earliest = std::max (wanted - reach, end - recorder.heldHistory());
    const auto latest = std::min (wanted + reach, end - length);
    if (earliest > latest)
        return wanted;
    const bool repeats = spreadSeconds (true) <= 0.0;
    auto best = continuation (wanted, earliest, latest, length, satellite, repeats ? repeatSpanSeconds : continueSpanSeconds);
    if (! best.found)
    {
        lane.continues = 0.0f;
        return wanted;
    }
    // Slow synced grains repeat one moment exactly. That is their rhythm, so they move only where a sound that
    // clearly goes on would cancel itself.
    if (repeats && ! (best.alike > clearlyAlike && best.alike - best.unmoved > worthMoving))
        best = { .start = std::clamp (wanted, earliest, latest), .alike = best.unmoved };
    if (repeats)   // the level depends on more than the first moment
        best = continuation (best.start, best.start, best.start, length, satellite, 0.4 * length / config.sampleRate);
    lane.continues += continueSmoothing * (std::clamp (best.alike, 0.0f, 1.0f) - lane.continues);
    return best.start;
}

// Two satellites that play the same held note can cancel each other for seconds, because GAP sets their
// phase. Where the sound repeats clearly, this moves one by up to 12 ms, into phase with the inner one.
void GrainEngine::alignSatellite (Lane& lane, std::int64_t inner, std::int64_t wanted) const
{
    if (lane.searched >= 0 && recorder.now() - lane.searched < static_cast<std::int64_t> (alignPauseSeconds * config.sampleRate))
        return;
    lane.searched = recorder.now();
    const auto now = grainTime();
    const int reach = static_cast<int> (alignReachSeconds * config.sampleRate);
    const int span = static_cast<int> (2.0 * alignSpanSeconds * config.sampleRate);
    const int latest = static_cast<int> (std::min<std::int64_t> (reach, now - wanted));
    if (wanted - reach - span < now - static_cast<std::int64_t> (longestDelay()))
        return;

    // Both are compared over the time just before, which is always recorded.
    const int coarse = std::max (1, static_cast<int> (config.sampleRate / 6000.0));
    const auto& source = recorder.source (recorder.isFrozen());
    const auto likeness = [&] (int offset)
    {
        float product = 0.0f, energy = 1.0e-9f, other = 1.0e-9f;
        for (int i = -span; i < 0; i += coarse)
        {
            const float first = source.readLeft (inner + i) + source.readRight (inner + i);
            const float second = source.readLeft (wanted + offset + i) + source.readRight (wanted + offset + i);
            product += first * second;
            energy += first * first;
            other += second * second;
        }
        return product / std::sqrt (energy * other);
    };
    int best = std::min (lane.offset, latest);
    const float current = likeness (best);
    float most = current;
    for (int offset = -reach; offset <= latest; offset += coarse)
        if (const float value = likeness (offset); value > most)
        {
            most = value;
            best = offset;
        }
    const bool moves = most > clearlyAlike && most - current > worthMoving;
    if (moves)
        lane.offset = best;
    lane.alike = std::clamp (moves ? most : current, 0.0f, 1.0f);
}

// How well grains go on from each other, over all lanes in use. 1 when they simply read the same moment.
float GrainEngine::likenessOfGrains() const
{
    const bool frozen = recorder.isFrozen() && holds();
    if (! readsOneMoment())
        return frozen ? 0.0f : 1.0f;
    const auto of = [&] (const Lane& lane) { return frozen ? lane.continues : lane.flows; };
    return isOrbiting() ? (of (lanes[0]) + of (lanes[1]) + of (lanes[2])) / 3.0f : of (lanes[0]);
}

float GrainEngine::gainFor (const Shift& shift) const
{
    const auto density = static_cast<float> (overlap);
    if (shift.satellite >= 0)
    {
        const bool together = playsTogether();
        const float gain = gainForSatellites (together ? orbit::numSatellites * density : density, gap / config.sampleRate,
                                              0.5f * (lanes[1].alike + lanes[2].alike), unrelatedSeconds(), reverse, holds(), likenessOfGrains());
        // Three grains at once are no louder than one at a time.
        return together ? std::min (gain, 1.0f / std::numbers::sqrt3_v<float>) : gain;
    }
    if (recorder.isFrozen() && holds())
        return gainForOverlap (density, 0.0, reverse, true, likenessOfGrains());
    return gainForOverlap (density, unrelatedSeconds() + shift.spreadSeconds, reverse, false, likenessOfGrains());
}

void GrainEngine::startGrain()
{
    const bool isSilent = panicking == Panic::emptying;
    // Always draw the same number of values, so one control never reshuffles the others.
    Draw draw {};
    for (float* value : { &draw.timing, &draw.place, &draw.side, &draw.direction, &draw.duration, &draw.loudness })
        *value = random.next();
    if (params.sync)
        clock.grainStarted();
    else
        scheduler.grainStarted (jitter, draw.timing);
    if (isSilent)
        return;

    if (playsTogether())
        for (int i = 0; i < orbit::numSatellites; ++i)
            playGrain (draw, { .delay = i * gap, .satellite = i });
    else
        playGrain (draw, nextShift());
}

void GrainEngine::playGrain (const Draw& draw, const Shift& shift)
{
    const auto slot = std::find_if (grains.begin(), grains.end(), [] (const Grain& g) { return ! g.active(); });
    if (slot == grains.end())
        return;

    const float place = draw.place;
    auto& lane = lanes[static_cast<std::size_t> (std::max (0, shift.satellite))];
    const bool frozen = recorder.isFrozen() && holds();
    const bool reversed = draw.direction < reverse;
    int length = grainLength;
    double further = (spreadSeconds (frozen) * config.sampleRate + (params.sync ? 0.0 : range)) * static_cast<double> (place);
    if (params.sync)
    {
        // Whole steps, so what TEXTURE brings back stays in time. A frozen sound keeps its fine spread.
        if (! frozen)
            further = std::floor (static_cast<double> (place) * (1.0 + textureSteps * static_cast<double> (texture) * (grainInterval / rangeStep) + rangeSteps())) * rangeStep;
        else if (range >= 1.0)
            further += std::floor (static_cast<double> (place) * (1.0 + rangeSteps())) * rangeStep;
    }
    if (const float uneven = lengthJitter(); uneven > 0.0f)
        length = std::clamp (static_cast<int> (grainLength * std::exp2 (static_cast<double> (uneven * (2.0f * draw.duration - 1.0f)))),
                             2, std::max (2, longestLength()));

    // Many backwards grains at even distances cancel a held note. A little spread prevents that.
    if (reversed)
        further = std::max (further, reverseSpreadSeconds * std::clamp ((overlap - 3.0) / 3.0, 0.0, 1.0)
                                       * config.sampleRate * static_cast<double> (place));

    // REVERSE makes room for its grains. DRIFT reads forwards where there is none.
    const double stretched = stretchDelay() + roamDelay();
    const double shortest = reversed || frozen ? length : 0.0;
    const double furthest = longestDelay() - (reversed && ! frozen ? length : 0.0);
    const double delay = std::max (shortest, std::min (std::max (shortest, grainDelay() + stretched + shift.delay) + further, furthest));
    const float side = spread * (2.0f * draw.side - 1.0f);

    *slot = Grain {};
    slot->startTime = grainTime() - static_cast<std::int64_t> (std::llround (delay));
    slot->length = length;
    slot->peak = windowPeak (shape, length * 1000.0 / config.sampleRate);
    slot->readsHeld = recorder.isFrozen();
    slot->satellite = shift.satellite;
    // The end of its excerpt has to be recorded before a grain can start there, and its start must not be
    // overwritten before the grain gets to it.
    slot->backwards = (reversed || shift.backwards) && delay >= length && (frozen || delay + length <= longestDelay());
    if (readsOneMoment() && ! slot->backwards && frozen)
    {
        if (reach < 1.0)
            slot->startTime = alignedFrozenStart (lane, slot->startTime, length, shift.satellite);
    }
    else if (readsOneMoment() && ! slot->backwards)
    {
        // The four readings of DRIFT are separate, so there is no one wave to continue.
        const bool roams = ! params.sync && roam > 0.0f && stretched != lane.stretch;
        const bool moves = (stretched > lane.stretch || roams) && reach < 1.0;
        if (stretched <= 0.0 || stretched == lane.stretch)   // all read the same moment
            lane.flows = 1.0f;
        if (moves)
            slot->startTime = alignedStart (lane, slot->startTime, length, shift.satellite);
        else if (shift.satellite > 0 && ! frozen && stretched == 0.0)
        {
            alignSatellite (lane, grainTime() - std::llround (std::min (grainDelay(), furthest)), slot->startTime);
            slot->startTime = std::min (slot->startTime + lane.offset, grainTime());
        }
    }
    lane.stretch = stretched;
    if (! (frozen && slot->backwards))
    {
        lane.start = slot->startTime;
        lane.began = slot->backwards ? -1 : recorder.now();
        lane.readsHeld = recorder.isFrozen();
    }
    const float gain = variedLevel (jitter, draw.loudness) * gainFor (shift);
    slot->gainLeft = gain * std::sqrt (1.0f - side);
    slot->gainRight = gain * std::sqrt (1.0f + side);
    ++started;
    reportGrain (delay, side + (shift.satellite >= 0 ? satellites[static_cast<std::size_t> (shift.satellite)].pan : 0.0f), length,
                 1.0f - textureLevels * jitter * draw.loudness, slot->backwards);
}

// Grains of the engine itself are plain. Those of AFTERIMAGE follow rules of their own.
void GrainEngine::reportGrain (double delay, float place, int length, float level, bool backwards, bool isPlain)
{
    if (feed == nullptr || ! (feed->wantsData() || feed->wantsGrains()))
        return;
    const double added = recorder.isFrozen() && holds() ? 0.0 : wetDelay();
    const GrainEvent event { static_cast<float> ((delay + added) / config.sampleRate), width * place * (1.0f - std::abs (pan)) + pan,
                             static_cast<float> (length / config.sampleRate), level, backwards, ! isPlain };
    if (! transpose.isLate() && numToShow == 0)
        return feed->grainStarted (event, isPlain);
    // PITCH lets it be heard later, so it is seen later.
    if (numToShow == grainsToShow.size())
        showGrain();
    grainsToShow[(firstToShow + numToShow++) % grainsToShow.size()] = { event, isPlain, shownUntil + static_cast<std::int64_t> (lateForPitch()) };
}

void GrainEngine::showGrain()
{
    const auto& next = grainsToShow[firstToShow];
    feed->grainStarted (next.event, next.isPlain);
    firstToShow = (firstToShow + 1) % grainsToShow.size();
    --numToShow;
}

void GrainEngine::showGrains (int numSamples)
{
    shownUntil += numSamples;
    while (numToShow > 0 && grainsToShow[firstToShow].at <= shownUntil)
        showGrain();
}

void GrainEngine::reportValues()
{
    if (feed == nullptr)
        return;
    // Even while the picture is closed, so that it opens with the right ones.
    feed->setValues ({ config.sampleRate, effectiveSizeMs(), static_cast<float> (overlap), texture, wetAmount,
                       params.pitchSemitones, holds(), stretch });
    const double start = std::min (grainDelay() + stretchDelay() + roamDelay(), longestDelay()) + (holds() ? 0.0 : wetDelay());
    const double fromTexture = params.sync ? textureStepsBack (texture) * grainInterval : textureSeconds (texture) * config.sampleRate;
    feed->setZone ({ static_cast<float> (start / config.sampleRate), static_cast<float> ((fromTexture + range) / config.sampleRate),
                     static_cast<float> (1.0 / (clock.quartersPerSample() * config.sampleRate)) });
    feed->setSize (effectiveSizeMs(), static_cast<float> (overlap));
    feed->setLevel (wetPeak);
}

void GrainEngine::reportAlgorithm()
{
    const auto fraction = [] (double cycles) { return static_cast<float> (cycles - std::floor (cycles)); };
    auto& now = nowPlaying;
    now.algorithm = static_cast<float> (params.algorithm);
    now.orbitCycle = fraction (orbitCycles (0.0));
    now.orbitRadius = radius;
    now.orbitGapSeconds = static_cast<float> (gap / config.sampleRate);
    now.resonance = static_cast<float> (params.orbit.resonance);
    now.tideCycle = fraction (tideMixer.cycles());
    const double start = std::min (grainDelay() + stretchDelay() + roamDelay(), longestDelay()) + (holds() ? 0.0 : wetDelay());
    const double cycles = params.sync ? driftTurns.cycles (clock.songPosition (0.0), turnOf (params.drift.rateNote)) : driftPhase.cycles();
    for (std::size_t i = 0; i < now.delays.size(); ++i)
    {
        const auto current = drift::currentAt (static_cast<int> (i), cycles, wander, params.sync);
        now.delays[i] = static_cast<float> ((start + current.place * reach) / config.sampleRate);
        now.speeds[i] = static_cast<float> (current.slope * reach * driftCycles);
    }
    now.driftCycles = static_cast<float> (params.sync ? cycles - 2.0 * std::floor (0.5 * cycles) : cycles);
    now.reachSeconds = static_cast<float> (reach / config.sampleRate);
    for (std::size_t i = 0; i < now.lfoCycles.size(); ++i)
    {
        const double lfo = params.sync || isLiving (params.lfos[i].shape) ? lfoCycles (i, 0.0) : phases[i].cyclesSinceReset();
        now.lfoCycles[i] = fraction (lfo);
        now.lfoTurns[i] = static_cast<float> (std::floor (lfo));
        now.lfoValues[i] = params.lfos[i].depth * lfoValue (params.lfos[i], i, lfoCycles (i, 1.0));
    }
    feed->setAlgorithm (now);
}

void GrainEngine::reportFx()
{
    if (! feed->wantsFx())
    {
        isMeasuring = false;
        return;
    }
    if (! std::exchange (isMeasuring, true))
        meter.reset();   // it still holds the sound from when the picture was last open
    auto& now = fxNow;
    now.recastAmount = fxValues.recast.amount;
    now.recastNotes = static_cast<float> (fxValues.recast.notes);
    now.recastBright = fxValues.recast.bright;
    now.siftAmount = fxValues.sift.amount;
    now.siftTilt = fxValues.sift.tilt;
    now.smearAmount = fxValues.smear.amount;
    now.smearSeconds = static_cast<float> (fxValues.smear.seconds);
    now.auroraWidth = fxValues.aurora.width;
    now.auroraRate = fxValues.aurora.rate;
    now.combHz = static_cast<float> (fxValues.comb.hz);
    now.combSeconds = static_cast<float> (fxValues.comb.seconds);
    now.combAmount = fxValues.comb.amount;
    const double cycles = clock.songPosition (0.0) / turnOf (params.sink.cycle);
    now.sinkCycle = static_cast<float> (cycles - std::floor (cycles));
    now.sinkSemitones = fxValues.sink.semitones;
    now.sinkSeconds = static_cast<float> (fxValues.sink.seconds);
    now.levels = meter.levels();
    now.recastPitch = now.recastLevel = {};
    effects.report (now);
    feed->setFx (now);
}

void GrainEngine::reportHeard()
{
    if (! isHearing)
        return;
    heardNow.grains = grainMeter.levels();
    for (std::size_t i = 0; i < satelliteMeters.size(); ++i)
        heardNow.satellites[i] = isOrbiting() ? satelliteMeters[i].levels() : fx::noBands;
    heardNow.images = afterimageMixer.forms();
    feed->setHeard (heardNow);
}

// The waveform in ADV shows what the grains can read: the recording, or the bar that repeats. A held moment
// stands still.
void GrainEngine::reportRecorded (int numSamples)
{
    if (feed == nullptr || (recorder.isFrozen() && ! recorder.isLooping()))
        return;
    const auto& source = recorder.source (recorder.isFrozen());
    const auto first = grainTime() - numSamples;
    for (int i = 0; i < numSamples; ++i)
    {
        peak = std::max ({ peak, std::abs (source.readLeft (first + i)), std::abs (source.readRight (first + i)) });
        if (--untilPeak <= 0)
        {
            untilPeak = static_cast<int> (config.sampleRate / VisualFeed::peaksPerSecond);
            feed->addPeak (std::exchange (peak, 0.0f));
        }
    }
}

// The dry and the processed sound add up in power, because they are different moments of the input. So the
// level stays the same halfway.
GrainEngine::MixGains GrainEngine::mixGains (float mix)
{
    if (! mixesBoth (mix))
        return { 1.0f - mix, mix };
    const float angle = 0.5f * std::numbers::pi_v<float> * mix;
    return { std::cos (angle), std::sin (angle) };
}

// What leaves now of the dry sound. The ring holds the longest wait, so the oldest is what PITCH needs.
GrainEngine::Waiting GrainEngine::waited (float lateShare) const
{
    if (lateShare >= 1.0f)
        return waiting[nextWaiting];
    const auto soon = nextWaiting + static_cast<std::size_t> (transpose.latency());
    const auto& a = waiting[soon >= waiting.size() ? soon - waiting.size() : soon];
    if (lateShare <= 0.0f)
        return a;
    const auto& b = waiting[nextWaiting];
    const auto between = [lateShare] (float x, float y) { return x + lateShare * (y - x); };
    return { { between (a.dry.left, b.dry.left), between (a.dry.right, b.dry.right) },
             { between (a.low.left, b.low.left), between (a.low.right, b.low.right) },
             { between (a.mix.dry, b.mix.dry), between (a.mix.wet, b.mix.wet) }, between (a.gain, b.gain) };
}

void GrainEngine::resume (const float* left, const float* right)
{
    const auto read = [this] (const float* samples, int i) { return std::isfinite (samples[i]) ? params.inGain * samples[i] : 0.0f; };
    const auto gains = mixGains (wetAmount);
    // CLEAN LOW goes on from before the pause too.
    cleanLow.begin();
    // What left the engine last has already passed MIX and OUT.
    const int size = static_cast<int> (waiting.size());
    const int leaving = mostLatency() - latency();
    nextWaiting = 0;
    for (int i = 0; i < mostLatency(); ++i)
    {
        const auto parts = cleanLow.isWorking() ? cleanLow.split (0, read (left, i), read (right, i)) : CleanLow::Parts { {}, { read (left, i), read (right, i) }, {} };
        if (i >= leaving && i < leaving + outLimiter.latency())
        {
            float l = params.outGain * (gains.dry * parts.dry.left + parts.low.left), r = params.outGain * (gains.dry * parts.dry.right + parts.low.right);
            outLimiter.process (l, r, params.inGain > 1.0f || params.outGain > 1.0f || mixesBoth (wetAmount) || cleanLow.isWorking());
        }
        if (const int place = i - (mostLatency() - size); place >= 0)
            waiting[static_cast<std::size_t> (place)] = { parts.dry, parts.low, gains, params.outGain };
    }
}

void GrainEngine::process (const float* const* input, int numInputs,
                           float* const* output, int numOutputs, int numSamples)
{
    if (std::exchange (isHearing, feed != nullptr && feed->wantsGrains()) != isHearing && isHearing)
    {
        grainMeter.reset();   // they still hold the sound from when ADV was last open
        for (auto& m : satelliteMeters)
            m.reset();
    }
    // Split at every grain start, so the result does not depend on the host's buffer size.
    for (int offset = 0; offset < numSamples;)
    {
        if (panicking == Panic::fading && fadeLeft == 0)
            emptyAll();
        updateLookahead();
        const bool grainIsDue = params.sync ? clock.isDue() : scheduler.isDue();
        followSong();
        if (untilModulation == 0 || grainIsDue)
            updateModulation();
        if (untilModulation == 0)
        {
            untilModulation = modulationInterval;
            isTick = true;
            moveSatellites();
            moveAfterimage();
            haloMixer.advance();
            tideMixer.advance (tideCycles());
            updateFx();
            updateLookahead();   // TIDE, SIFT or SMEAR may have started or stopped
        }
        updateFreeze();
        if (std::exchange (isTick, false) && ! grainIsDue)
            prepareSearch();
        int most = std::min ({ maxSegment, untilModulation, numSamples - offset });
        if (freezeWaits())
            most = std::min (most, clock.untilLine (freezeStep(), freezeLookahead()));
        most = std::min (most, untilFreezeCanChange());
        if (panicking == Panic::fading)
            most = std::min (most, fadeLeft);
        else if (panicking == Panic::emptying)
            most = static_cast<int> (std::min<std::int64_t> (most, recorder.untilClear()));
        int n = 0;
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
        for (auto* set : { &phases, &livingPhases })
            for (auto& phase : *set)
                phase.advance (n);
        driftPhase.advance (n);
        orbitPhase.advance (n);
        tidePhase.advance (n);
        afterimagePhase.advance (n);
        roamPhase.advance (n);
        untilModulation -= n;
        stretchTime = std::fmod (stretchTime + n, static_cast<double> (params.stretchMs) * octaves (modulation.returns) * config.sampleRate / 1000.0);
        processSegment (input, numInputs, output, numOutputs, offset, n);
        showGrains (n);
        offset += n;
    }
    reportValues();
    if (feed != nullptr)
    {
        reportAlgorithm();
        reportFx();
        reportHeard();
        feed->setModulation (modulation);
        feed->setSatellites (satellites);
        feed->setImages (afterimageMixer.pictures());
    }
}

void GrainEngine::processSegment (const float* const* input, int numInputs,
                                  float* const* output, int numOutputs, int offset, int numSamples)
{
    const float* rawLeft = input[0] + offset;
    const float* rawRight = input[numInputs > 1 ? 1 : 0] + offset;
    CleanLow::Pair dry[maxSegment], low[maxSegment];
    cleanLow.begin();
    const bool keepsLows = cleanLow.isWorking();
    for (int i = 0; i < numSamples; ++i)
    {
        float returnedLeft = 0.0f, returnedRight = 0.0f;
        memory.read (i, returnedLeft, returnedRight);
        const float gain = inGain.next();
        dry[i] = { std::isfinite (rawLeft[i]) ? gain * rawLeft[i] : 0.0f, std::isfinite (rawRight[i]) ? gain * rawRight[i] : 0.0f };
        auto grainsHear = dry[i];
        if (keepsLows)
        {
            const auto parts = cleanLow.split (i, dry[i].left, dry[i].right);
            grainsHear = parts.grains;
            dry[i] = parts.dry;
            low[i] = parts.low;
        }
        recorder.write (grainsHear.left + returnedLeft, grainsHear.right + returnedRight);
    }
    recorder.catchUp (numSamples);
    if (panicking == Panic::emptying && ! recorder.clearMore (numSamples))
        panicking = Panic::none;
    reportRecorded (numSamples);

    float wetLeft[maxSegment] {}, wetRight[maxSegment] {}, mono[maxSegment];
    // With TIDE, SIFT and SMEAR the grains start early, so MEMORY has to record them later to stay in time.
    const auto remember = [&] (const float* grainsLeft, const float* grainsRight)
    {
        float lateLeft[maxSegment], lateRight[maxSegment];
        const bool late = tideMixer.isEngaged();
        if (late)
            tideMixer.makeLate (grainsLeft, grainsRight, lateLeft, lateRight, numSamples);
        const float* left = late ? lateLeft : grainsLeft;
        const float* right = late ? lateRight : grainsRight;
        float laterLeft[maxSegment], laterRight[maxSegment];
        const bool later = lateGrains.process (left, right, laterLeft, laterRight, effects.latency(), numSamples);
        memory.process (later ? laterLeft : left, later ? laterRight : right, wetLeft, wetRight, numSamples);
    };
    if (isOrbiting() || orbitTail > 0)
    {
        float left[orbit::numSatellites][maxSegment] {}, right[orbit::numSatellites][maxSegment] {};
        orbitTail = std::max (0, orbitTail - numSamples);
        for (auto& grain : grains)
        {
            if (! grain.active())
                continue;
            const int i = grain.satellite;
            if (i >= 0)
                orbitTail = static_cast<int> (orbitTailSeconds * config.sampleRate);
            grain.render (recorder.source (grain.readsHeld), i < 0 ? wetLeft : left[i], i < 0 ? wetRight : right[i], numSamples);
        }
        // MEMORY records the grains before they are placed, so what returns does not lean to one side.
        float grainsLeft[maxSegment], grainsRight[maxSegment];
        for (int i = 0; i < numSamples; ++i)
        {
            grainsLeft[i] = wetLeft[i] + left[0][i] + left[1][i] + left[2][i];
            grainsRight[i] = wetRight[i] + right[0][i] + right[1][i] + right[2][i];
        }
        for (int i = 0; i < orbit::numSatellites; ++i)
            orbitMixer.add (i, left[i], right[i], wetLeft, wetRight, numSamples);
        if (isHearing)
            for (int i = 0; i < orbit::numSatellites; ++i)
                satelliteMeters[static_cast<std::size_t> (i)].add (left[i], right[i], numSamples);
        remember (grainsLeft, grainsRight);
    }
    else
    {
        for (auto& grain : grains)
            if (grain.active())
                grain.render (recorder.source (grain.readsHeld), wetLeft, wetRight, numSamples);
        remember (wetLeft, wetRight);
    }
    if (isHearing)
        grainMeter.add (wetLeft, wetRight, numSamples);
    haloMixer.process (wetLeft, wetRight, numSamples);
    tideMixer.process (wetLeft, wetRight, numSamples);
    afterimageMixer.process (wetLeft, wetRight, numSamples);
    float lateShare[maxSegment];
    transpose.process (wetLeft, wetRight, lateShare, numSamples);
    // How long a sound can be on its way here.
    const int underway = 1 + limiter.latency() + (transpose.isEngaged() ? transpose.latency() : 0);
    effects.process (wetLeft, wetRight, numSamples, feed != nullptr && feed->wantsFx() ? &meter : nullptr);
    field.process (wetLeft, wetRight, numSamples);
    if (keepsLows)
        for (int i = 0; i < numSamples; ++i)
            cleanLow.cut (i, lateShare[i] >= 0.5f, wetLeft[i], wetRight[i]);
    if (panicking == Panic::fading)
        for (int i = 0; i < numSamples; ++i)
        {
            const float gain = static_cast<float> (--fadeLeft) / static_cast<float> (fadeLength);
            wetLeft[i] *= gain;
            wetRight[i] *= gain;
        }

    if (params.inGain > 1.0f || params.outGain > 1.0f)
        boostLeft = static_cast<int> (mixRampSeconds * config.sampleRate) + underway;
    for (int i = 0; i < numSamples; ++i)
    {
        const bool boosts = boostLeft > 0;
        boostLeft = std::max (0, boostLeft - 1);
        limiter.process (wetLeft[i], wetRight[i]);
        wetPeak = std::max ({ wetPeak * peakDecay, std::abs (wetLeft[i]), std::abs (wetRight[i]) });
        // The dry sound waits for the limiter of the processed one, and MIX and OUT wait with it, so they stay in
        // time with the song.
        const float wetNow = mix.next();
        if (mixesBoth (wetNow) || (keepsLows && cleanLow.isHeard (i)))
            boostLeft = std::max (boostLeft, underway);
        if (std::exchange (lastMix, wetNow) != wetNow)
            lastGains = mixGains (wetNow);
        const auto now = waited (lateShare[i]);
        waiting[nextWaiting] = { dry[i], low[i], lastGains, outGain.next() };
        nextWaiting = nextWaiting + 1 == waiting.size() ? 0 : nextWaiting + 1;
        float left = now.gain * (now.mix.dry * now.dry.left + now.low.left + now.mix.wet * wetLeft[i]);
        float right = now.gain * (now.mix.dry * now.dry.right + now.low.right + now.mix.wet * wetRight[i]);
        outLimiter.process (left, right, boosts);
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

double GrainEngine::tailSeconds() const
{
    const double window = (params.sync ? params.stretchNote.inQuarters (clock.quartersPerBar()) / clock.quartersPerSample() / config.sampleRate
                                       : params.stretchMs / 1000.0) * octaves (modulation.returns);
    const double spread = params.sync ? textureSteps * texture * grainInterval / config.sampleRate : textureSeconds (texture);
    const double wanders = (range + longestRoam()) / config.sampleRate;
    const double furthest = std::min ((effectivePositionMs() + effectiveReachMs()) / 1000.0 + (orbit::numSatellites - 1) * gap / config.sampleRate + stretch * window + spread + wanders, longestDelay() / config.sampleRate);
    // Enough passes through MEMORY to fall by 60 dB. Every pass takes one delay and one grain.
    const double once = furthest + longestLength() / config.sampleRate;
    const double passes = std::max (1.0, std::log (0.001) / std::log (static_cast<double> (std::clamp (MemoryLoop::mostReturned * returned, 1.0e-6f, 0.99f))));
    // A released sound goes on until its line.
    const double waits = params.freeze && freezeWaits() ? freezeStep() / clock.quartersPerSample() / config.sampleRate : 0.0;
    return std::min (once * passes, std::max (once, longestTailSeconds)) + waits + 0.5 + (haloMixer.isWorking() ? haloMixer.tailSeconds() : 0.0) + tideMixer.tailSeconds() + std::min (afterimageMixer.tailSeconds(), longestTailSeconds) + std::min (effects.tailSeconds(), longestTailSeconds)
         + (transpose.isEngaged() ? transpose.latency() / config.sampleRate : 0.0);
}

float GrainEngine::effectiveReachMs() const { return static_cast<float> (reach * 1000.0 / config.sampleRate); }

float GrainEngine::effectivePositionMs() const
{
    const double added = holds() ? 0.0 : wetDelay();
    return static_cast<float> ((grainDelay() + added) * 1000.0 / config.sampleRate);
}

} // namespace nebula
