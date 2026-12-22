#pragma once

#include "FxParams.h"
#include "SpectralLine.h"

namespace nebula::fx
{

// SIFT: every frequency below a threshold is cut to nothing, and the others stay as they are. The threshold follows
// the loudest frequency of the last moments.
class SiftLine : public SpectralLine<SiftLine>
{
public:
    void set (float newAmount, float newTilt) { amount = newAmount; tilt = newTilt; }

private:
    friend class SpectralLine<SiftLine>;
    template <typename, int> friend class LineSwitch;

    void shapeSpectrum();
    void forget();
    void measure (int, int from, int to);
    void cut (int, int from, int to);
    float baseThreshold() const;             // in dB, where TILT does nothing
    float leanAt (int bin) const { return -frameSlope * octaves[static_cast<std::size_t> (bin)]; }

    float amount = 0.0f, tilt = 0.0f;
    float frameAmount = 0.0f, frameTilt = 0.0f, frameSlope = 0.0f;
    std::vector<float> octaves;             // of each bin, above the middle of TILT
    std::vector<float> power;               // before the cut
    float peak = 0.0f, tiltedPeak = 0.0f;   // of this spectrum, as power and in dB
    float loudest = 0.0f, tiltedLoudest = 0.0f;
};

class Sift
{
public:
    void prepare (double sampleRate);
    void start (const FxValues::Sift& v) { lines.start (choice (v)); }   // the first values, without a blend
    void advance (const FxValues::Sift&);                                // every interval samples
    void process (float* left, float* right, int numSamples) { lines.process (left, right, numSamples); }

    int latency() const { return lines.latency(); }
    double tailSeconds() const { return lines.lineSeconds(); }

private:
    static constexpr int numSizes = 4, smallest = 512;
    using Lines = LineSwitch<SiftLine, numSizes>;
    static int choice (const FxValues::Sift&);
    Lines lines;
};

// How many times larger spectra are at high sample rates, so they last as long.
int sizeFactor (double sampleRate);

} // namespace nebula::fx
