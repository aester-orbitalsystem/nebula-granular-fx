#include "FxChain.h"

namespace nebula
{

void FxChain::prepare (double sampleRate, int)
{
    sift.prepare (sampleRate);
    smear.prepare (sampleRate);
    aurora.prepare (sampleRate);
    comb.prepare (sampleRate);
    spiral.prepare (sampleRate);
    sink.prepare (sampleRate);
    reset();
}

void FxChain::set (const FxValues& v)
{
    if (isNew)
    {
        isNew = false;
        sift.start (v.sift);
        smear.start (v.smear);
        aurora.start (v.aurora);
        comb.start (v.comb);
        spiral.start (v.spiral);
        sink.start (v.sink);
        return;
    }
    sift.advance (v.sift);
    smear.advance (v.smear);
    aurora.advance (v.aurora);
    comb.advance (v.comb);
    spiral.advance (v.spiral);
    sink.advance (v.sink);
}

void FxChain::process (float* left, float* right, int numSamples, BandMeter* meter)
{
    sift.process (left, right, numSamples);
    smear.process (left, right, numSamples);
    aurora.process (left, right, numSamples);
    if (meter != nullptr)
        meter->add (left, right, numSamples);
    comb.process (left, right, numSamples);
    spiral.process (left, right, numSamples);
    sink.process (left, right, numSamples);
}

} // namespace nebula
