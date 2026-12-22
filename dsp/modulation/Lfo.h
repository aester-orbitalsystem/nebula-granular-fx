#pragma once

#include "../scheduler/NoteDivision.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>

namespace nebula
{

enum class LfoShape { sine, triangle, rampUp, rampDown, square };
enum class ModTarget { off, size, density, position, texture, mix, reach, wander, shape, reverse, memory, stretch, radius, gap, glow, diffuse, tint, flow, swell, waves, expose, blur, spread, jitter, range, roam, width, pan };
inline constexpr std::size_t numModTargets = 28;

struct LfoParams
{
    ModTarget target = ModTarget::off;
    LfoShape shape = LfoShape::sine;
    float rateHz = 0.5f;                  // in FREE
    NoteLength rateNote { .bars = 1.0 };  // length of one cycle in SYNC
    float depth = 0.0f;                   // -1 to 1
    float phase = 0.0f;                   // 0 to 1 cycle
};

// From -1 to 1. cycles is any number of cycles; only its fraction matters.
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
    }
    return 0.0f;
}

// Counts cycles at a rate in Hz. Counting whole samples from the last rate change makes the result
// independent of the buffer size.
class FreePhase
{
public:
    void reset() { start = turns = 0.0; elapsed = 0; }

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

// What the LFOs add up to at one moment. SIZE and DENSITY are in octaves, POSITION, RANGE, REACH, GAP, FLOW and WAVES are
// relative to their own value, and the others are offsets.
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

    static constexpr float octavesAtFullDepth = 2.0f;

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
            case ModTarget::off:      break;
        }
    }

    bool operator== (const Modulation&) const = default;
};

} // namespace nebula
