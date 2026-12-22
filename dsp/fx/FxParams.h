#pragma once

#include "../scheduler/NoteDivision.h"

#include <algorithm>
#include <array>
#include <cmath>

// The effects of the FX tab. The processed sound goes through them after the grains, in this order. To add one: its
// settings here, its values in FxValues, and its place in FxChain.
namespace nebula
{

enum class Matter { sine, organ, saw };

// Plays the notes of the sound again, in another matter.
struct RecastParams
{
    bool on = false;
    Matter matter = Matter::saw;
    float amount = 1.0f;    // 0 = the original sound
    int notes = 5;          // at the same time, 1 to 8
    float bright = 0.55f;
};

// Cuts every frequency below a threshold, and leaves the others untouched.
struct SiftParams
{
    bool on = false;
    float amount = 0.72f;   // how high the threshold is
    float tilt = 0.3f;      // -1 = lows get through first, 1 = highs
    int size = 1024;        // of the FFT
};

// Melts the attacks and spreads each note out.
struct SmearParams
{
    bool on = false;
    float amount = 0.55f;
    float lengthMs = 900.0f;                       // in FREE
    NoteLength lengthNote { .quarters = 2.0 };     // in SYNC
};

// Gives each frequency its own place from left to right, where it moves slowly.
struct AuroraParams
{
    bool on = false;
    float width = 0.65f;
    float rate = 0.35f;     // 0 = they all stay in place
};

// Rings like a tuned string.
struct CombParams
{
    bool on = false;
    float hz = 87.0f;
    float ringMs = 900.0f;                         // in FREE
    NoteLength ringNote { .quarters = 2.0 };       // in SYNC
    float amount = 0.6f;
};

// A phaser that climbs or falls without ever arriving: its dips are an octave apart.
struct SpiralParams
{
    static constexpr int mostSteps = 6;
    bool on = false;
    float octavesPerSecond = 0.32f;                // in FREE, below 0 it falls
    int step = 4;                                  // in SYNC, -mostSteps to mostSteps
    float amount = 0.65f;

    // How long one octave takes: 8 BARS for the slowest step, and half of the one before for each other step. 0 stands still.
    static constexpr NoteLength lengthOf (int step)
    {
        constexpr std::array<NoteLength, mostSteps + 1> lengths { NoteLength {}, { .bars = 8.0 }, { .bars = 4.0 }, { .bars = 2.0 }, { .bars = 1.0 }, { .quarters = 2.0 }, { .quarters = 1.0 } };
        return lengths[static_cast<std::size_t> (std::clamp (step < 0 ? -step : step, 0, mostSteps))];
    }
};

// The pitch sinks slowly, then climbs back, always in time with the song.
struct SinkParams
{
    bool on = false;
    NoteLength cycle { .bars = 8.0 };              // one fall and one rise
    float semitones = 3.0f;
    float tailMs = 13000.0f;                       // in FREE
    NoteLength tailNote { .bars = 4.0 };           // in SYNC
};

// What the effects have to do now: with the LFOs, within limits, and with every note in seconds.
struct FxValues
{
    struct Recast { bool on = false; Matter matter = Matter::saw; float amount = 0.0f; int notes = 5; float bright = 0.0f; } recast {};
    struct Sift { bool on = false; float amount = 0.0f, tilt = 0.0f; int size = 1024; } sift {};
    struct Smear { bool on = false; float amount = 0.0f; double seconds = 0.9; } smear {};
    struct Aurora { bool on = false; float width = 0.0f, rate = 0.0f; } aurora {};
    struct Comb { bool on = false; double hz = 87.0, seconds = 0.9; float amount = 0.0f; } comb {};
    // place is where the dips are between two octaves, from 0 to 1, at the next sample. It moves on by perSample, below 0
    // when they fall, and never jumps.
    struct Spiral { bool on = false; double place = 0.0, perSample = 0.0; float amount = 0.0f; } spiral {};
    // cycle is the place in the song from 0 to 1, at the next sample. It moves on by perSample.
    struct Sink { bool on = false; double cycle = 0.0, perSample = 0.0; float semitones = 0.0f; double seconds = 13.0; } sink {};
};

namespace fx
{
// The levels in the picture are in bands, from low to high, in dB. A sine at full scale is at 0 dB. The bands are evenly
// spaced to the ear, from the note F2 to A7. What is lower counts for the first one, what is higher for the last one.
inline constexpr int numBands = 30;
inline constexpr double lowestHz = 87.307, highestHz = 3520.0;
inline constexpr float silence = -100.0f;
inline constexpr int mostNotes = 8;   // of RECAST
using Bands = std::array<float, numBands>;

inline double hzOf (double band) { return lowestHz * std::pow (highestHz / lowestHz, band / (numBands - 1)); }
inline double bandOf (double hz) { return std::clamp ((numBands - 1) * std::log (hz / lowestHz) / std::log (highestHz / lowestHz), 0.0, numBands - 1.0); }

inline constexpr Bands noBands = [] { Bands b {}; b.fill (silence); return b; }();
}

// What the effects do now, for the picture. All floats, so that they cross to it one by one.
struct FxNow
{
    fx::Bands levels = fx::noBands;   // after SIFT, SMEAR and AURORA
    // The notes that RECAST plays, as MIDI notes, and how loud they are from 0 to 1. A place without a note is at 0.
    std::array<float, fx::mostNotes> recastPitch {}, recastLevel {};
    float recastAmount = 0.0f, recastNotes = 0.0f, recastBright = 0.0f;
    float siftAmount = 0.0f, siftTilt = 0.0f;
    float smearAmount = 0.0f, smearSeconds = 0.0f;
    float auroraWidth = 0.0f, auroraRate = 0.0f;
    float combHz = 87.0f, combSeconds = 0.0f, combAmount = 0.0f;
    float spiralPlace = 0.0f, spiralAmount = 0.0f;
    float sinkCycle = 0.0f, sinkSemitones = 0.0f, sinkSeconds = 0.0f;
};

} // namespace nebula
