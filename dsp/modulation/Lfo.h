#pragma once

#include "../scheduler/NoteDivision.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>

namespace nebula
{

// The last three are living LFOs: every cycle is different, and the place in the song says which one plays. Projects
// store the index, so add new shapes at the end.
enum class LfoShape { sine, triangle, rampUp, rampDown, square,
                      rise, pluck, breath, heart, bounce, pulse, threeThreeTwo, stairs, pyramid, gallop, ripple, tremor, spiral, echoes, eclipse, hills,
                      floating, chaos, leaps };
inline constexpr int numLfoShapes = 24, firstLivingShape = 21;
constexpr bool isLiving (LfoShape shape) { return static_cast<int> (shape) >= firstLivingShape; }

enum class ModTarget { off, size, density, position, texture, mix, reach, wander, shape, reverse, memory, stretch, radius, gap, glow, diffuse, tint, flow, swell, waves, expose, blur, spread, jitter, range, roam, width, pan,
                       driftRate, orbitRate, tideRate, imageRate, bloom, linger, returns, monoLow,
                       siftAmount, siftTilt, smearAmount, smearLength, combFreq, combRing, combAmount, sinkDepth, sinkTail,
                       recastAmount, recastNotes, recastBright, auroraWidth, auroraRate };
inline constexpr std::size_t numModTargets = 50;

struct LfoParams
{
    ModTarget target = ModTarget::off;
    LfoShape shape = LfoShape::sine;
    float rateHz = 0.5f;                  // in FREE
    NoteLength rateNote { .bars = 1.0 };  // length of one cycle in SYNC
    float depth = 0.0f;                   // -1 to 1
    float phase = 0.0f;                   // START, 0 to 1 cycle
    float lean = 0.0f;                    // -1 to 1, moves the middle of the cycle. Not for the living ones,
    float smooth = 0.0f;                  // 0 to 1
    float wild = 0.75f;                   // 0 to 1, which have this instead
    std::array<float, numModTargets> amounts {};   // more targets, each with its own share of the depth, -1 to 1

    bool moves (ModTarget t) const { return depth != 0.0f && (target == t || amounts[static_cast<std::size_t> (t)] != 0.0f); }
};

// One of the five shapes that are formulas, from -1 to 1. cycles is any number of cycles; only its fraction matters.
// LfoShapes.h has the others, and the settings that bend them.
inline float lfoValue (LfoShape shape, double cycles)
{
    const double x = cycles - std::floor (cycles);
    switch (shape)
    {
        case LfoShape::sine:     return static_cast<float> (std::sin (2.0 * std::numbers::pi * x));
        case LfoShape::triangle: return static_cast<float> (x < 0.25 ? 4.0 * x : x < 0.75 ? 2.0 - 4.0 * x : 4.0 * x - 4.0);
        case LfoShape::rampUp:   return static_cast<float> (2.0 * x - 1.0);
        case LfoShape::rampDown: return static_cast<float> (1.0 - 2.0 * x);
        case LfoShape::square:   return x < 0.5 ? 1.0f : -1.0f;
        default: break;
    }
    return 0.0f;
}

// Counts cycles at a rate in Hz. Counting whole samples from the last rate change makes the result
// independent of the buffer size.
class FreePhase
{
public:
    void reset() { start = turns = 0.0; elapsed = 0; }
    void restartAt (double cycles)
    {
        turns = std::floor (cycles);
        start = cycles - turns;
        elapsed = 0;
    }

    void setCyclesPerSample (double value)
    {
        if (value == rate)
            return;
        start = cycles();
        turns += std::floor (start);
        start -= std::floor (start);
        elapsed = 0;
        rate = value;
    }

    void advance (int samples) { elapsed += samples; }
    double cycles() const { return start + static_cast<double> (elapsed) * rate; }
    double cyclesSinceReset() const { return turns + cycles(); }   // for paths where every cycle is different

private:
    double start = 0.0;
    double turns = 0.0;
    double rate = 0.0;
    std::int64_t elapsed = 0;
};

// A RATE in SYNC that an LFO doubles and halves. The song says where the turns are, so the rate only changes where a
// turn of the old and of the new length begin together. The turns are counted on, so nothing jumps.
class SyncedRate
{
public:
    // length is one turn in quarter notes, before the change. Call at fixed samples.
    void follow (bool isMoved, int wanted, double length, double position)
    {
        if (! isMoved)
        {
            *this = {};
            return;
        }
        const double longer = length * std::exp2 (-std::min (now, wanted));
        if (wanted != now && started && std::floor (position / longer) != std::floor (last / longer))
        {
            const double before = cycles (position, length);
            now = wanted;
            offset += std::round (before - cycles (position, length));
        }
        last = position;
        started = true;
    }

