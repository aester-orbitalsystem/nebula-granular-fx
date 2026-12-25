#pragma once

#include "../spectrum/SplitFourier.h"

#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <vector>

namespace nebula::fx
{

// The frequencies below 1000 Hz, seen through windows four and two times as long as RECAST's own, so that two low notes
// stay apart. Works on the sound at a sixteenth of its rate, which makes it light.
class SteadyLines
{
public:
    using Complex = std::complex<float>;

    static constexpr float splitHz = 350.0f, highestHz = 1000.0f;

    struct Line
    {
        float hz, power;         // a sine of level 1 gives 1
        Complex left, right;     // with the phase in the middle of the window
        float steady;            // 1 for a frequency that goes on alone, as it was a twelfth of a second before
    };

    // shortSize is that of the window to refine, hop the way between two spectra, both in samples.
    void prepare (double sampleRate, int shortSize, int hop);
    void forget();

    // How far the middle of a window must be behind the newest sample.
    int lookahead() const { return factor * (longSize / 2 + halfTaps); }

    int step() const { return factor; }

    // Every sample of a ring whose length is a power of two, in order. Works when time is a multiple of the factor.
    void hear (const std::array<std::vector<float>, 2>& ring, std::int64_t time);

    // One spectrum in parts. The window is around middle, a multiple of the factor.
    void take (int band, std::int64_t middle);
    void transform (int band, int pass, int from, int to) { fouriers[static_cast<std::size_t> (band)].run (pass, from, to); }
    void find (float least);     // the lines above this power

    int passesOf (int band) const { return fouriers[static_cast<std::size_t> (band)].numPasses(); }
    static constexpr int sizeOf (int band) { return longSize >> band; }
    const std::vector<Line>& found() const { return lines; }

private:
    static constexpr int longSize = 1024;                  // of the slower samples, 16384 at 48 kHz
    static constexpr int halfTaps = 10;                    // of the filter before them, in slower samples
    static constexpr int bins = 192, before = 16;          // spectra that are kept, a quarter of the long window back

    struct Spectrum { std::array<Complex, static_cast<std::size_t> (bins)> left {}, right {}; };

    double slowRate = 3000.0;
    int factor = 16;
    std::vector<float> taps;
    std::vector<Complex> slow;                             // a ring, left as the real part
    std::array<SplitFourier, 2> fouriers;
    std::array<std::vector<float>, 2> windows;
    std::array<std::array<Spectrum, static_cast<std::size_t> (before + 1)>, 2> spectra {};
    std::size_t newest = 0;
    double hopSeconds = 0.0;
    std::vector<Line> lines;
};

} // namespace nebula::fx
