#include "GlobalTranspose.h"

#include "TimbreTranspose.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace nebula
{

namespace
{
constexpr float smallestShift = 0.001f;
constexpr double idleSeconds = 2.0;       // stays on this long at zero, so turning the knob through it is smooth
constexpr double blendSeconds = 0.02;
constexpr float silence = 1.0e-15f;       // energy of one sample
}

GlobalTranspose::GlobalTranspose() = default;
GlobalTranspose::~GlobalTranspose() = default;
GlobalTranspose::GlobalTranspose (GlobalTranspose&&) noexcept = default;
GlobalTranspose& GlobalTranspose::operator= (GlobalTranspose&&) noexcept = default;

void GlobalTranspose::prepare (double sampleRate, int maxSamples)
{
    rate = sampleRate;
    transposer = std::make_unique<TimbreTranspose>();
    transposer->prepare (sampleRate);
    delay = transposer->latency();
    longestSilence = delay + transposer->longestWindow();
    for (std::size_t c = 0; c < 2; ++c)
    {
        transposed[c].assign (static_cast<std::size_t> (maxSamples), 0.0f);
        past[c].assign (static_cast<std::size_t> (delay), 0.0f);
    }
    for (auto* blend : { &lateBlend, &pitchBlend })
        blend->prepare (std::max (1, static_cast<int> (blendSeconds * sampleRate)));
    reset();
}

void GlobalTranspose::reset()
{
    engaged = late = runs = false;
    setSemitones (target);
    // Nothing has played yet, so there is nothing to blend from.
    late = engaged;
    untilPast = untilPitch = 0;
    for (auto* blend : { &lateBlend, &pitchBlend })
    {
        blend->setTarget (engaged ? 1.0f : 0.0f);
        blend->jumpToTarget();
    }
    empty();
}

void GlobalTranspose::empty()
{
    for (auto& channel : past)
        std::fill (channel.begin(), channel.end(), 0.0f);
    oldest = 0;
    transposer->setSemitones (target);
    transposer->reset();
    silentFor = longestSilence;
}

void GlobalTranspose::start()
{
    transposer->reset();
    silentFor = 0;
    runs = true;
    untilPitch = delay;
}

void GlobalTranspose::setSemitones (float semitones)
{
    target = semitones;
    if (transposer == nullptr)
        return;
    transposer->setSemitones (semitones);
    if (std::abs (semitones) <= smallestShift)
        return;
    idleCountdown = static_cast<int> (idleSeconds * rate);
    if (! engaged)
    {
        engaged = true;
        untilPast = delay;
    }
    else if (untilPast == 0)
    {
        late = true;
        lateBlend.setTarget (1.0f);
    }
    if (! runs)
        start();
    else if (untilPitch == 0)
        pitchBlend.setTarget (1.0f);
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
                transposer->reset();
                silentFor = 0;
            }
        }
        else
        {
            transposer->process (left + from, right + from, outLeft + from, outRight + from, to - from);
        }
        from = to;
    }
}

void GlobalTranspose::process (float* left, float* right, float* lateShare, int numSamples)
{
    std::fill (lateShare, lateShare + numSamples, 0.0f);
    if (! engaged)
        return;

    const bool ran = runs;
    if (ran)
        run (left, right, transposed[0].data(), transposed[1].data(), numSamples);

    const bool wanted = std::abs (target) > smallestShift;
    float* sound[] { left, right };
    for (int i = 0; i < numSamples; ++i)
    {
        if (untilPitch > 0 && --untilPitch == 0)
            pitchBlend.setTarget (1.0f);
        if (untilPast > 0 && --untilPast == 0)
        {
            late = true;
            lateBlend.setTarget (1.0f);
        }
        if (! wanted && idleCountdown > 0 && --idleCountdown == 0)
            pitchBlend.setTarget (0.0f);
        const float pitch = pitchBlend.next();
        const bool rests = ! wanted && idleCountdown == 0 && untilPitch == 0 && pitchBlend.isAt (0.0f);
        if (rests)
            runs = false;
        if (rests && ! songPlays && late)
        {
            late = false;
            lateBlend.setTarget (0.0f);
        }
        const float share = lateShare[i] = lateBlend.next();
        for (std::size_t c = 0; c < 2; ++c)
        {
            const float now = sound[c][i];
            float before = std::exchange (past[c][oldest], now);
            if (ran)
                before = pitch >= 1.0f ? transposed[c][static_cast<std::size_t> (i)] : before + pitch * (transposed[c][static_cast<std::size_t> (i)] - before);
            sound[c][i] = share >= 1.0f ? before : now + share * (before - now);
        }
        oldest = oldest + 1 == past[0].size() ? 0 : oldest + 1;
    }

    if (! runs && ! late && untilPast == 0 && lateBlend.isAt (0.0f))
        engaged = false;
}

} // namespace nebula
