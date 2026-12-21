#pragma once

#include "core/CaptureBuffer.h"
#include "core/Grain.h"
#include "output/Limiter.h"
#include "output/LinearRamp.h"
#include "scheduler/GrainScheduler.h"

#include <cstdint>
#include <vector>

namespace nebula
{

struct EngineParams
{
    float sizeMs = 120.0f;         // grain length
    float density = 4.0f;          // average number of overlapping grains
    float positionMs = 200.0f;     // how far back in time grains start
    float pitchSemitones = 0.0f;   // playback speed of each grain
    float texture = 0.0f;          // 0 = regular and focused, 1 = spread in time and space
    float mix = 1.0f;              // 0 = dry, 1 = wet
};

struct EngineConfig
{
    double sampleRate = 48000.0;
    double bufferSeconds = 32.0;
    int maxGrains = 128;
    std::uint64_t seed = 1;
};

// Granulates live input. prepare() allocates; every other call is real-time safe.
class GrainEngine
{
public:
    void prepare (const EngineConfig& config);

    // Clears all audio and restarts the random sequence, so a render can be repeated.
    void reset();

    // Call from the audio thread. Grain settings apply to grains started from now on.
    void setParams (const EngineParams& params);

    // One or two channels in, one or two out. Input and output may be the same memory.
    void process (const float* const* input, int numInputs,
                  float* const* output, int numOutputs, int numSamples);

    int activeGrains() const;
    std::uint64_t grainsStarted() const { return started; }

    // The delay in use after limits are applied. Upward pitch needs a minimum delay.
    float effectivePositionMs() const;

private:
    static constexpr int maxSegment = 64;

    struct GrainPlan
    {
        int length = 1;
        double rate = 1.0;
        double delay = 0.0;
        double minDelay = 0.0;
        double maxDelay = 0.0;
        double spread = 0.0;    // random extra delay, in samples
        float gain = 1.0f;
    };

    void updatePlan();
    void startGrain();
    void processSegment (const float* const* input, int numInputs,
                         float* const* output, int numOutputs, int offset, int numSamples);

    EngineConfig config;
    EngineParams params;
    GrainPlan plan;
    CaptureBuffer capture;
    GrainScheduler scheduler;
    Limiter limiter;
    LinearRamp mix;
    Random random;
    std::vector<Grain> grains;
    std::uint64_t started = 0;
};

} // namespace nebula
