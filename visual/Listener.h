#pragma once

#include <array>
#include <vector>

namespace nebula::visual
{

// An attack heard in one third of the spectrum.
struct Attack
{
    float band = 0.0f;    // 0 to 47, where in the spectrum
    int third = 0;        // 0 = low, 1 = mid, 2 = high
    float power = 0.0f;   // 0 to 1
};

// What the picture knows about the sound. All values are smoothed and mostly 0 to 1.
struct Hearing
{
    static constexpr int bands = 48;

    float level = 0.0f, low = 0.0f, mid = 0.0f, high = 0.0f;
    float lowChange = 0.0f;                 // positive while low sound swells
    float flat = 0.3f;                      // 1 = noise
    float peaky = 0.5f;                     // 1 = a few pure tones
    float onsets = 0.0f;                    // attacks, in sixths of an attack per second
    float sustain = 0.5f;
    float centre = 0.4f;                    // where the energy sits, 0 = low
    float rich = 0.3f;                      // number of spectral peaks
    float gap = 0.0f;                       // share of silence
    float loudness = 1.0f;                  // 0.5 for very quiet playing, 1 for normal playing
    std::array<float, bands> energy {};
    std::array<float, 4> timbre {};         // -1 to 1, slow signature of the spectrum
    std::array<float, 6> formations { 0.17f, 0.17f, 0.17f, 0.17f, 0.16f, 0.16f };  // filament, cloud, vortex, cluster, branch, wave
    std::vector<Attack> attacks;            // since the last call
};

// Turns the sound that leaves Nebula into a Hearing. Call it away from the audio thread.
class Listener
{
public:
    static constexpr int blockSize = 2048;

    void prepare (double sampleRate);

    // block: the newest 2048 mono samples. seconds: time since the last call.
    const Hearing& hear (const float* block, float seconds);

private:
    void transform();
    std::array<float, 6> scores() const;

    Hearing now;
    std::array<float, blockSize> real {}, imaginary {}, window {};
    std::array<float, blockSize / 2> cosines {}, sines {};
    std::array<float, Hearing::bands + 1> edges {};
    std::array<float, Hearing::bands> previous {}, slow {};
    std::array<float, 3> usualChange {}, wait {};
    float reference = 0.01f;
    float peakDb = -30.0f;
};

} // namespace nebula::visual
