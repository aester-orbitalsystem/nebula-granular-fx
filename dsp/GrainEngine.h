#pragma once

#include "algorithms/Afterimage.h"
#include "algorithms/Drift.h"
#include "algorithms/Halo.h"
#include "algorithms/Orbit.h"
#include "algorithms/Tide.h"
#include "core/FreezeRecorder.h"
#include "core/Grain.h"
#include "core/GrainsAhead.h"
#include "fx/BandMeter.h"
#include "fx/FxChain.h"
#include "fx/LateGrains.h"
#include "modulation/Lfo.h"
#include "output/CleanLow.h"
#include "output/GlobalTranspose.h"
#include "output/Limiter.h"
#include "output/LinearRamp.h"
#include "output/MemoryLoop.h"
#include "output/StereoField.h"
#include "scheduler/GrainScheduler.h"
#include "scheduler/GridClock.h"
#include "scheduler/NoteDivision.h"
#include "spectrum/LikenessSearch.h"
#include "telemetry/VisualFeed.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace nebula
{

// How far back TEXTURE spreads the grains: gently at first, then up to 1.5 seconds. In SYNC it goes back by whole steps
// of DENSITY instead.
inline double textureSeconds (float texture)
{
    const double t = static_cast<double> (texture);
    return t * (0.3 + 1.2 * t);
}
inline constexpr double textureSteps = 4.0;
inline double textureStepsBack (float texture) { return std::floor (textureSteps * static_cast<double> (texture)); }

// The ORBITAL algorithms. Projects store the index, so add new ones at the end.
enum class Algorithm { off, drift, orbit, halo, tide, afterimage };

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

    OrbitParams orbit {};
    HaloParams halo {};
    TideParams tide {};
    AfterimageParams afterimage {};

    bool freezeLoops = false;   // FREEZE repeats what was played last instead of holding one moment

    // Parts of TEXTURE on their own, 0 to 1. TEXTURE adds to both.
    float spread = 0.0f;    // grains apart in stereo
    float jitter = 0.0f;    // uneven lengths, levels and, in FREE, starts
    float rangeMs = 0.0f;   // grains read from POSITION to this much further back. TEXTURE adds to it.
    NoteLength rangeNote {};   // the same in SYNC, in steps on the grid

    float roam = 0.0f;      // the place where grains read slowly moves back and forth by itself, 0 to 1

    // The stereo image of the processed sound.
    float width = 1.0f;      // 0 = mono, 2 = twice as wide
    float pan = 0.0f;        // -1 to 1
    float monoLowHz = 0.0f;  // below this the sound is mono. Off below 20.

    float cleanLowHz = 0.0f; // below this the input passes as it is, whatever MIX says. Off below 20.

    float inGain = 1.0f;     // before the recording and the dry signal
    float outGain = 1.0f;    // after MIX

    NoteLength freezeStart {};                 // FREEZE waits for the next line of this grid, or not at all at 0
    NoteLength freezeLength { .bars = 1.0 };   // how much it repeats

    // The effects after the grains.
    RecastParams recast {};
    SiftParams sift {};
    SmearParams smear {};
    AuroraParams aurora {};
    CombParams comb {};
    SinkParams sink {};
};

struct EngineConfig
{
    double sampleRate = 48000.0;
    double bufferSeconds = 32.0;
    int maxGrains = 512;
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

    // Call when the host starts Nebula again after a pause, with the last mostLatency() samples of the input. The dry
    // sound goes on from there, instead of from before the pause.
    void resume (const float* left, const float* right);

    // Ends all processed sound: grains, recording, MEMORY, and the tails of the algorithm and the effects. It fades out in
    // a few milliseconds, then nothing is heard until the recording is empty, about 0.2 s. The dry sound goes on
    // untouched, and no setting changes. FREEZE goes on only if it is still asked for, with the sound to come.
    void panic();

    // One or two channels in, one or two out. Input and output may be the same memory.
    void process (const float* const* input, int numInputs,
                  float* const* output, int numOutputs, int numSamples);

