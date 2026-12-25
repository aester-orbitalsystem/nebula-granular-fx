#pragma once

#include "LinearRamp.h"

#include <array>
#include <memory>
#include <vector>

namespace nebula
{

class TimbreTranspose;

// Transposes the summed grains as one sound. At zero semitones it switches itself off, so the untransposed signal has
// no added delay and no processing.
//
// In use, everything leaves latency() samples later. The engine keeps the dry sound back as long and tells the host.
// Back at zero, the sound passes unchanged but as late as before, for as long as the song plays: a delay that changes
// makes a host skip.
class GlobalTranspose
{
public:
    GlobalTranspose();
    ~GlobalTranspose();
    GlobalTranspose (GlobalTranspose&&) noexcept;
    GlobalTranspose& operator= (GlobalTranspose&&) noexcept;

    void prepare (double sampleRate, int maxSamples);
    void reset();
    void empty();              // forgets the sound, and stays as late as it was
    void setSemitones (float semitones);
    void setPlaying (bool isPlaying) { songPlays = isPlaying; }
    // Tells for each sample how much of the output is late, from 0 to 1.
    void process (float* left, float* right, float* lateShare, int numSamples);

    // True while the output is late by latency() samples.
    bool isLate() const { return late; }
    // False when nothing of the output is, not even in a blend.
    bool isEngaged() const { return engaged; }
    int latency() const { return delay; }

private:
    void start();
    void run (const float* left, const float* right, float* outLeft, float* outRight, int numSamples);

    std::unique_ptr<TimbreTranspose> transposer;
    std::array<std::vector<float>, 2> transposed, past;   // past is a ring of latency() samples
    std::size_t oldest = 0;
    LinearRamp lateBlend, pitchBlend;
    double rate = 48000.0;
    float target = 0.0f;
    int delay = 0;
    int untilPast = 0, untilPitch = 0;                    // samples until there is something real to blend to
    int idleCountdown = 0;
    int silentFor = 0, longestSilence = 0;
    bool engaged = false, late = false, runs = false, songPlays = false;
};

} // namespace nebula
