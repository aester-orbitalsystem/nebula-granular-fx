#pragma once

#include "FxParams.h"
#include "SpectralLine.h"

namespace nebula::fx
{

// AURORA: every frequency has its own place between left and right, and drifts. The lows stay in the middle, and
// nothing is lost in mono.
class AuroraLine : public SpectralLine<AuroraLine>
{
public:
    void set (float newWidth, float newRate) { width = newWidth; speed = newRate; }

private:
    friend class SpectralLine<AuroraLine>;
    template <typename, int> friend class LineSwitch;

    static constexpr std::size_t numWaves = 4;
    // What the waves are at one frequency when they stand still, and how far this frequency may leave the middle.
    struct Shape { std::array<float, numWaves> sines, cosines; float reach; };

    void shapeSpectrum();
    void forget();
    void move (int, int from, int to);

    float width = 0.0f, speed = 0.0f;
    float most = 0.0f, drive = 0.0f, gain = 1.0f;       // for this spectrum
    std::vector<Shape> shapes;
    std::array<double, numWaves> places {};             // how far each wave has travelled, in turns
    std::array<float, numWaves> sines {}, cosines {};
    double energyBefore = 0.0, energyAfter = 0.0;
    LevelMatch match;
};

class Aurora
{
public:
    void prepare (double sampleRate);
    void start (const FxValues::Aurora& v) { lines.start (v.on ? 0 : Lines::through); }   // the first values, without a blend
    void advance (const FxValues::Aurora&);                                                // every interval samples
    void process (float* left, float* right, int numSamples) { lines.process (left, right, numSamples); }

    int latency() const { return lines.latency(); }
    double tailSeconds() const { return lines.lineSeconds(); }

private:
    using Lines = LineSwitch<AuroraLine, 1>;
    Lines lines;
};

} // namespace nebula::fx
