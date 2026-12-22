#include "GrainEngine.h"

#include <algorithm>
#include <cmath>

namespace nebula
{

namespace
{
// Frozen grains that all start at the same place sound like a buzz at the grain rate.
constexpr double freezeSpreadSeconds = 0.08;
// Between two passes of a repeated bar.
constexpr double loopFadeSeconds = 0.02;
// SYNC starts fewer grains than asked, still on the grid, before it goes over this overlap.
constexpr double mostSyncedOverlap = 64.0;
constexpr double mixRampSeconds = 0.02;
// Grains reading further apart than about this no longer add up like copies. Bass takes longer and noise
// less, so this is a middle value, chosen on recordings of guitars and ambient sound.
constexpr double relatedSeconds = 0.002;
// How far back TEXTURE spreads the grains: gently at first, then up to 1.5 seconds.
constexpr double textureSpreadSeconds = 0.3;
constexpr double textureExtraSeconds = 1.2;
constexpr double textureSteps = 4.0;     // in SYNC it goes back by whole steps instead
constexpr float textureLevels = 0.7f;    // how much quieter some grains get
constexpr double reverseSpreadSeconds = 0.02;
constexpr double alignReachSeconds = 0.012;
constexpr double alignSpanSeconds = 0.02;
constexpr double frozenReachSeconds = 0.02;
constexpr double frozenSpanSeconds = 0.03;
constexpr double shortestSpanSeconds = 0.008;
constexpr double alignIntervalSeconds = 0.005;   // grains closer than this are not aligned, to save CPU
constexpr float mostStretch = 0.9f;
constexpr double longestTailSeconds = 60.0;
constexpr double alignPauseSeconds = 0.02;        // a satellite looks for its phase this often at most
constexpr float clearlyAlike = 0.7f;              // it moves only for a sound that repeats this well,
constexpr float worthMoving = 0.2f;               // and only when that helps this much
constexpr double orbitTailSeconds = 0.1;
constexpr float alignedTexture = 0.1f;   // above this, grains are meant to be unrelated

double textureSpread (float texture)
{
    const double t = static_cast<double> (texture);
    return t * (textureSpreadSeconds + textureExtraSeconds * t);
}

// How unrelated TEXTURE makes the grains, for their level. In SYNC, the share of grains that stay on
// the same step is still related.
double levelSpread (float texture, bool sync)
{
    return sync ? relatedSeconds * std::log (1.0 + textureSteps * static_cast<double> (texture)) : textureSpread (texture);
}
// DRIFT moves into the past more slowly than time passes, so the reading as a whole still goes forwards.
// With REVERSE it may go backwards, up to normal speed.
constexpr double fastestDrift = 0.9;
constexpr double fastestReverseDrift = 2.0;

float limit (float value, float low, float high, float fallback)
{
    return std::isfinite (value) ? std::clamp (value, low, high) : fallback;
}

// Grains reading the same moment in the same direction add up in level; unrelated grains add up in power.
// SHAPE does not matter here, because it keeps the mean and the energy of the window.
float gainForOverlap (float overlap, double spreadSeconds, float reverse, bool frozen, float continues = 0.0f)
{
    const float related = frozen ? (1.0f - reverse) * continues : (1.0f - reverse) * static_cast<float> (std::exp (-spreadSeconds / relatedSeconds));
    const float sumOfRelated = 0.5f * overlap;                  // mean of a Hann window
    const float sumOfUnrelated = std::sqrt (0.375f * overlap);  // mean square of a Hann window
    return 1.0f / std::max (1.0f, sumOfUnrelated + related * (sumOfRelated - sumOfUnrelated));
}

// Three satellites, each reading at its own moment. Those that read far apart add up in power, unless the
// sound is alike there, as in a held note. The grains of one satellite may be related in any case.
float gainForSatellites (float overlap, double gapSeconds, float alike, double spreadSeconds, float reverse, bool frozen, float continues)
{
    const float related = frozen ? (1.0f - reverse) * continues : (1.0f - reverse) * static_cast<float> (std::exp (-spreadSeconds / relatedSeconds));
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
    clock.prepare (config.sampleRate);
    recorder.prepare (static_cast<std::size_t> (std::ceil (config.bufferSeconds * config.sampleRate)), static_cast<int> (loopFadeSeconds * config.sampleRate));
    grains.assign (static_cast<std::size_t> (std::max (1, config.maxGrains)), Grain {});
    transpose.prepare (config.sampleRate, maxSegment);
    limiter.prepare (config.sampleRate);
    memory.prepare (config.sampleRate);
    orbitMixer.prepare (config.sampleRate);
    haloMixer.prepare (config.sampleRate);
    tideMixer.prepare (config.sampleRate);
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
    orbitPhase.reset();
    tidePhase.reset();
    voidPhase.reset();
    orbitMixer.reset();
    orbitTail = 0;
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
    memory.reset();
    haloMixer.reset();
    tideMixer.reset();
    stretchTime = 0.0;
    lanes.fill ({});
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
    params.freezeLoops = p.freezeLoops;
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
    driftPhase.setCyclesPerSample (params.drift.rateHz / config.sampleRate);
    params.orbit = p.orbit;
    params.orbit.radius = limit (p.orbit.radius, 0.0f, 1.0f, defaults.orbit.radius);
    params.orbit.rateHz = limit (p.orbit.rateHz, 0.001f, 20.0f, defaults.orbit.rateHz);
    params.orbit.gapMs = limit (p.orbit.gapMs, 0.0f, 120000.0f, defaults.orbit.gapMs);
    params.orbit.resonance = std::clamp (p.orbit.resonance, Resonance::oneOneOne, Resonance::twoThreeFour);
    orbitPhase.setCyclesPerSample (params.orbit.rateHz / orbit::turnsPerCycle / config.sampleRate);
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
    tidePhase.setCyclesPerSample (params.tide.rateHz / config.sampleRate);
    params.voids = p.voids;
    params.voids.hollow = limit (p.voids.hollow, 0.0f, 1.0f, defaults.voids.hollow);
    params.voids.rim = limit (p.voids.rim, 0.0f, 1.0f, defaults.voids.rim);
    params.voids.rateHz = limit (p.voids.rateHz, 0.001f, 20.0f, defaults.voids.rateHz);
    params.voids.fallMs = limit (p.voids.fallMs, 0.0f, 120000.0f, defaults.voids.fallMs);
    voidPhase.setCyclesPerSample (params.voids.rateHz / config.sampleRate);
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
    // LFO on that same line. Grains also start early when something after them adds a delay.
    const double early = wetDelay();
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
    wetAmount = std::clamp (params.mix + modulation.mix, 0.0f, 1.0f);
    mix.setTarget (wetAmount);
    shape = std::clamp (params.shape + modulation.shape, -1.0f, 1.0f);
    reverse = std::clamp (params.reverse + modulation.reverse, 0.0f, 1.0f);
    stretch = std::clamp (params.stretch + modulation.stretch, 0.0f, mostStretch);
    returned = std::clamp (params.memory + modulation.memory, 0.0f, 1.0f);
    memory.set (returned, params.freeze);
    grainGain = gainForOverlap (static_cast<float> (overlap), levelSpread (texture, params.sync), reverse, holds());
    updateDrift();
    updateVoid();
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

void GrainEngine::updateVoid()
{
    hollow = 0.0f;
    if (params.algorithm != Algorithm::voids)
        return;
    const auto& v = params.voids;
    hollow = std::clamp (v.hollow + modulation.hollow, 0.0f, 1.0f);
    rim = std::clamp (v.rim + modulation.rim, 0.0f, 1.0f);
    const double scale = std::max (0.0, 1.0 + static_cast<double> (modulation.fall));
    const double longest = static_cast<double> (std::max<std::int64_t> (recorder.capacity(), 4)) / 4.0;
    fall = params.sync ? halvedToFit (v.fallNote.inQuarters (clock.quartersPerBar()) * std::round (4.0 * scale) / 4.0, longest)
                       : std::min (v.fallMs * scale * config.sampleRate / 1000.0, longest);
    // Like DRIFT: whole steps in SYNC, halved until one fits.
    fallStep = params.sync ? grainInterval : 0.0;
    while (fall >= 1.0 && fallStep > fall * (1.0 + 1.0e-6))
        fallStep *= 0.5;
}

double GrainEngine::voidCycles() const
{
    if (! params.sync)
        return voidPhase.cyclesSinceReset();
    return clock.songPosition (wetDelay() + 1.0) / std::max (0.01, params.voids.rateNote.inQuarters (clock.quartersPerBar()));
}

// Runs at fixed samples, so the result does not depend on the host's buffer size.
void GrainEngine::moveVoid()
{
    if (hollow <= 0.0f)
        return;
    voidCentre = voids::centreAt (voidCycles());
    const bool held = recorder.isFrozen() && holds();
    const float related = (1.0f - reverse) * (held ? frozenLikeness() : static_cast<float> (std::exp (-levelSpread (texture, params.sync) / relatedSeconds)));
    // Frozen grains are moved into phase with each other, so FALL does not make them less alike.
    voidGain = voids::evenGain (voids::Field::at (voidCentre, hollow, rim), static_cast<float> (overlap), related,
                                held ? 0.0 : fall / config.sampleRate, relatedSeconds);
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
    haloMixer.set (params.algorithm == Algorithm::halo, std::clamp (halo.glow + modulation.glow, 0.0f, 1.0f),
                   std::clamp (halo.diffuse + modulation.diffuse, 0.0f, 1.0f), static_cast<float> (std::clamp (seconds, 0.05, 60.0)),
                   std::clamp (halo.tint + modulation.tint, -1.0f, 1.0f));
}

void GrainEngine::updateTide()
{
    const auto& tide = params.tide;
    const double scale = std::max (0.0, 1.0 + static_cast<double> (modulation.flow));
    const double flow = params.sync ? halvedToFit (tide.flowNote.inQuarters (clock.quartersPerBar()) * std::round (4.0 * scale) / 4.0,
                                                   tide::mostFlowSeconds * config.sampleRate) / config.sampleRate
                                    : tide.flowMs * scale / 1000.0;
    // An LFO that passes through 0 must not switch TIDE off and on.
    const auto isMoved = [this] (ModTarget target)
    {
        return std::any_of (params.lfos.begin(), params.lfos.end(), [target] (const LfoParams& lfo) { return lfo.target == target && lfo.depth != 0.0f; });
    };
    const bool flows = params.sync ? tide.flowNote.inQuarters (clock.quartersPerBar()) > 0.0 : tide.flowMs > 0.0f;
    const bool on = params.algorithm == Algorithm::tide && (flows || tide.swell > 0.0f || isMoved (ModTarget::swell));
    tideMixer.set (on, flow, std::clamp (tide.swell + modulation.swell, 0.0f, 1.0f),
                   std::clamp (tide.waves * std::max (0.0f, 1.0f + modulation.waves), tide::fewestWaves, tide::mostWaves));
}

// Where the waves are when the next spectrum is heard.
double GrainEngine::tideCycles() const
{
    const double ahead = tideMixer.samplesAhead() + (transpose.isEngaged() ? transpose.latency() : 0.0);
    if (! params.sync)
        return tidePhase.cycles() + ahead * params.tide.rateHz / config.sampleRate;
    return clock.songPosition (ahead) / std::max (0.01, params.tide.rateNote.inQuarters (clock.quartersPerBar()));
}

double GrainEngine::orbitCycles (double samplesAhead) const
{
    if (! params.sync)
        return orbitPhase.cycles() + samplesAhead * params.orbit.rateHz / orbit::turnsPerCycle / config.sampleRate;
    const double turn = std::max (0.01, params.orbit.rateNote.inQuarters (clock.quartersPerBar()));
    return clock.songPosition (samplesAhead + wetDelay()) / (orbit::turnsPerCycle * turn);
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
    if (hollow > 0.0f)
    {
        // In SYNC everything comes from the line's place in the song, so loops repeat exactly.
        const double cycles = params.sync ? clock.playedPosition() / std::max (0.01, params.voids.rateNote.inQuarters (clock.quartersPerBar())) : voidCycles();
        const auto spot = voids::Field::at (voids::centreAt (cycles), hollow, rim).spot (voids::turnOf (number));
        double delay = spot.distance * fall;
        if (fallStep > 0.0)
            delay = fallStep * std::min (std::round (delay / fallStep), std::floor (fall / fallStep + 1.0e-6));
        else   // evenly spaced delays would ring at some pitches
            delay -= voids::randomAt (number, 0x33) * std::min (delay, 0.02 * config.sampleRate);
        return { .delay = delay, .placed = true, .spot = spot };
    }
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
    const double fromTexture = textureSpread (texture);
    if (! frozen)
        return fromTexture;
    // Slow synced grains cannot buzz, so they repeat the frozen sound exactly.
    const double interval = grainInterval / config.sampleRate;
    const double buzz = params.sync ? std::clamp ((0.06 - interval) / 0.03, 0.0, 1.0) : 1.0;
    return std::max (fromTexture, freezeSpreadSeconds * buzz);
}

double GrainEngine::wetDelay() const
{
    return (transpose.isEngaged() ? transpose.latency() : 0.0) + (tideMixer.isEngaged() ? tideMixer.latency() : 0.0);
}

void GrainEngine::updateLookahead()
{
    clock.setLookahead (wetDelay());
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

    const auto needed = std::max ({ static_cast<std::int64_t> (grainDelay()), static_cast<std::int64_t> (longestLength()),
                                    params.freezeLoops ? barLength() + recorder.fadeLength() : std::int64_t { 0 } });
    if (params.freeze && recorder.canFreeze (needed))
    {
        frozenStretch = stretchDelay();
        recorder.freeze();
        // So far the held buffer is the same as the live one, so grains go on from those already playing.
        for (auto& lane : lanes)
            lane.readsHeld = true;
    }

    if (! recorder.isFrozen() || recorder.isLooping() == params.freezeLoops)
        return;
    if (params.freezeLoops && recorder.canStartLoop())
        recorder.startLoop (barLength());
    else if (! params.freezeLoops && recorder.canStopLoop())
    {
        frozenStretch = stretchDelay();
        std::int64_t end = recorder.heldTime();
        for (const auto& g : grains)
            if (readsHeld (g))
                end = std::max (end, g.startTime + g.length);
        recorder.stopLoop (end - recorder.heldTime());
    }
    updateTiming();
}

// One bar of the song, or half of it and so on when that is too long to keep.
std::int64_t GrainEngine::barLength() const
{
    return std::llround (halvedToFit (clock.quartersPerBar(), static_cast<double> (recorder.capacity() / 2)));
}

// TEXTURE makes some grains longer, up to twice.
int GrainEngine::longestLength() const
{
    if (params.sync)
        return grainLength;
    const auto most = static_cast<double> (std::max<std::int64_t> (recorder.capacity(), 4) / 2);
    return static_cast<int> (std::min (grainLength * std::exp2 (static_cast<double> (texture)), most));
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
    const double window = params.stretchNote.inQuarters (clock.quartersPerBar());
    if (! (window > 0.01 && window < 1.0e6))
        return 0.0;
    const double at = clock.songPosition (wetDelay() + 1.0);
    return amount * (at - std::floor (at / window) * window) / clock.quartersPerSample();
}

// Moves a start by up to 12 ms, so the grain continues the wave of the one before it. Without this,
// overlapping grains cancel each other and STRETCH sounds hollow.
std::int64_t GrainEngine::alignedStart (const Lane& lane, std::int64_t wanted, int length) const
{
    const int reach = static_cast<int> (alignReachSeconds * config.sampleRate);
    const int span = static_cast<int> (alignSpanSeconds * config.sampleRate);
    const auto now = grainTime();
    const auto elapsed = recorder.now() - lane.began;
    const auto reference = lane.start + elapsed;
    if (lane.began < 0 || lane.readsHeld != recorder.isFrozen() || elapsed > length || grainInterval < alignIntervalSeconds * config.sampleRate
        || reference + span > now || wanted + reach + span > now
        || wanted - reach < now - static_cast<std::int64_t> (longestDelay()))
        return wanted;

    // The work stays the same at every sample rate.
    const int coarse = std::max (1, static_cast<int> (config.sampleRate / 11025.0));
    const auto& source = recorder.source (recorder.isFrozen());
    const auto likeness = [&] (int offset)
    {
        float product = 0.0f, energy = 1.0e-9f;
        for (int i = 0; i < span; i += coarse)
        {
            const float before = source.readLeft (reference + i) + source.readRight (reference + i);
            const float after = source.readLeft (wanted + offset + i) + source.readRight (wanted + offset + i);
            product += before * after;
            energy += after * after;
        }
        return product / std::sqrt (energy);
    };
    int best = 0;
    float most = likeness (0);
    const auto consider = [&] (int offset)
    {
        if (const float value = likeness (offset); value > most)
        {
            most = value;
            best = offset;
        }
    };
    for (int offset = -reach; offset <= reach; offset += coarse)
        consider (offset);
    const int centre = best;
    const int fine = std::max (1, coarse / 4);
    for (int offset = std::max (-reach, centre - coarse + 1); offset <= std::min (reach, centre + coarse - 1); offset += fine)
        consider (offset);
    return wanted + best;
}

// Frozen grains read the same short moment again and again. Started just anywhere they would cancel each
// other and blur the sound. This moves each one, so it goes on where the wave of the last one is.
std::int64_t GrainEngine::alignedFrozenStart (Lane& lane, std::int64_t wanted, int length) const
{
    const auto now = recorder.now();
    const auto end = recorder.heldTime();
    const int reach = static_cast<int> (frozenReachSeconds * config.sampleRate);
    const int span = static_cast<int> (std::min (frozenSpanSeconds * config.sampleRate, static_cast<double> (length - (now - lane.began))));
    const auto reference = lane.start + (now - lane.began);
    if (lane.began < 0 || ! lane.readsHeld || span < static_cast<int> (shortestSpanSeconds * config.sampleRate)
        || grainInterval < alignIntervalSeconds * config.sampleRate || reference < end - recorder.heldHistory() || reference + span > end)
    {
        lane.continues = 0.0f;
        return wanted;
    }
    const auto earliest = std::max (wanted - reach, end - recorder.heldHistory());
    const auto latest = std::min (wanted + reach, end - length);
    if (earliest > latest)
        return wanted;

    const int coarse = std::max (1, static_cast<int> (config.sampleRate / 11025.0));
    const auto& source = recorder.source (true);
    const auto likeness = [&] (std::int64_t start)
    {
        float product = 0.0f, energy = 1.0e-9f, other = 1.0e-9f;
        for (int i = 0; i < span; i += coarse)
        {
            const float before = source.readLeft (reference + i) + source.readRight (reference + i);
            const float after = source.readLeft (start + i) + source.readRight (start + i);
            product += before * after;
            energy += before * before;
            other += after * after;
        }
        return product / std::sqrt (energy * other);
    };
    const auto first = std::clamp (wanted, earliest, latest);
    auto best = first;
    float most = likeness (best);
    const float unmoved = most;
    const auto consider = [&] (std::int64_t start)
    {
        if (const float value = likeness (start); value > most)
        {
            most = value;
            best = start;
        }
    };
    for (auto start = earliest; start <= latest; start += coarse)
        consider (start);
    const auto centre = best;
    const int fine = std::max (1, coarse / 4);
    for (auto start = std::max (earliest, centre - coarse + 1); start <= std::min (latest, centre + coarse - 1); start += fine)
        consider (start);
    // Slow synced grains repeat one moment exactly. That is their rhythm, so they move only where a sound that
    // clearly goes on would cancel itself.
    if (spreadSeconds (true) <= 0.0 && ! (most > clearlyAlike && most - unmoved > worthMoving))
    {
        best = first;
        most = unmoved;
    }
    lane.continues += 0.3f * (std::clamp (most, 0.0f, 1.0f) - lane.continues);
    return best;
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

// How well frozen grains go on from each other, over all lanes in use.
float GrainEngine::frozenLikeness() const
{
    if (texture >= alignedTexture || ! recorder.isFrozen() || ! holds())
        return 0.0f;
    return isOrbiting() ? (lanes[0].continues + lanes[1].continues + lanes[2].continues) / 3.0f : lanes[0].continues;
}

float GrainEngine::gainFor (const Shift& shift) const
{
    if (shift.placed)
        return voidGain;
    const auto density = static_cast<float> (overlap);
    if (shift.satellite >= 0)
    {
        const bool together = playsTogether();
        const float gain = gainForSatellites (together ? orbit::numSatellites * density : density, gap / config.sampleRate,
                                              0.5f * (lanes[1].alike + lanes[2].alike), levelSpread (texture, params.sync), reverse, holds(), frozenLikeness());
        // Three grains at once are no louder than one at a time.
        return together ? std::min (gain, 1.0f / std::numbers::sqrt3_v<float>) : gain;
    }
    if (recorder.isFrozen() && holds())
        return gainForOverlap (density, 0.0, reverse, true, frozenLikeness());
    return shift.spreadSeconds > 0.0 ? gainForOverlap (density, levelSpread (texture, params.sync) + shift.spreadSeconds, reverse, holds()) : grainGain;
}

void GrainEngine::startGrain()
{
    // Always draw the same number of values, so one control never reshuffles the others.
    Draw draw {};
    for (float* value : { &draw.timing, &draw.place, &draw.side, &draw.direction, &draw.duration, &draw.loudness })
        *value = random.next();
    if (params.sync)
        clock.grainStarted();
    else
        scheduler.grainStarted (texture, draw.timing);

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
    double spread = spreadSeconds (frozen) * config.sampleRate * static_cast<double> (place);
    if (params.sync)
    {
        // Whole steps, so what TEXTURE brings back stays in time. A frozen sound keeps its fine spread.
        if (! frozen)
            spread = std::floor (static_cast<double> (place) * (1.0 + textureSteps * static_cast<double> (texture))) * grainInterval;
    }
    else
    {
        length = std::clamp (static_cast<int> (grainLength * std::exp2 (static_cast<double> (texture * (2.0f * draw.duration - 1.0f)))),
                             2, std::max (2, longestLength()));
    }

    // Many backwards grains at even distances cancel a held note. A little spread prevents that.
    if (reversed)
        spread = std::max (spread, reverseSpreadSeconds * std::clamp ((overlap - 3.0) / 3.0, 0.0, 1.0)
                                       * config.sampleRate * static_cast<double> (place));

    // REVERSE makes room for its grains. DRIFT reads forwards where there is none.
    const double stretched = stretchDelay();
    const double shortest = reversed || frozen ? length : 0.0;
    const double furthest = longestDelay() - (reversed && ! frozen ? length : 0.0);
    const double delay = std::max (shortest, std::min (std::max (shortest, grainDelay() + stretched + shift.delay) + spread, furthest));
    const float pan = texture * (2.0f * draw.side - 1.0f);

    *slot = Grain {};
    slot->startTime = grainTime() - static_cast<std::int64_t> (std::llround (delay));
    slot->length = length;
    slot->peak = windowPeak (shape, length * 1000.0 / config.sampleRate);
    slot->readsHeld = recorder.isFrozen();
    slot->satellite = shift.satellite;
    // The end of its excerpt has to be recorded before a grain can start there, and its start must not be
    // overwritten before the grain gets to it.
    slot->backwards = (reversed || shift.backwards) && delay >= length && (frozen || delay + length <= longestDelay());
    if (texture < alignedTexture && ! slot->backwards && frozen)
    {
        if (reach < 1.0)
            slot->startTime = alignedFrozenStart (lane, slot->startTime, length);
    }
    else if (texture < alignedTexture && ! slot->backwards)
    {
        // The four readings of DRIFT are separate, so there is no one wave to continue.
        if (stretched > lane.stretch && reach < 1.0)
            slot->startTime = alignedStart (lane, slot->startTime, length);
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
    const float gain = variedLevel (texture, draw.loudness) * gainFor (shift);
    slot->gainLeft = gain * std::sqrt (1.0f - pan);
    slot->gainRight = gain * std::sqrt (1.0f + pan);
    if (shift.placed)
        placeGrain (*slot, shift.spot, gain, pan);
    ++started;
    reportGrain (delay, std::clamp (shift.spot.pan + pan + (shift.satellite >= 0 ? satellites[static_cast<std::size_t> (shift.satellite)].pan : 0.0f), -1.0f, 1.0f));
}

// The middle of the grain goes to its spot, and its own stereo image narrows towards the sides.
void GrainEngine::placeGrain (Grain& grain, const voids::Spot& spot, float gain, float texturePan) const
{
    const float room = 1.0f - std::abs (spot.pan);
    const float pan = spot.pan + room * texturePan;
    const float level = gain * voids::levelAt (spot.distance);
    const float side = 0.5f * level * room;
    const float left = 0.5f * level * std::sqrt (std::max (0.0f, 1.0f - pan)), right = 0.5f * level * std::sqrt (std::max (0.0f, 1.0f + pan));
    grain.placed = true;
    grain.gainLeft = left + side;
    grain.crossLeft = left - side;
    grain.gainRight = right + side;
    grain.crossRight = right - side;
    grain.brightness = static_cast<float> (1.0 - std::exp (-2.0 * std::numbers::pi * voids::cutoffAt (spot.distance) / config.sampleRate));
}

void GrainEngine::reportGrain (double delay, float pan)
{
    if (feed == nullptr || ! feed->wantsData())
        return;
    const double added = recorder.isFrozen() && holds() ? 0.0 : wetDelay();
    feed->grainStarted ({ static_cast<float> ((delay + added) / config.sampleRate), pan });
}

void GrainEngine::reportValues()
{
    if (feed != nullptr && feed->wantsData())
        feed->setValues ({ config.sampleRate, effectiveSizeMs(), static_cast<float> (overlap), texture, wetAmount,
                           params.pitchSemitones, holds() });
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
        {
            untilModulation = modulationInterval;
            moveSatellites();
            moveVoid();
            haloMixer.advance();
            tideMixer.advance (tideCycles());
        }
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
        orbitPhase.advance (n);
        tidePhase.advance (n);
        voidPhase.advance (n);
        untilModulation -= n;
        stretchTime = std::fmod (stretchTime + n, static_cast<double> (params.stretchMs) * config.sampleRate / 1000.0);
        processSegment (input, numInputs, output, numOutputs, offset, n);
        offset += n;
    }
    reportValues();
    if (feed != nullptr)
    {
        feed->setModulation (modulation);
        feed->setSatellites (satellites);
        feed->setVoidCentre (voidCentre);
    }
}

void GrainEngine::processSegment (const float* const* input, int numInputs,
                                  float* const* output, int numOutputs, int offset, int numSamples)
{
    const float* inLeft = input[0] + offset;
    const float* inRight = input[numInputs > 1 ? 1 : 0] + offset;
    for (int i = 0; i < numSamples; ++i)
    {
        float returnedLeft = 0.0f, returnedRight = 0.0f;
        memory.read (i, returnedLeft, returnedRight);
        const float left = std::isfinite (inLeft[i]) ? inLeft[i] : 0.0f;
        const float right = std::isfinite (inRight[i]) ? inRight[i] : 0.0f;
        recorder.write (left + returnedLeft, right + returnedRight);
    }
    recorder.catchUp (numSamples);

    float wetLeft[maxSegment] {}, wetRight[maxSegment] {}, mono[maxSegment];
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
        memory.process (grainsLeft, grainsRight, wetLeft, wetRight, numSamples);
    }
    else
    {
        for (auto& grain : grains)
            if (grain.active())
                grain.render (recorder.source (grain.readsHeld), wetLeft, wetRight, numSamples);
        // With TIDE the grains start early, so MEMORY has to record them later to stay in time.
        float lateLeft[maxSegment], lateRight[maxSegment];
        const bool late = tideMixer.isEngaged();
        if (late)
            tideMixer.makeLate (wetLeft, wetRight, lateLeft, lateRight, numSamples);
        memory.process (late ? lateLeft : wetLeft, late ? lateRight : wetRight, wetLeft, wetRight, numSamples);
    }
    haloMixer.process (wetLeft, wetRight, numSamples);
    tideMixer.process (wetLeft, wetRight, numSamples);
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

double GrainEngine::tailSeconds() const
{
    const double window = params.sync ? params.stretchNote.inQuarters (clock.quartersPerBar()) / clock.quartersPerSample() / config.sampleRate
                                      : params.stretchMs / 1000.0;
    const double spread = params.sync ? textureSteps * texture * grainInterval / config.sampleRate : textureSpread (texture);
    const double furthest = std::min ((effectivePositionMs() + effectiveReachMs()) / 1000.0 + (orbit::numSatellites - 1) * gap / config.sampleRate + (hollow > 0.0f ? fall / config.sampleRate : 0.0) + stretch * window + spread, longestDelay() / config.sampleRate);
    // Enough passes through MEMORY to fall by 60 dB. Every pass takes one delay and one grain.
    const double once = furthest + longestLength() / config.sampleRate;
    const double passes = std::max (1.0, std::log (0.001) / std::log (static_cast<double> (std::clamp (MemoryLoop::mostReturned * returned, 1.0e-6f, 0.99f))));
    return std::min (once * passes, std::max (once, longestTailSeconds)) + 0.5 + (haloMixer.isWorking() ? haloMixer.tailSeconds() : 0.0) + tideMixer.tailSeconds();
}

float GrainEngine::effectiveReachMs() const { return static_cast<float> (reach * 1000.0 / config.sampleRate); }

float GrainEngine::effectivePositionMs() const
{
    const double added = holds() ? 0.0 : wetDelay();
    return static_cast<float> ((grainDelay() + added) * 1000.0 / config.sampleRate);
}

} // namespace nebula
