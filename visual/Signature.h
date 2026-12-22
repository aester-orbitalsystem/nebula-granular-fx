#pragma once

#include <array>

namespace nebula::visual
{

// What the algorithm in use does now, as the engine really does it, so the nebula can show it.
// Give the values after modulation, and with SYNC the lengths the notes have at the current tempo.
// Only the part of the algorithm in use is read.
struct Signature
{
    enum class Algorithm { none, drift, orbit, halo, tide, afterimage };

    struct Drift
    {
        struct Current
        {
            float delaySeconds = 0.0f;   // how far back it reads now, like GrainStart
            float speed = 0.0f;          // seconds per second, above zero = moving into the past
        };
        std::array<Current, 4> currents {};
    };

    struct Orbit
    {
        float radius = 0.0f;               // 0 to 1
        int resonance = 0;                 // 0 = 1:1:1, 1 = 4:2:1, 2 = 4:3:2
        float cycle = 0.0f;                // 0 to 1: how far the cycle of all three satellites is
        std::array<float, 3> heard {};     // peak of the input at the moment each satellite reads
    };

    struct Halo { float glow = 0.0f, diffuse = 0.0f, bloomSeconds = 2.0f, tint = 0.0f; };

    struct Tide
    {
        float flowSeconds = 0.0f, swell = 0.0f, waves = 1.0f;
        float cycle = 0.0f;                // 0 to 1
    };

    struct Afterimage
    {
        struct Image { float pan = 0.0f, level = 0.0f, blur = 0.0f; };   // level 0 = not there
        float expose = 0.0f;
        float heard = 0.0f;                // peak of the input where the grains read
        std::array<Image, 8> images {};    // an image is known by its pan, which must stay the same while it lasts
    };

    Algorithm algorithm = Algorithm::none;
    Drift drift;
    Orbit orbit;
    Halo halo;
    Tide tide;
    Afterimage afterimage;
};

} // namespace nebula::visual
