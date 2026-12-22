#pragma once

#include "../output/LinearRamp.h"
#include "../scheduler/NoteDivision.h"
#include "../spectrum/SplitFourier.h"
#include "../spectrum/SplitWork.h"

#include <array>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace nebula
{

struct TideParams
{
    float flowMs = 250.0f;                      // how far a region falls behind at the crest of a wave
    float rateHz = 0.15f;                       // waves per second, in FREE
    NoteLength flowNote { .quarters = 0.5 };    // these two replace flowMs and rateHz in SYNC
    NoteLength rateNote { .bars = 2.0 };
    float swell = 0.4f;                         // how much a region rises at the crest
    float waves = 1.0f;                         // how many waves there are at once, from the lows to the highs
};

namespace tide
{
inline constexpr double mostFlowSeconds = 8.0;
inline constexpr float fewestWaves = 0.5f, mostWaves = 4.0f;
}

// TIDE: keeps the last spectra of the summed grains, and lets every region of frequencies read its own one.
// Waves travel from the lows to the highs. At a crest a region reads further back, and rises.
class TideMixer
{
public:
    static constexpr int interval = 64;   // samples between two calls of advance

    void prepare (double sampleRate);
    void reset();

    // The values apply from the next spectrum on. When off, or when neither FLOW nor SWELL does anything,
    // the grains pass through untouched.
    void set (bool on, double flowSeconds, float swell, float waves);

    // While engaged, the output is late by latency() samples.
    bool isEngaged() const { return engaged; }
    int latency() const { return size + hop; }

    // Call at fixed samples. cycles is the place of the waves heard samplesAhead() from now.
    void advance (double cycles);
    double samplesAhead() const { return size / 2 + hop; }

    void process (float* left, float* right, int numSamples);
    // The untouched grains, but as late as the output. Call before process, with the same samples.
    void makeLate (const float* left, const float* right, float* lateLeft, float* lateRight, int numSamples);

    double cycles() const { return cyclesNow; }   // where the waves are
    double tailSeconds() const { return wantedOn || engaged ? flow + 2.0 * static_cast<double> (size) / rate : 0.0; }

private:
    using Complex = std::complex<float>;

    void takeFrame (int, int from, int to);
    void transform (int pass, int from, int to);
    void store (int, int from, int to);
    void placeWaves (int, int from, int to);
    void findPeaks (int, int from, int to);
    void settle (int, int from, int to);
    void turnTo (int back, int bin, int from, int to);
    void build (int, int from, int to);
    void addFrame (int, int from, int to);

    void clear();
    Complex read (std::size_t channel, int lag, int bin) const;
    Complex readBoth (int lag, int bin) const;

    double rate = 48000.0;
    int size = 0, hop = 0, bins = 0;        // of one spectrum
    SplitWork<TideMixer> work;
    SplitFourier fourier;
    std::vector<float> window, place;       // place of each bin, from 0 for the lows to 1 for the highs
    std::vector<float> wave;                // one cycle: 0 between the waves, 1 at the crest
    std::array<std::vector<float>, 2> input, output;   // rings of twice the size
    std::array<std::vector<Complex>, 2> history;
    int capacity = 0, newest = 0, held = 0; // spectra
    int quiet = 0;                          // spectra since the last sound
    std::vector<int> wanted, lag;           // spectra each bin reads back
    std::vector<float> strength;
    std::vector<int> peaks;
    int settledBins = 0, settledPeaks = 0;
    std::vector<Complex> turn, heard;       // keeps every partial continuous when its lag changes
    std::int64_t time = 0;
    bool engaged = false, silent = true;
    double flow = 0.0, cyclesNow = 0.0;
    float swell = 0.0f, waves = 1.0f;
    float frameFlow = 0.0f, frameSwell = 0.0f, frameWaves = 1.0f, frameCycles = 0.0f;
    double before = 0.0, after = 0.0;       // energy of one frame, without and with SWELL
    int warmUp = 0;                         // samples until the output has real sound
    bool wantedOn = false;                  // takes effect at the next advance
    LinearRamp blend, lateness;
};

} // namespace nebula
