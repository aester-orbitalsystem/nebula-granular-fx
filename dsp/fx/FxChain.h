#pragma once

#include "Aurora.h"
#include "BandMeter.h"
#include "Comb.h"
#include "FxParams.h"
#include "Recast.h"
#include "Sift.h"
#include "Sink.h"
#include "Smear.h"
#include "Spiral.h"

namespace nebula
{

// RECAST, SIFT, SMEAR, AURORA, COMB, SPIRAL and SINK, one after the other. An effect that is off does not touch a
// single sample. Switching one, or the FFT of SIFT, blends over about 50 ms.
class FxChain
{
public:
    static constexpr int interval = fx::interval;

    void prepare (double sampleRate, int maxSamples);
    // Clears all sound. The next values apply at once, without a fade.
    void reset() { isNew = true; }
    // Call before process, every interval samples, so the result does not depend on the host's buffer size.
    void set (const FxValues&);
    // At most up to the next call of set. While the picture is open, the meter gets the sound after AURORA.
    void process (float* left, float* right, int numSamples, BandMeter* meter);

    // How late the sound leaves, in samples. 0 with SIFT, SMEAR and AURORA off. It only changes with their switches and FFT.
    int latency() const { return recast.latency() + sift.latency() + smear.latency() + aurora.latency(); }
    double tailSeconds() const { return recast.tailSeconds() + sift.tailSeconds() + smear.tailSeconds() + aurora.tailSeconds() + comb.tailSeconds() + spiral.tailSeconds() + sink.tailSeconds(); }

    // Fills in the notes that RECAST plays.
    void report (FxNow& now) const { recast.report (now); }

private:
    fx::Recast recast;
    fx::Sift sift;
    fx::Smear smear;
    fx::Aurora aurora;
    fx::Comb comb;
    fx::Spiral spiral;
    fx::Sink sink;
    bool isNew = true;
};

} // namespace nebula
