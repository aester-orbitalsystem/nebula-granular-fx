#pragma once

#include "../output/LinearRamp.h"
#include "../scheduler/GrainScheduler.h"
#include "../scheduler/NoteDivision.h"

#include <array>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace nebula
{

struct HaloParams
{
    float glow = 0.45f;                    // 0 = the grains alone, 1 = the halo alone
    float diffuse = 0.15f;                 // how far the energy of each note spreads around it
    float bloomMs = 2000.0f;               // how long the halo takes to fall by 60 dB
    NoteLength bloomNote { .bars = 1.0 };  // replaces bloomMs in SYNC
    float tint = 0.0f;                     // -1 = darker, 1 = brighter
};

// HALO: measures the spectrum of the summed grains and plays it again as long grains without an attack.
// Two layers make up the halo. In the steady one every partial keeps its own frequency. In the diffuse one
// the energy is spread to both sides and the phases are free. Nothing is fed back, so it cannot build up.
class HaloMixer
{
public:
    static constexpr int interval = 64;   // samples between two calls of advance

    void prepare (double sampleRate);
    void reset();

    // diffuse, tint and bloom apply from the next spectrum on. When off, the halo fades out and stops working.
    void set (bool on, float glow, float diffuse, float bloomSeconds, float tint);
    bool isWorking() const { return working; }

    // Call at fixed samples. Does a small part of the work each time, so no single buffer has to carry it all.
    void advance();
    void process (float* left, float* right, int numSamples);

    // How long the halo sounds after the grains have ended.
    double tailSeconds() const { return bloom + 2.0 * static_cast<double> (size) / rate; }

private:
    using Complex = std::complex<float>;

    // One small part of the work on a spectrum. The parts run in order.
    struct Part
    {
        void (HaloMixer::*work) (int which, int from, int to);
        int which, from, to;
        double after;   // the cost of all parts before this one
    };

    void clear();
    void takeFrame (int, int from, int to);
    void transform (int pass, int from, int to);
    void measure (int, int from, int to);
    void hold (int, int from, int to);
    void findPartials (int, int from, int to);
    void turnPartials (int, int, int);
    void scatter (int channel, int from, int to);
    void gather (int channel, int from, int to);
    void build (int, int from, int to);
    void addFrame (int, int from, int to);

    double rate = 48000.0;
    int size = 0, hop = 0, bins = 0;       // of one spectrum
    int passes = 0;                        // of one Fourier transform
    std::vector<Part> parts;
    double wholeCost = 0.0;
    std::array<std::vector<Complex>, 2> buffers;      // the transform goes back and forth between these
    std::vector<Complex> twiddles;
    std::vector<float> window, octave, width, apart;
    std::array<std::vector<float>, 2> input, output;
    std::array<std::vector<double>, 2> measured, held, diffused;
    std::vector<double> difference;
    double gathered = 0.0;
    std::vector<Complex> before;          // the last spectrum, as one channel
    std::vector<float> frequency, phase, steadiness;  // of the partial at each bin: turns per hop, and turns
    std::vector<int> peaks;
    std::vector<Complex> circle;
    std::int64_t time = 0;
    std::size_t partsDone = 0;
    bool working = false, hasBefore = false, silent = true;
    double evenly = 0.0, tinted = 0.0, scale = 1.0;
    double bloom = 2.0;
    float diffuse = 0.0f, tint = 0.0f;
    float frameDiffuse = 0.0f, frameTint = 0.0f;
    double falling = 0.0, rising = 1.0;
    LinearRamp core, halo;
    Random random;
};

} // namespace nebula
