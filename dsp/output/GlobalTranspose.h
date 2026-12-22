#pragma once

#include "LinearRamp.h"

#include <memory>

namespace nebula
{

// Transposes the summed grains as one sound. At zero semitones it switches itself off, so the
// untransposed signal has no added delay and no processing.
class GlobalTranspose
{
public:
    GlobalTranspose();
    ~GlobalTranspose();
    GlobalTranspose (GlobalTranspose&&) noexcept;
    GlobalTranspose& operator= (GlobalTranspose&&) noexcept;

    void prepare (double sampleRate, int maxSamples);
    void reset();
    void setSemitones (float semitones);
    void process (float* left, float* right, int numSamples);

    // True while the output is running through the transposer and is late by latency() samples.
    bool isEngaged() const { return engaged; }
    int latency() const { return delay; }

private:
    struct Stretcher;

    void run (const float* left, const float* right, float* outLeft, float* outRight, int numSamples);

    std::unique_ptr<Stretcher> stretcher;
    LinearRamp blend;
    double rate = 48000.0;
    float target = 0.0f;
    int delay = 0;
    int warmUp = 0;       // samples until the transposer has real output
    int idleCountdown = 0;
    int silentFor = 0, longestSilence = 0;   // samples
    bool engaged = false;
};

} // namespace nebula