    int octave() const { return now; }
    double cycles (double position, double length) const { return position / (length * std::exp2 (-now)) + offset; }

private:
    int now = 0;
    double offset = 0.0;   // whole turns
    double last = 0.0;
    bool started = false;
};

// What the LFOs add up to at one moment. SIZE, DENSITY, the rates, the four after them and the
// lengths and FREQ of the effects are in octaves. POSITION, RANGE, REACH, GAP, FLOW and WAVES are relative to their own
// value. DEPTH of SINK is in semitones, NOTES of RECAST is in notes, and the others are offsets.
struct Modulation
{
    float size = 0.0f;
    float density = 0.0f;
    float position = 0.0f;
    float texture = 0.0f;
    float mix = 0.0f;
    float reach = 0.0f;
    float wander = 0.0f;
    float shape = 0.0f;
    float reverse = 0.0f;
    float memory = 0.0f;
    float stretch = 0.0f;
    float radius = 0.0f;
    float gap = 0.0f;
    float glow = 0.0f;
    float diffuse = 0.0f;
    float tint = 0.0f;
    float flow = 0.0f;
    float swell = 0.0f;
    float waves = 0.0f;
    float expose = 0.0f;
    float blur = 0.0f;
    float spread = 0.0f;
    float jitter = 0.0f;
    float range = 0.0f;
    float roam = 0.0f;
    float width = 0.0f;
    float pan = 0.0f;
    float driftRate = 0.0f;
    float orbitRate = 0.0f;
    float tideRate = 0.0f;
    float imageRate = 0.0f;
    float bloom = 0.0f;
    float linger = 0.0f;
    float returns = 0.0f;
    float monoLow = 0.0f;
    float siftAmount = 0.0f;
    float siftTilt = 0.0f;
    float smearAmount = 0.0f;
    float smearLength = 0.0f;
    float combFreq = 0.0f;
    float combRing = 0.0f;
    float combAmount = 0.0f;
    float sinkDepth = 0.0f;
    float sinkTail = 0.0f;
    float recastAmount = 0.0f;
    float recastNotes = 0.0f;
    float recastBright = 0.0f;
    float auroraWidth = 0.0f;
    float auroraRate = 0.0f;

    static constexpr float octavesAtFullDepth = 2.0f;
    static constexpr float semitonesAtFullDepth = 12.0f;
    static constexpr float notesAtFullDepth = 7.0f;

    void add (ModTarget target, float amount)
    {
        switch (target)
        {
            case ModTarget::size:     size += octavesAtFullDepth * amount; break;
            case ModTarget::density:  density += octavesAtFullDepth * amount; break;
            case ModTarget::position: position += amount; break;
            case ModTarget::texture:  texture += amount; break;
            case ModTarget::mix:      mix += amount; break;
            case ModTarget::reach:    reach += amount; break;
            case ModTarget::wander:   wander += amount; break;
            case ModTarget::shape:    shape += amount; break;
            case ModTarget::reverse:  reverse += amount; break;
            case ModTarget::memory:   memory += amount; break;
            case ModTarget::stretch:  stretch += amount; break;
            case ModTarget::radius:   radius += amount; break;
            case ModTarget::gap:      gap += amount; break;
            case ModTarget::glow:     glow += amount; break;
            case ModTarget::diffuse:  diffuse += amount; break;
            case ModTarget::tint:     tint += amount; break;
            case ModTarget::flow:     flow += amount; break;
            case ModTarget::swell:    swell += amount; break;
            case ModTarget::waves:    waves += amount; break;
            case ModTarget::expose:   expose += amount; break;
            case ModTarget::blur:     blur += amount; break;
            case ModTarget::spread:   spread += amount; break;
            case ModTarget::jitter:   jitter += amount; break;
            case ModTarget::range:    range += amount; break;
            case ModTarget::roam:     roam += amount; break;
            case ModTarget::width:    width += amount; break;
            case ModTarget::pan:      pan += amount; break;
            case ModTarget::driftRate: driftRate += octavesAtFullDepth * amount; break;
            case ModTarget::orbitRate: orbitRate += octavesAtFullDepth * amount; break;
            case ModTarget::tideRate:  tideRate += octavesAtFullDepth * amount; break;
            case ModTarget::imageRate: imageRate += octavesAtFullDepth * amount; break;
            case ModTarget::bloom:     bloom += octavesAtFullDepth * amount; break;
            case ModTarget::linger:    linger += octavesAtFullDepth * amount; break;
            case ModTarget::returns:   returns += octavesAtFullDepth * amount; break;
            case ModTarget::monoLow:   monoLow += octavesAtFullDepth * amount; break;
            case ModTarget::siftAmount:  siftAmount += amount; break;
            case ModTarget::siftTilt:    siftTilt += amount; break;
            case ModTarget::smearAmount: smearAmount += amount; break;
            case ModTarget::smearLength: smearLength += octavesAtFullDepth * amount; break;
            case ModTarget::combFreq:    combFreq += octavesAtFullDepth * amount; break;
            case ModTarget::combRing:    combRing += octavesAtFullDepth * amount; break;
            case ModTarget::combAmount:  combAmount += amount; break;
            case ModTarget::sinkDepth:   sinkDepth += semitonesAtFullDepth * amount; break;
            case ModTarget::sinkTail:    sinkTail += octavesAtFullDepth * amount; break;
            case ModTarget::recastAmount: recastAmount += amount; break;
            case ModTarget::recastNotes:  recastNotes += notesAtFullDepth * amount; break;
            case ModTarget::recastBright: recastBright += amount; break;
            case ModTarget::auroraWidth:  auroraWidth += amount; break;
            case ModTarget::auroraRate:   auroraRate += amount; break;
            case ModTarget::off:      break;
        }
    }

    bool operator== (const Modulation&) const = default;
};

} // namespace nebula
