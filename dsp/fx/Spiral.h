#pragma once

#include "FxParams.h"
#include "SpectralLine.h"

namespace nebula::fx
{

// SPIRAL: dips and peaks an octave apart all climb, or all fall. Each one is born at one end and dies at the other, so
// the movement never ends. It has no delay.
class Spiral
{
public:
    void prepare (double sampleRate);
    void start (const FxValues::Spiral&);     // the first values, without a blend
    void advance (const FxValues::Spiral&);   // every interval samples
    void process (float* left, float* right, int numSamples);

    double tailSeconds() const { return engaged ? 0.05 : 0.0; }

private:
    static constexpr int numDips = 7, numBells = 2 * numDips;   // a peak between two dips
    static constexpr int step = 32;                             // samples between two shapes of the bells

    // A filter that lifts or lowers the sound around one frequency (state variable, trapezoidal).
    struct Bell
    {
        using Both = std::array<float, 2>;   // left and right
        struct Shape { Both a1 {}, a2 {}, a3 {}, lift {}; };
        Shape now {}, change {};             // change is added at every sample, so nothing steps
        Both first {}, second {};
        void aim (const Shape& target, bool atOnce)
        {
            for (const auto part : { &Shape::a1, &Shape::a2, &Shape::a3, &Shape::lift })
                for (std::size_t c = 0; c < 2; ++c)
                {
                    if (atOnce)
                        (now.*part)[c] = (target.*part)[c];
                    (change.*part)[c] = ((target.*part)[c] - (now.*part)[c]) / step;
                }
        }
        void run (Both& sound)
        {
            for (std::size_t c = 0; c < 2; ++c)
            {
                now.a1[c] += change.a1[c];
                now.a2[c] += change.a2[c];
                now.a3[c] += change.a3[c];
                now.lift[c] += change.lift[c];
                const float v3 = sound[c] - second[c], v1 = now.a1[c] * first[c] + now.a2[c] * v3, v2 = second[c] + now.a2[c] * first[c] + now.a3[c] * v3;
                first[c] = 2.0f * v1 - first[c];
                second[c] = 2.0f * v2 - second[c];
                sound[c] += now.lift[c] * v1;
            }
        }
    };

    void clear();
    void shape (bool atOnce);

    double rate = 48000.0;
    bool engaged = false, isFirst = true, isShaped = false;
    std::array<Bell, static_cast<std::size_t> (numBells)> bells;
    double place = 0.0, perSample = 0.0;   // octaves, up to numDips
    double behind = 0.0, catchUp = 0.0;    // what is left of a jump of the song, in octaves
    float depth = 0.0f, wantedDepth = 0.0f;
    float gain = 1.0f, gainStep = 0.0f;
    int untilShape = 0;
    double energyBefore = 0.0, energyAfter = 0.0;
    double heard = 0.0;                    // seconds of sound since it was switched on
    LevelMatch match;
    LinearRamp blend;
};

} // namespace nebula::fx
