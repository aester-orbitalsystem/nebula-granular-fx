#include "FxChain.h"

namespace nebula
{

void FxChain::prepare (double sampleRate, int)
{
    sift.prepare (sampleRate);
    smear.prepare (sampleRate);
    comb.prepare (sampleRate);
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
        comb.start (v.comb);
        sink.start (v.sink);
        return;
    }
    sift.advance (v.sift);
    smear.advance (v.smear);
    comb.advance (v.comb);
    sink.advance (v.sink);
}

void FxChain::process (float* left, float* right, int numSamples, BandMeter* meter)
{
    sift.process (left, right, numSamples);
    smear.process (left, right, numSamples);
    if (meter != nullptr)
        meter->add (left, right, numSamples);
    comb.process (left, right, numSamples);
    sink.process (left, right, numSamples);
}

} // namespace nebula
