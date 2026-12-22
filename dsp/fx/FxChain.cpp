#include "FxChain.h"

namespace nebula
{

void FxChain::prepare (double, int) {}
void FxChain::reset() {}
void FxChain::set (const FxValues&) {}

void FxChain::process (float* left, float* right, int numSamples, BandMeter* meter)
{
    if (meter != nullptr)
        meter->add (left, right, numSamples);
}

} // namespace nebula
