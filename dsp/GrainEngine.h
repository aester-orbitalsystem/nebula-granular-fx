#pragma once

#include "algorithms/Drift.h"
#include "core/FreezeRecorder.h"
#include "core/Grain.h"
#include "modulation/Lfo.h"
#include "output/GlobalTranspose.h"
#include "output/Limiter.h"
#include "output/LinearRamp.h"
#include "output/MemoryLoop.h"
#include "scheduler/GrainScheduler.h"
#include "scheduler/GridClock.h"
#include "scheduler/NoteDivision.h"
#include "telemetry/VisualFeed.h"

#include <array>
#include <cstdint>
#include <vector>

namespace nebula
{

// The ORBITAL algorithms. Projects store the index, so add new ones at the end.
enum class Algorithm { off, drift };

struct EngineParams
{
    float sizeMs = 120.0f;         // grain length
    float density = 4.0f;          // average number of overlapping grains
    float positionMs = 200.0f;     // how far back in time grains start
    float pitchSemitones = 0.0f;   // transposes the whole processed sound, never the dry signal
    float texture = 0.0f;          // 0 = regular and focused, 1 = a cloud of varied grains
    float mix = 1.0f;              // 0 = dry, 1 = wet
    bool freeze = false;           // hold the recent past and granulate only that

    // SYNC starts grains on the song's grid. These replace sizeMs, density and positionMs.
    bool sync = false;
    NoteLength sizeNote { .quarters = 0.5 };
    NoteLength densityNote { .quarters = 0.5 };   // time from one grain to the next
    NoteLength positionNote { .quarters = 1.0 };

    Algorithm algorithm = Algorithm::off;
    DriftParams drift {};

    std::array<LfoParams, 2> lfos {};

    // The base engine's own colours. All off at 0.
    float shape = 0.0f;       // grain window: -1 = swell, 0 = even, 1 = attack
    float reverse = 0.0f;     // share of grains that read backwards, 0 to 1
    float memory = 0.0f;      // how much of the grains is recorded again, 0 to 1
    float stretch = 0.0f;     // how much slower the reading point moves: 0.5 = half speed
    float stretchMs = 2000.0f;                // it returns to the present after this in FREE,
    NoteLength stretchNote { .bars = 1.0 };   // and after this in SYNC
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

    // Reports grains, output and current values to a picture. Set it before processing starts.
    void setVisualFeed (VisualFeed* newFeed) { feed = newFeed; }

    // Call before each process call when the host reports its tempo or position.
    void setTransport (const Transport& transport);

    // One or two channels in, one or two out. Input and output may be the same memory.
    void process (const float* const* input, int numInputs,
                  float* const* output, int numOutputs, int numSamples);

    int activeGrains() const;
    std::uint64_t grainsStarted() const { return started; }

    // The delay in use after limits are applied. PITCH and FREEZE both need a
    // minimum delay.
    float effectivePositionMs() const;
    float effectiveSizeMs() const;
    // How long sound can go on after the input stops.
    double tailSeconds() const;

    float effectiveReachMs() const;   // how far DRIFT goes past the position above

    bool isFrozen() const { return recorder.isFrozen(); }

private:
    static constexpr int maxSegment = 64;
    static constexpr int modulationInterval = 64;   // samples

    Modulation modulationAt (double samplesAhead) const;
    void updateModulation();
    void updateTiming();
    void updateDrift();
    double halvedToFit (double quarters, double longestSamples) const;
    void updateFreeze();
    void updateLookahead();
    // What the algorithm in use does to one grain.
    struct Shift
    {
        double delay = 0.0;           // samples, added to POSITION
        double spreadSeconds = 0.0;   // roughly how far apart the grains sounding together read
        bool backwards = false;
    };

    void startGrain();
    Shift nextShift();
    double grainDelay() const;
    double longestDelay() const;
    double spreadSeconds (bool frozen) const;
    int longestLength() const;
    double stretchDelay() const;
    std::int64_t alignedStart (std::int64_t wanted, int length) const;
    void reportGrain (double delay, float pan);
    void reportValues();
    void processSegment (const float* const* input, int numInputs,
                         float* const* output, int numOutputs, int offset, int numSamples);

    EngineConfig config;
    EngineParams params;
    int grainLength = 1;
    double grainInterval = 1.0;   // samples, on average
    double wantedDelay = 0.0;     // samples
    double overlap = 0.0;         // after modulation, like the next two
    float texture = 0.0f;
    float wetAmount = 0.0f;
    float shape = 0.0f, reverse = 0.0f, stretch = 0.0f, returned = 0.0f;   // after modulation
    std::array<FreePhase, 2> phases;
    double reach = 0.0;             // samples, after modulation and limits
    double reachStep = 0.0;         // samples, or 0 to glide
    double driftCycles = 0.0;       // cycles per sample
    float wander = 0.0f;
    FreePhase driftPhase;
    std::int64_t turn = 0;          // counts grains in FREE, to share them between DRIFT's currents
    Modulation modulation;
    int untilModulation = 0;
    float grainGain = 1.0f;
    FreezeRecorder recorder;
    GrainScheduler scheduler;
    GridClock clock;
    GlobalTranspose transpose;
    Limiter limiter;
    LinearRamp mix;
    Random random;
    std::vector<Grain> grains;
    std::uint64_t started = 0;
    MemoryLoop memory;
    double stretchTime = 0.0;       // samples since the reading point last returned, in FREE
    double lastStretch = 0.0;
    std::int64_t lastStart = 0;     // what the last forward grain reads
    std::int64_t lastBegan = -1;    // when it began, or -1
    VisualFeed* feed = nullptr;
};

} // namespace nebula
