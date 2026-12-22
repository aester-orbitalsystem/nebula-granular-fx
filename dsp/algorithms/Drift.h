#pragma once

#include "../scheduler/NoteDivision.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>

namespace nebula
{

struct DriftParams
{
    float reachMs = 500.0f;             // how far past POSITION the currents go
    float rateHz = 0.1f;                // cycles per second, in FREE
    float wander = 0.5f;                // 0 = the currents move as one, 1 = each on its own
    NoteLength reachNote { .quarters = 1.0 };   // these two replace reachMs and rateHz in SYNC
    NoteLength rateNote { .bars = 2.0 };
    bool reverse = false;               // currents moving into the past read their grains backwards
};

// DRIFT: grains take turns on four "currents", each a delay that glides slowly between POSITION and
// POSITION + REACH. There is nothing random, so the same song always gives the same result.
namespace drift
{
inline constexpr int numCurrents = 4;

struct Point
{
    double place = 0.0;   // 0 to 1: from POSITION to the end of REACH
    double slope = 0.0;   // change of place per cycle; above zero = moving into the past
};

// The sum of three slow waves. In SYNC they have whole-number speeds, so each cycle is the same. In FREE
// they never line up again.
struct Path
{
    std::array<double, 3> speed;
    std::array<double, 3> start;

    static constexpr std::array<double, 3> level { 0.6, 0.25, 0.15 };

    Point at (double cycles) const
    {
        constexpr double turn = 2.0 * std::numbers::pi;
        Point p { .place = 0.5 };
        for (std::size_t i = 0; i < level.size(); ++i)
        {
            const double angle = turn * (speed[i] * cycles + start[i]);
            p.place -= 0.5 * level[i] * std::cos (angle);
            p.slope += 0.5 * level[i] * turn * speed[i] * std::sin (angle);
        }
        return p;
    }

    constexpr double steepest() const
    {
        double sum = 0.0;
        for (std::size_t i = 0; i < level.size(); ++i)
            sum += std::numbers::pi * level[i] * speed[i];
        return sum;
    }
};

inline constexpr Path sharedFree { { 1.0, 1.618, 2.414 }, { 0.0, 0.0, 0.0 } };
inline constexpr Path sharedSynced { { 1.0, 2.0, 3.0 }, { 0.0, 0.0, 0.0 } };

inline constexpr std::array<Path, numCurrents> ownFree { {
    { { 1.00, 1.732, 2.236 }, { 0.00, 0.30, 0.70 } },
    { { 0.83, 1.414, 2.646 }, { 0.27, 0.85, 0.10 } },
    { { 1.17, 1.533, 2.080 }, { 0.52, 0.15, 0.45 } },
    { { 0.71, 1.876, 2.303 }, { 0.76, 0.60, 0.90 } },
} };
inline constexpr std::array<Path, numCurrents> ownSynced { {
    { { 1.0, 2.0, 3.0 }, { 0.00, 0.30, 0.70 } },
    { { 1.0, 3.0, 2.0 }, { 0.27, 0.85, 0.10 } },
    { { 1.0, 2.0, 3.0 }, { 0.52, 0.15, 0.45 } },
    { { 1.0, 3.0, 2.0 }, { 0.76, 0.60, 0.90 } },
} };

// WANDER blends from the shared path to the current's own, so turning it never makes a current jump.
inline Point currentAt (int current, double cycles, float wander, bool synced)
{
    const auto shared = (synced ? sharedSynced : sharedFree).at (cycles);
    const auto own = (synced ? ownSynced : ownFree)[static_cast<std::size_t> (current)].at (cycles);
    return { std::clamp (std::lerp (shared.place, own.place, static_cast<double> (wander)), 0.0, 1.0),
             std::lerp (shared.slope, own.slope, static_cast<double> (wander)) };
}

// The largest slope any current can have.
inline double steepest (float wander, bool synced)
{
    double own = 0.0;
    for (const auto& path : synced ? ownSynced : ownFree)
        own = std::max (own, path.steepest());
    return std::lerp ((synced ? sharedSynced : sharedFree).steepest(), own, static_cast<double> (wander));
}
}

} // namespace nebula
