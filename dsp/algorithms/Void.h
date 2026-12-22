#pragma once

#include "../scheduler/NoteDivision.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace nebula
{

struct VoidParams
{
    float hollow = 0.65f;               // 0 to 1: width of the empty zone. At 0 there is none
    float rim = 0.6f;                   // 0 to 1: how tightly the grains gather at its edges
    float rateHz = 0.25f;               // there and back per second, roughly, in FREE
    float fallMs = 400.0f;              // how much further back the grains furthest from the edge read
    NoteLength rateNote { .bars = 2.0 };        // these two replace rateHz and fallMs in SYNC
    NoteLength fallNote { .quarters = 0.5 };
};

// VOID: an empty zone wanders through the stereo field. Grains that would play there are pushed to its
// edges. The further behind the edge a grain ends up, the softer, darker and older it is.
namespace voids
{
inline constexpr float widest = 2.0f;          // half the width at HOLLOW 1. Beyond 1 it covers both sides
inline constexpr float farLevelDb = -14.0f;
inline constexpr float crossing = 0.25f;       // how suddenly the grains change sides when the zone is wide
inline constexpr float lostDb = 1.5f;          // what the sound loses on average in brightness and width, measured on recordings
inline constexpr float fullFrom = 0.25f;       // below this HOLLOW the whole effect fades out

// The same step of the path always gives the same value, so a loop in the song repeats exactly.
inline float randomAt (std::int64_t step, std::uint64_t salt)
{
    std::uint64_t z = (static_cast<std::uint64_t> (step) + salt) * 0x9e3779b97f4a7c15ull;
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return static_cast<float> ((z ^ (z >> 31)) >> 40) * 0x1.0p-24f;
}

// Where the zone goes next, from -1 to 1. It changes sides most of the time, but not always.
inline float destination (std::int64_t step)
{
    const bool usual = randomAt (step, 0x51) < 0.75f;
    const float side = ((step & 1) == 0) == usual ? 1.0f : -1.0f;
    return side * (0.3f + 0.5f * randomAt (step, 0xa7));
}

// The middle of the zone. It passes one destination every half cycle.
inline float centreAt (double cycles)
{
    const double at = 2.0 * cycles;
    const double step = std::floor (at);
    const auto t = static_cast<float> (at - step);
    const auto number = static_cast<std::int64_t> (step);
    return std::lerp (destination (number), destination (number + 1), t * t * (3.0f - 2.0f * t));
}

struct Spot
{
    float pan = 0.0f;        // -1 = left, 1 = right
    float distance = 0.0f;   // behind the edge, 0 to 1
};

inline float levelAt (float distance) { return std::pow (10.0f, farLevelDb * distance / 20.0f); }
inline double cutoffAt (float distance) { return 18000.0 * std::pow (0.05, static_cast<double> (distance)); }

// The space around the zone at one moment.
struct Field
{
    float left = -1.0f, right = 1.0f;   // the edges
    float share = 0.5f;                 // of the grains to the left of the zone
    float bend = 1.0f;
    float amount = 0.0f;

    static Field at (float centre, float hollow, float rim)
    {
        const float half = widest * hollow;
        Field f;
        f.left = std::max (-1.0f, centre - half);
        f.right = std::min (1.0f, centre + half);
        f.share = std::clamp (0.5f + 0.5f * centre / std::max (crossing, 1.0f - half), 0.0f, 1.0f);
        f.bend = std::pow (14.0f, rim);
        f.amount = std::min (1.0f, hollow / fullFrom);
        return f;
    }

    // Grains share the space evenly: turn is from 0 to 1, and close values give close places.
    Spot spot (float turn) const
    {
        const bool isLeft = turn < share;
        const float along = isLeft ? (share - turn) / share : (turn - share) / (1.0f - share);
        const float behind = std::pow (along, bend);
        const float pan = isLeft ? left - behind * (left + 1.0f) : right + behind * (1.0f - right);
        return { amount * std::clamp (pan, -1.0f, 1.0f), amount * behind };
    }
};

// Spreads consecutive grains evenly over the space, whatever their number.
inline float turnOf (std::int64_t grain)
{
    const double turns = static_cast<double> (grain) * 0.6180339887498949 + 0.31;
    return static_cast<float> (turns - std::floor (turns));
}

// The gain that keeps the level of the grains even. related is how much grains of the same moment are
// alike, which ends over relatedSeconds as they read
// further apart.
inline float evenGain (const Field& field, float overlap, float related, double fallSeconds, double relatedSeconds)
{
    constexpr int points = 16;
    float leftSum = 0.0f, rightSum = 0.0f, power = 0.0f, leftAll = 0.0f, rightAll = 0.0f, powerAll = 0.0f;
    for (int i = 0; i < points; ++i)
    {
        const auto spot = field.spot ((static_cast<float> (i) + 0.5f) / points);
        const float level = levelAt (spot.distance);
        const float alike = related * static_cast<float> (std::exp (-spot.distance * fallSeconds / relatedSeconds));
        const float toLeft = std::sqrt (1.0f - spot.pan) * alike, toRight = std::sqrt (1.0f + spot.pan) * alike;
        leftAll += toLeft;
        rightAll += toRight;
        powerAll += 1.0f - alike * alike;
        leftSum += level * toLeft;
        rightSum += level * toRight;
        power += level * level * (1.0f - alike * alike);
    }
    const auto total = [overlap] (float l, float r, float rest)
    {
        const float sum = 0.5f * overlap / points;                    // mean of a Hann window
        return 0.5f * sum * sum * (l * l + r * r) + 0.375f * overlap * rest / points;   // and its mean square
    };
    const float whole = total (leftAll, rightAll, powerAll), kept = total (leftSum, rightSum, power);
    const float madeUp = std::pow (10.0f, lostDb * field.amount / 20.0f);
    return madeUp * std::min (2.5f, std::sqrt (whole / std::max (1.0e-9f, kept))) / std::max (1.0f, std::sqrt (whole));
}
}

} // namespace nebula
