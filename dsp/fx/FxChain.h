#pragma once

#include "BandMeter.h"
#include "FxParams.h"

namespace nebula
{

// SIFT, SMEAR, COMB and SINK, one after the other. An effect that is off does not touch a single sample.
// Silent for now: the effects are not written yet.
class FxChain
{
public:
    void prepare (double sampleRate, int maxSamples);
    // Clears all sound. The next values apply at once, without a fade.
    void reset();
    // Called at fixed samples, so the result does not depend on the host's buffer size.
    void set (const FxValues&);
    // While the picture is open, the meter gets the sound between SMEAR and COMB.
    void process (float* left, float* right, int numSamples, BandMeter* meter);

    // How late the sound leaves, in samples. 0 with SIFT and SMEAR off. It only changes with their switches and FFT.
    int latency() const { return 0; }
    double tailSeconds() const { return 0.0; }
};

} // namespace nebula