    // Everything leaves this many samples late, the dry sound too, so the limiters can see peaks coming. Report
    // it to the host. While PITCH is in use it is mostLatency(), and process() can change it.
    int latency() const;
    int mostLatency() const { return limiter.latency() + outLimiter.latency() + transpose.latency(); }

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
    bool isMoved (ModTarget) const;
    bool followRates (const Modulation&);
    void updateRates();
    double turnOf (const NoteLength&) const;
    // What an LFO makes of a length. In SYNC it stays a note.
    double octaves (float moved) const { return std::exp2 (static_cast<double> (params.sync ? std::round (moved) : moved)); }
    void updateTiming();
    void updateDrift();
    void updateOrbit();
    void updateHalo();
    void updateTide();
    double tideCycles() const;
    double tideAhead() const;
    void updateAfterimage();
    void moveAfterimage();
    void updateFx();
    void reportFx();
    void reportHeard();
    // How late the grains are heard. They start early by the same amount.
    double wetDelay() const;
    double lateForPitch() const;
    double halvedToFit (double quarters, double longestSamples) const;
    bool freezeWaits() const { return wantsFreeze != params.freeze; }
    double freezeStep() const { return params.freezeStart.inQuarters (clock.quartersPerBar()); }
    double freezeLookahead() const;
    void startFreezeOnLine();
    void updateFreeze();
    // FREEZE is on and keeps to one moment. While it repeats a part, grains start as they do live.
    bool holds() const { return params.freeze && (recorder.isFrozen() ? ! recorder.isLooping() : ! params.freezeLoops); }
    std::int64_t loopLength() const;
    void startLoop();
    std::int64_t historyForFreeze() const;
    int untilFreezeCanChange() const;
    // The present for the grains: a repeated part has its own.
    std::int64_t grainTime() const { return recorder.isFrozen() ? recorder.heldTime() : recorder.now(); }
    void updateLookahead();
    // What the algorithm in use does to one grain.
    struct Shift
    {
        double delay = 0.0;           // samples, added to POSITION
        double spreadSeconds = 0.0;   // roughly how far apart the grains sounding together read
        bool backwards = false;
        int satellite = -1;
    };

    // The random values of one grain, from 0 to 1.
    struct Draw { float timing, place, side, direction, duration, loudness; };

    // What the last grain read, for the whole engine or for one satellite.
    struct Lane
    {
        double stretch = 0.0;
        std::int64_t start = 0;       // what the last forward grain reads
        std::int64_t began = -1;      // when it began, or -1
        bool readsHeld = false;
        int offset = 0;               // samples a satellite is moved by, to stay in phase with the inner one
        float alike = 0.0f;           // how well it then matches the inner one, 0 to 1
        float continues = 0.0f;       // how well frozen grains go on from each other, 0 to 1
        float flows = 1.0f;           // the same for grains that STRETCH or ROAM moves
        std::int64_t searched = -1;   // when that was last worked out, or -1
    };

    void startGrain();
    void playGrain (const Draw&, const Shift&);
    Shift nextShift();
    bool isOrbiting() const { return params.algorithm == Algorithm::orbit && (radius > 0.0f || gap >= 1.0); }
    bool playsTogether() const { return isOrbiting() && params.sync && params.orbit.together; }
    double orbitCycles (double samplesAhead) const;
    void moveSatellites();
    float gainFor (const Shift&) const;
    float likenessOfGrains() const;
    double grainDelay() const;
    double longestDelay() const;
    double spreadSeconds (bool frozen) const;
    double unrelatedSeconds() const;
    bool readsOneMoment() const;
    double rangeSteps() const { return params.sync && range >= 1.0 ? std::floor (range / rangeStep + 1.0e-6) : 0.0; }
    double longestRoam() const;
    double roamDelay() const;
    float lengthJitter() const;
    int longestLength() const;
    double stretchDelay() const;
    // Where a new grain goes on from the ones already playing.
    struct Continuation
    {
        std::int64_t start = 0;
        float alike = 0.0f, unmoved = 0.0f;   // how well it goes on from there, and from where it was wanted
        bool found = false;                   // false if there was nothing to go on from
    };
    Continuation continuation (std::int64_t wanted, std::int64_t earliest, std::int64_t latest, int length, int satellite, double spanSeconds);
    void prepareSearch();
    std::int64_t alignedStart (Lane&, std::int64_t wanted, int length, int satellite);
    std::int64_t alignedFrozenStart (Lane&, std::int64_t wanted, int length, int satellite);
    void alignSatellite (Lane&, std::int64_t inner, std::int64_t wanted) const;
    void reportGrain (double delay, float pan, int length, float level, bool backwards, bool isPlain = true);
    void reportValues();
    void reportAlgorithm();
    double lfoCycles (std::size_t lfo, double samplesAhead) const;   // since the start, without START
    void followSong();
    void reportRecorded (int numSamples);
    void emptyAll();
    void showGrain();
    void showGrains (int numSamples);
    void processSegment (const float* const* input, int numInputs,
                         float* const* output, int numOutputs, int offset, int numSamples);

