#pragma once

#include "../scheduler/NoteDivision.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>

namespace nebula
{

// How many turns the satellites make for each other. Projects store the index, so add new ones at the end.
enum class Resonance { oneOneOne, oneTwoFour, twoThreeFour };

struct OrbitParams
{
    float radius = 0.6f;                        // size of the orbits: how wide and how far they go
    float rateHz = 0.1f;                        // turns per second of the outer satellite, in FREE
    float gapMs = 250.0f;                       // each satellite reads this much further back than the last
    NoteLength rateNote { .bars = 2.0 };        // these two replace rateHz and gapMs in SYNC
    NoteLength gapNote { .quarters = 0.5 };
    Resonance resonance = Resonance::oneTwoFour;
    bool together = false;                      // in SYNC, all three play on every line and not in turn
};

// ORBIT: grains are shared between three satellites that circle in front of the listener. There is nothing
// random, so the same song always gives the same result.
namespace orbit
{
inline constexpr int numSatellites = 3;   // inner, middle, outer

struct Place
{
    float pan = 0.0f;        // -1 = left, 1 = right
    float distance = 0.0f;   // 0 = close, 1 = as far as it goes
};

using Places = std::array<Place, numSatellites>;

// After two turns of the outer satellite every one is back where it started. Counting in that cycle keeps
// all speeds whole, so the count can wrap.
inline constexpr double turnsPerCycle = 2.0;

inline double turnsInCycle (Resonance resonance, int satellite)
{
    constexpr std::array<std::array<double, numSatellites>, 3> turns { { { 2, 2, 2 }, { 8, 4, 2 }, { 4, 3, 2 } } };
    return turns[static_cast<std::size_t> (resonance)][static_cast<std::size_t> (satellite)];
}

inline float sizeOf (int satellite)
{
    constexpr std::array<float, numSatellites> sizes { 0.7f, 0.85f, 1.0f };
    return sizes[static_cast<std::size_t> (satellite)];
}

// They start a third of a turn apart. Every orbit passes right in front of the listener.
inline Place placeAt (int satellite, double cycles, Resonance resonance, float radius)
{
    const double turns = cycles * turnsInCycle (resonance, satellite) + satellite / 3.0;
    const double angle = 2.0 * std::numbers::pi * (turns - std::floor (turns));
    const float size = radius * sizeOf (satellite);
    return { size * static_cast<float> (std::sin (angle)), 0.5f * size * static_cast<float> (1.0 - std::cos (angle)) };
}
}

// Places the three satellites in the stereo field: to the side, and quieter and darker with distance.
class OrbitMixer
{
public:
    static constexpr int interval = 64;   // samples between two calls of moveTo
    static constexpr float farLevelDb = -9.0f;

    void prepare (double sampleRate)
    {
        dulling = static_cast<float> (1.0 - std::exp (-2.0 * std::numbers::pi * farCutoff / sampleRate));
        easing = static_cast<float> (1.0 - std::exp (-interval / (easeSeconds * sampleRate)));
        reset();
    }

    void reset()
    {
        low.fill ({});
        fresh = true;
    }

    // Call at fixed samples. The satellites glide there, so a jump in the song does not click.
    void moveTo (const orbit::Places& places, float radius)
    {
        const float level = evenLevel (radius);
        for (std::size_t i = 0; i < places.size(); ++i)
        {
            const auto& place = places[i];
            const float gain = level * std::pow (10.0f, farLevelDb * place.distance / 20.0f);
            const Gains wanted { gain * std::sqrt (std::max (0.0f, 1.0f - place.pan)), gain * std::sqrt (std::max (0.0f, 1.0f + place.pan)),
                                 gain * (1.0f - std::abs (place.pan)), place.distance };
            for (std::size_t k = 0; k < wanted.size(); ++k)
            {
                auto& glide = glides[i][k];
                glide.eased = fresh ? wanted[k] : glide.eased + easing * (wanted[k] - glide.eased);
                if (fresh)
                    glide.now = glide.eased;
                glide.step = (glide.eased - glide.now) / interval;
            }
        }
        fresh = false;
    }

    // Adds one satellite to the output.
    void add (int satellite, const float* left, const float* right, float* outLeft, float* outRight, int numSamples)
    {
        const auto index = static_cast<std::size_t> (satellite);
        auto& [toLeft, toRight, width, distance] = glides[index];
        auto& [lowLeft, lowRight] = low[index];
        for (int i = 0; i < numSamples; ++i)
        {
            lowLeft += dulling * (left[i] - lowLeft);
            lowRight += dulling * (right[i] - lowRight);
            const float far = distance.next();
            const float l = left[i] + far * (lowLeft - left[i]);
            const float r = right[i] + far * (lowRight - right[i]);
            // The stereo image narrows towards the side, so nothing from the other channel is lost.
            const float middle = 0.5f * (l + r);
            const float side = 0.5f * (l - r) * width.next();
            outLeft[i] += toLeft.next() * middle + side;
            outRight[i] += toRight.next() * middle - side;
        }
    }

private:
    static constexpr double farCutoff = 2500.0;
    static constexpr double easeSeconds = 0.008;

    struct Glide
    {
        float next() { return now += step; }
        float now = 0.0f, eased = 0.0f, step = 0.0f;
    };
    using Gains = std::array<float, 4>;   // left, right, width, distance

    // Makes up for the level lost to distance, averaged over a turn: the mean of exp (-x (1 - cos a)) is
    // exp (-x) times the Bessel function I0 (x), here as its series.
    static float evenLevel (float radius)
    {
        float power = 0.0f;
        for (int i = 0; i < orbit::numSatellites; ++i)
        {
            const float x = -farLevelDb * std::numbers::ln10_v<float> / 20.0f * radius * orbit::sizeOf (i);
            const float q = 0.25f * x * x;
            power += std::exp (-x) * (1.0f + q * (1.0f + q * (0.25f + q / 36.0f))) / orbit::numSatellites;
        }
        return 1.0f / std::sqrt (power);
    }

    std::array<std::array<Glide, 4>, orbit::numSatellites> glides {};
    std::array<std::array<float, 2>, orbit::numSatellites> low {};
    float dulling = 1.0f, easing = 1.0f;
    bool fresh = true;
};

} // namespace nebula
