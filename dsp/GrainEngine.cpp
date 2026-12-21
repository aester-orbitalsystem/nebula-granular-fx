#include "GrainEngine.h"

#include <algorithm>
#include <cmath>

namespace nebula
{

namespace
{
// Samples kept clear around the recording point for the cubic interpolator.
constexpr double readMargin = 2.0;
constexpr double textureSpreadSeconds = 0.3;
// Evenly spaced pitched grains cancel each other at high density: the sound can drop by 45 dB.
// A little variation in where they start keeps the level steady.
constexpr double pitchSpreadSeconds = 0.02;
constexpr double mixRampSeconds = 0.02;

float limit (float value, float low, float high, float fallback)
{
    return std::isfinite (value) ? std::clamp (value, low, high) : fallback;
}

// Grains reading the same moment add up in level; unrelated grains add up in power.
float gainForOverlap (float overlap, float pitchSemitones, float texture)
{
    const float related = std::max (0.0f, 1.0f - std::abs (pitchSemitones)) * std::max (0.0f, 1.0f - 4.0f * texture);
    const float sumOfRelated = 0.5f * overlap;                  // mean of a Hann window
    const float sumOfUnrelated = std::sqrt (0.375f * overlap);  // mean square of a Hann window
    return 1.0f / std::max (1.0f, sumOfUnrelated + related * (sumOfRelated - sumOfUnrelated));
}
}

void GrainEngine::prepare (const EngineConfig& newConfig)
{
    config = newConfig;
    capture.prepare (static_cast<std::size_t> (std::ceil (config.bufferSeconds * config.sampleRate)));
    grains.assign (static_cast<std::size_t> (std::max (1, config.maxGrains)), Grain {});
    limiter.prepare (config.sampleRate);
    mix.prepare (std::max (1, static_cast<int> (mixRampSeconds * config.sampleRate)));
    setParams (params);
    reset();
}

void GrainEngine::reset()
{
    capture.clear();
    std::fill (grains.begin(), grains.end(), Grain {});
    scheduler.reset();
    random.seed (config.seed);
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
    mix.setTarget (params.mix);
    updatePlan();
}

void GrainEngine::updatePlan()
{
    const double samplesPerMs = config.sampleRate / 1000.0;
    plan.rate = std::exp2 (params.pitchSemitones / 12.0);

    // A grain drifts away from the recording point by (rate - 1) samples per sample.
    // Shorten it if the buffer cannot hold that distance.
    const double usable = static_cast<double> (capture.capacity()) - maxSegment - 2.0 * readMargin;
    const double drift = std::abs (plan.rate - 1.0);
    double length = std::round (params.sizeMs * samplesPerMs);
    if (drift * length > usable - readMargin)
        length = std::floor ((usable - readMargin) / drift);
    plan.length = std::max (2, static_cast<int> (length));

    plan.minDelay = readMargin + std::max (0.0, plan.rate - 1.0) * plan.length;
    plan.maxDelay = std::max (plan.minDelay, usable - std::max (0.0, 1.0 - plan.rate) * plan.length);
    plan.delay = std::clamp (params.positionMs * samplesPerMs, plan.minDelay, plan.maxDelay);
    const double pitched = std::min (1.0, std::abs (static_cast<double> (params.pitchSemitones)));
    plan.spread = std::max (params.texture * textureSpreadSeconds, pitched * pitchSpreadSeconds) * config.sampleRate;
    plan.gain = gainForOverlap (params.density, params.pitchSemitones, params.texture);
    scheduler.setGrainsPerSample (static_cast<double> (params.density) / plan.length);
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

    const double delay = std::min (plan.delay + plan.spread * place, plan.maxDelay);
    const double wholeDelay = std::ceil (delay);
    const float pan = params.texture * (2.0f * side - 1.0f);

    slot->startTime = capture.samplesWritten() - static_cast<std::int64_t> (wholeDelay);
    slot->startFraction = wholeDelay - delay;
    slot->rate = plan.rate;
    slot->length = plan.length;
    slot->age = 0;
    slot->gainLeft = plan.gain * std::sqrt (1.0f - pan);
    slot->gainRight = plan.gain * std::sqrt (1.0f + pan);
    ++started;
}

void GrainEngine::process (const float* const* input, int numInputs,
                           float* const* output, int numOutputs, int numSamples)
{
    // Split at every grain start, so the result does not depend on the host's buffer size.
    for (int offset = 0; offset < numSamples;)
    {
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
        capture.write (inLeft[i], inRight[i]);

    float wetLeft[maxSegment] {}, wetRight[maxSegment] {};
    for (auto& grain : grains)
        if (grain.active())
            grain.render (capture, wetLeft, wetRight, numSamples);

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
    return static_cast<float> (plan.delay * 1000.0 / config.sampleRate);
}

} // namespace nebula
