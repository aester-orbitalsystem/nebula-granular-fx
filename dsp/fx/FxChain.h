#pragma once

#include "BandMeter.h"
#include "Comb.h"
#include "FxParams.h"
#include "Sift.h"
#include "Sink.h"
#include "Smear.h"

namespace nebula
{

// RECAST, SIFT, SMEAR, AURORA, COMB, SPIRAL and SINK, one after the other. An effect that is off does not touch a single sample. Switching
// one, or the FFT of SIFT, blends over about 50 ms.
class FxChain
{
public:
    static constexpr int interval = fx::interval;

    void prepare (double sampleRate, int maxSamples);
    // Clears all sound. The next values apply at once, without a fade.
    void reset() { isNew = true; }
    // Call before process, every interval samples, so the result does not depend on the host's buffer size.
    void set (const FxValues&);
    // At most up to the next call of set. While the picture is open, the meter gets the sound between AURORA and COMB.
    void process (float* left, float* right, int numSamples, BandMeter* meter);

    // How late the sound leaves, in samples. 0 with everything before COMB off. It only changes with their switches and FFT.
    int latency() const { return sift.latency() + smear.latency(); }
    double tailSeconds() const { return sift.tailSeconds() + smear.tailSeconds() + comb.tailSeconds() + sink.tailSeconds(); }

    // Fills in the notes that RECAST plays.
    void report (FxNow&) const {}

private:
    fx::Sift sift;
    fx::Smear smear;
    fx::Comb comb;
    fx::Sink sink;
    bool isNew = true;
};

} // namespace nebula
