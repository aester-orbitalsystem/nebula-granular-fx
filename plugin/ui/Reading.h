#pragma once

#include "../../dsp/telemetry/VisualFeed.h"
#include "HeardBands.h"

#include <vector>

namespace nebula::ui
{

// What the engine does now, for the pictures in ADV. Once the host stops calling the plugin, it is worked out
// from the settings.
struct Reading
{
    float seconds = 0.0f;         // since the last one
    float time = 0.0f;            // for the slow waves in the threads: those of a multiple of 0.05 radians a second never jump
    float grainMs = 0.0f;
    float overlap = 0.0f;
    float level = 0.0f;           // of the processed sound, from 0 for silence to 1
    ReadZone zone;
    VisualFeed::Peaks peaks {};   // the newest first
    std::vector<GrainEvent> grains;

    bool running = false;
    HeardBands bands;                                       // of the grains, before the algorithms
    std::array<HeardBands, orbit::numSatellites> satellites;
    float overall = 0.0f;         // how bright all the bands are together
    float presence = 0.0f;        // 0 in silence, 1 with sound, and slowly from one to the other
    AlgorithmNow algorithm;
    afterimage::Pictures images {};
    afterimage::Forms forms {};
};

// Evenly spread, without a pattern that the eye would see.
inline float scattered (int number)
{
    const float turns = 0.618034f * static_cast<float> (number) + 0.1f;
    return turns - std::floor (turns);
}

} // namespace nebula::ui