    EngineConfig config;
    EngineParams params;
    int grainLength = 1;
    double grainInterval = 1.0;   // samples, on average
    double wantedDelay = 0.0;     // samples
    double overlap = 0.0;         // after modulation, like the next two
    float texture = 0.0f;
    float spread = 0.0f, jitter = 0.0f;   // with what TEXTURE adds
    float ownJitter = 0.0f;               // without
    float wetAmount = 0.0f;
    float shape = 0.0f, reverse = 0.0f, stretch = 0.0f, returned = 0.0f;   // after modulation
    std::array<FreePhase, 2> phases;
    std::array<FreePhase, 2> livingPhases;   // the same, but they start again from the place in the song
    unsigned seenJumps = 0;
    double reach = 0.0;             // samples, after modulation and limits
    double reachStep = 0.0;         // samples, or 0 to glide
    double driftCycles = 0.0;       // cycles per sample
    float wander = 0.0f;
    FreePhase driftPhase;
    double driftHz = 1.0, orbitHz = 1.0, tideHz = 1.0, imageHz = 1.0;   // RATE after modulation, in FREE
    SyncedRate driftTurns, orbitTurns, tideTurns, imageTurns;           // and in SYNC
    std::int64_t turn = 0;          // counts grains in FREE, to share them between currents or satellites
    float radius = 0.0f;            // ORBIT's, after modulation
    double gap = 0.0;               // samples
    AlgorithmNow nowPlaying;        // for the picture
    FreePhase orbitPhase;
    OrbitMixer orbitMixer;
    orbit::Places satellites {};
    HaloMixer haloMixer;
    TideMixer tideMixer;
    FreePhase tidePhase;
    AfterimageMixer afterimageMixer;
    FreePhase afterimagePhase;
    int orbitTail = 0;              // samples until the satellites have died away
    Modulation modulation;
    int untilModulation = 0;
    FreezeRecorder recorder;
    LikenessSearch likenessSearch;
    GrainsAhead grainsAhead;
    std::int64_t lastSearch = -1;   // when a grain last looked for its start
    bool isTick = false;
    GrainScheduler scheduler;
    GridClock clock;
    GlobalTranspose transpose;
    FxChain effects;
    FxValues fxValues;              // after modulation
    LateGrains lateGrains;          // for MEMORY
    struct GrainToShow { GrainEvent event; bool isPlain = true; std::int64_t at = 0; };
    std::vector<GrainToShow> grainsToShow;   // a ring
    std::size_t firstToShow = 0, numToShow = 0;
    std::int64_t shownUntil = 0;             // samples
    BandMeter meter;                // for the picture in FX
    BandMeter grainMeter;           // and for those in ADV
    std::array<BandMeter, orbit::numSatellites> satelliteMeters;
    HeardNow heardNow;
    bool isHearing = false;
    FxNow fxNow;
    bool isMeasuring = false;
    Limiter limiter;
    LinearRamp mix;
    Random random;
    std::vector<Grain> grains;
    std::uint64_t started = 0;
    MemoryLoop memory;
    bool wantsFreeze = false;       // what was asked. params.freeze follows on the next line
    NoteLength loopedLength {};     // chosen when the loop in use began
    double frozenStretch = 0.0;     // samples STRETCH had fallen behind when FREEZE began
    double frozenRoam = 0.0;        // the same for ROAM
    double range = 0.0;             // samples
    double rangeStep = 1.0;         // samples from one place of RANGE to the next in SYNC
    float roam = 0.0f;
    float width = 1.0f, pan = 0.0f;
    FreePhase roamPhase;
    StereoField field;
    CleanLow cleanLow;
    LinearRamp inGain, outGain;
    Limiter outLimiter;             // lowers the level only while IN or OUT boost, or MIX adds two sounds up
    struct MixGains { float dry = 0.0f, wet = 1.0f; };
    static MixGains mixGains (float mix);
    static bool mixesBoth (float mix) { return mix > 0.0f && mix < 1.0f; }
    float lastMix = 1.0f;     // MIX of the last sample and its gains, which take long to work out
    MixGains lastGains {};
    struct Waiting { CleanLow::Pair dry {}, low {}; MixGains mix {}; float gain = 1.0f; };
    Waiting waited (float lateShare) const;
    std::vector<Waiting> waiting;   // the dry sound and the clean lows on their way, with MIX and OUT of its moment
    std::size_t nextWaiting = 0;
    int boostLeft = 0;              // samples until nothing that may be too loud is left on its way
    float peak = 0.0f, wetPeak = 0.0f, peakDecay = 0.0f;   // for the picture
    int untilPeak = 0;
    double stretchTime = 0.0;       // samples since the reading point last returned, in FREE
    std::array<Lane, orbit::numSatellites> lanes {};
    enum class Panic { none, fading, emptying };
    Panic panicking = Panic::none;
    int fadeLength = 1, fadeLeft = 0;   // samples of the fade
    VisualFeed* feed = nullptr;
};

} // namespace nebula
