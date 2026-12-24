#include "GlobalTranspose.h"

#include <signalsmith-stretch.h>

#include <algorithm>
#include <cmath>
#include <vector>

namespace nebula
{

namespace
{
constexpr float smallestShift = 0.001f;
constexpr double idleSeconds = 2.0;       // stays on this long at zero, so turning the knob through it is smooth
constexpr double blendSeconds = 0.02;
// Longer blocks hold chords steadier, and shorter ones keep attacks sharper.
constexpr double blockSeconds = 0.12;
constexpr double intervalSeconds = 0.02;
// Leans the window towards the present: it hears low notes like a long block, with the delay of a short one.
constexpr float lean = 0.4f;
constexpr double exactBelowHz = 500.0;      // where the ear hears a wrong pitch and the blocks are short for it
constexpr float silence = 1.0e-15f;       // energy of one sample, as in the transposer
}

struct GlobalTranspose::Stretcher
{
    signalsmith::stretch::SignalsmithStretch<float> stretch { 1 };
    std::vector<float> left, right;
};

GlobalTranspose::GlobalTranspose() = default;
GlobalTranspose::~GlobalTranspose() = default;
GlobalTranspose::GlobalTranspose (GlobalTranspose&&) noexcept = default;
GlobalTranspose& GlobalTranspose::operator= (GlobalTranspose&&) noexcept = default;

void GlobalTranspose::prepare (double sampleRate, int maxSamples)
{
    rate = sampleRate;
    stretcher = std::make_unique<Stretcher>();
    // Spreads each spectral frame over time, so small host buffers do not get a burst of work.
    stretcher->stretch.configure (2, static_cast<int> (blockSeconds * sampleRate), static_cast<int> (intervalSeconds * sampleRate), true, lean);
    stretcher->stretch.setExactBelow (static_cast<float> (exactBelowHz / sampleRate));
    stretcher->left.assign (static_cast<std::size_t> (maxSamples), 0.0f);
    stretcher->right.assign (static_cast<std::size_t> (maxSamples), 0.0f);
    // Before the transposer finds it by itself, which it does for a whole segment at once.
    longestSilence = 2 * stretcher->stretch.blockSamples() - maxSamples;
    delay = stretcher->stretch.inputLatency() + stretcher->stretch.outputLatency();
    blend.prepare (std::max (1, static_cast<int> (blendSeconds * sampleRate)));
    reset();
}

void GlobalTranspose::reset()
{
    stretcher->stretch.reset();
    silentFor = 0;
    engaged = false;
    warmUp = 0;
    blend.setTarget (0.0f);
    blend.jumpToTarget();
    setSemitones (target);
    if (engaged)
    {
        // Nothing has played yet, so there is nothing to blend from.
        warmUp = 0;
        blend.setTarget (1.0f);
        blend.jumpToTarget();
    }
}

void GlobalTranspose::setSemitones (float semitones)
{
    target = semitones;
    if (stretcher == nullptr)
        return;
    if (std::abs (semitones) > smallestShift)
    {
        if (! engaged)
        {
            stretcher->stretch.reset();
            silentFor = 0;
            engaged = true;
            warmUp = delay;
        }
        idleCountdown = static_cast<int> (idleSeconds * rate);
        if (warmUp == 0)
            blend.setTarget (1.0f);
    }
    if (engaged)
        stretcher->stretch.setTransposeSemitones (semitones);   // the highs too, or they would be out of tune
}

// Once its last sound has left, the transposer rests, and it begins anew on the first sample that is not silent. So
// neither moment depends on how the audio is split.
void GlobalTranspose::run (const float* left, const float* right, float* outLeft, float* outRight, int numSamples)
{
    for (int from = 0; from < numSamples;)
    {
        const bool rests = silentFor >= longestSilence;
        int to = from;
        for (; to < numSamples && rests == (silentFor >= longestSilence); ++to)
        {
            const bool isSilent = left[to] * left[to] + right[to] * right[to] < silence;
            if (rests && ! isSilent)
                break;
            silentFor = isSilent ? std::min (silentFor + 1, longestSilence) : 0;
        }
        if (rests)
        {
            std::fill (outLeft + from, outLeft + to, 0.0f);
            std::fill (outRight + from, outRight + to, 0.0f);
            if (to < numSamples)
            {
                stretcher->stretch.reset();
                silentFor = 0;
            }
        }
        else
        {
            const float* in[] { left + from, right + from };
            float* out[] { outLeft + from, outRight + from };
            stretcher->stretch.process (in, to - from, out, to - from);
        }
        from = to;
    }
}

void GlobalTranspose::process (float* left, float* right, int numSamples)
{
    if (! engaged)
        return;

    const float* out[] { stretcher->left.data(), stretcher->right.data() };
    run (left, right, stretcher->left.data(), stretcher->right.data(), numSamples);

    const bool wanted = std::abs (target) > smallestShift;
    for (int i = 0; i < numSamples; ++i)
    {
        if (warmUp > 0 && --warmUp == 0)
            blend.setTarget (1.0f);
        if (! wanted && idleCountdown > 0 && --idleCountdown == 0)
            blend.setTarget (0.0f);
        const float amount = blend.next();
        left[i] += amount * (out[0][i] - left[i]);
        right[i] += amount * (out[1][i] - right[i]);
    }

    if (idleCountdown == 0 && blend.isAt (0.0f))
        engaged = false;
}

} // namespace nebula
