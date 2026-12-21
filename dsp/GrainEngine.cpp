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
constexpr double mixRampSeconds = 0.02;

float limit (float value, float low, float high, float fallback)
{
    return std::isfinite (value) ? std::clamp (value, low, high) : fallback;
}

// Grains reading the same moment add up in level; unrelated grains add up in power.
float gainForOverlap (float overlap, float texture, bool frozen)
{
    const float related = frozen ? 0.0f : std::max (0.0f, 1.0f - 4.0f * texture);
    const float sumOfRelated = 0.5f * overlap;                  // mean of a Hann window
    const float sumOfUnrelated = std::sqrt (0.375f * overlap);  // mean square of a Hann window
    return 1.0f / std::max (1.0f, sumOfUnrelated + related * (sumOfRelated - sumOfUnrelated));
}
}

void GrainEngine::prepare (const EngineConfig& newConfig)
{
    config = newConfig;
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

    const double longest = static_cast<double> (std::max<std::int64_t> (recorder.capacity(), 2) / 2);
    grainLength = static_cast<int> (std::min (std::round (params.sizeMs * config.sampleRate / 1000.0), longest));
    grainLength = std::max (2, grainLength);
    scheduler.setGrainsPerSample (static_cast<double> (params.density) / grainLength);
    grainGain = gainForOverlap (params.density, params.texture, params.freeze);
    transpose.setSemitones (params.pitchSemitones);
    mix.setTarget (params.mix);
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
    double wanted = params.positionMs * config.sampleRate / 1000.0;
    double shortest = 0.0;
    if (params.freeze)
        shortest = grainLength;                          // a grain must end before the freeze point
    else if (transpose.isEngaged())
        wanted = std::max (0.0, wanted - transpose.latency());  // the transposer adds the rest
    return std::clamp (wanted, shortest, longestDelay());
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
    scheduler.grainStarted (params.texture, timing);

    const auto slot = std::find_if (grains.begin(), grains.end(), [] (const Grain& g) { return ! g.active(); });
    if (slot == grains.end())
        return;

    const bool frozen = recorder.isFrozen();
    const double spread = std::max (params.texture * textureSpreadSeconds, frozen ? freezeSpreadSeconds : 0.0);
    const double delay = std::min (grainDelay() + spread * config.sampleRate * place, longestDelay());
    const float pan = params.texture * (2.0f * side - 1.0f);

    *slot = Grain {};
    slot->startTime = (frozen ? recorder.heldTime() : recorder.now()) - static_cast<std::int64_t> (std::llround (delay));
    slot->length = grainLength;
    slot->readsHeld = frozen;
    slot->gainLeft = grainGain * std::sqrt (1.0f - pan);
    slot->gainRight = grainGain * std::sqrt (1.0f + pan);
    ++started;
}

void GrainEngine::process (const float* const* input, int numInputs,
                           float* const* output, int numOutputs, int numSamples)
{
    // Split at every grain start, so the result does not depend on the host's buffer size.
    for (int offset = 0; offset < numSamples;)
    {
        updateFreeze();
        while (scheduler.isDue())
            startGrain();
        const int n = scheduler.advance (std::min (maxSegment, numSamples - offset));
        processSegment (input, numInputs, output, numOutputs, offset, n);
        offset += n;
    }
}

void GrainEngine::processSegment (const float* const* input, int numInputs,
                                  float* const* output, int numOutputs, int offset, int numSamples)
{
    const float* inLeft = input[0] + offset;
    const float* inRight = input[numInputs > 1 ? 1 : 0] + offset;
    for (int i = 0; i < numSamples; ++i)
        recorder.write (inLeft[i], inRight[i]);
    recorder.catchUp (numSamples);

    float wetLeft[maxSegment] {}, wetRight[maxSegment] {};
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
        if (numOutputs > 1)
        {
            output[0][offset + i] = left;
            output[1][offset + i] = right;
        }
        else
        {
            output[0][offset + i] = 0.5f * (left + right);
        }
    }
}

int GrainEngine::activeGrains() const
{
    return static_cast<int> (std::count_if (grains.begin(), grains.end(), [] (const Grain& g) { return g.active(); }));
}

float GrainEngine::effectivePositionMs() const
{
    const double added = ! params.freeze && transpose.isEngaged() ? transpose.latency() : 0.0;
    return static_cast<float> ((grainDelay() + added) * 1000.0 / config.sampleRate);
}

} // namespace nebula
