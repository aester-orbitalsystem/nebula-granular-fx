#pragma once

#include "FxParams.h"
#include "SpectralLine.h"

namespace nebula::fx
{

// SINK: a loop of soft echoes whose time slowly grows and shrinks. While it grows, everything in the loop sinks a
// little more at every round, and while it shrinks everything rises again. New sound enters in tune.
class Sink
{
public:
    void prepare (double sampleRate);
    void start (const FxValues::Sink&);     // the first values, without a blend
    void advance (const FxValues::Sink&);   // every interval samples. cycle is that of the next sample.
    void process (float* left, float* right, int numSamples);

    // How deep a sound is, in semitones, that enters at the start of a fall and is heard at its end, between the left and
    // the right. In a very short cycle there is not the time for a deep fall.
    static double sunk (double semitones);
    static double depthThatSinks (double sunk);   // the opposite

    double tailSeconds() const { return engaged ? tail : 0.0; }

private:
    // Two poles, or one.
    struct Filter
    {
        float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;
        std::array<float, 2> first {}, second {};
        float run (std::size_t c, float x)
        {
            const float y = b0 * x + first[c];
            first[c] = b1 * x - a1 * y + second[c];
            second[c] = b2 * x - a2 * y;
            return y;
        }
    };
    struct Diffuser
    {
        std::array<std::vector<float>, 2> ring;
        std::size_t at = 0;
        float run (std::size_t c, float x);
        void next() { at = at + 1 == ring[0].size() ? 0 : at + 1; }
    };
    // Where the loop is read, as samples back.
    using Reach = std::array<double, 2>;

    void clear();
    Reach reachAt (double cycles) const;
    float read (std::size_t channel, double back) const;

    double rate = 48000.0;
    double tail = 0.0;                        // seconds
    bool engaged = false, isNew = true;
    std::array<std::vector<float>, 2> loop;
    std::size_t at = 0;
    std::int64_t written = 0;                 // the loop is not cleared, older sound is just not read
    Filter lows, highs, deep;
    std::array<Diffuser, 3> diffusers;
    double place = 0.0;                       // in the cycle
    double swing = 0.0;                           // samples
    Reach reach {}, reachStep {};
    Reach oldReach {}, oldStep {};            // where it was read before a jump of the song
    LinearRamp jump;                          // from there to here
    float back = 0.0f, backStep = 0.0f;
    float dry = 1.0f, dryStep = 0.0f, wet = 0.0f, wetStep = 0.0f;
    LinearRamp blend;
};

} // namespace nebula::fx
