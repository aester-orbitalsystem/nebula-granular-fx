#pragma once

#include "FxParams.h"
#include "SpectralLine.h"

namespace nebula::fx
{

// SMEAR: every frequency rises softly and falls slowly, so attacks melt and notes run into each other.
class SmearLine : public SpectralLine<SmearLine>
{
public:
    void set (float newAmount, double newLength) { amount = newAmount; length = newLength; }

private:
    friend class SpectralLine<SmearLine>;
    template <typename, int> friend class LineSwitch;

    // What is held of one frequency.
    struct Held
    {
        float left = 0.0f, right = 0.0f;
        float phase = 0.0f, step = 0.0f;   // turns, and turns from one spectrum to the next
        float heard = 0.0f;                // phase of the sound itself, in turns
        float side = 0.0f;                 // half the difference between right and left, in turns
        float level() const { return std::max (left, right); }
    };

    void shapeSpectrum();
    void forget();
    void hold (int, int from, int to);
    void lockPeaks (int, int from, int to);
    void build (int, int from, int to);

    float amount = 0.0f;
    double length = 1.0;
    float frameAmount = 0.0f, rise = 0.0f, fall = 0.0f, direct = 1.0f, wet = 0.0f, gain = 1.0f;
    std::vector<Held> held;
    struct Turn { float phase = 0.0f, side = 0.0f; };
    std::vector<Turn> turns;                // of this spectrum
    std::vector<Turn> firstTurns;           // where every frequency begins: at random, but always the same
    double energyBefore = 0.0, energyAfter = 0.0, energyHeld = 0.0;
    LevelMatch match;
};

class Smear
{
public:
    void prepare (double sampleRate);
    void start (const FxValues::Smear& v) { lines.start (v.on ? 0 : Lines::through); }   // the first values, without a blend
    void advance (const FxValues::Smear&);                                                // every interval samples
    void process (float* left, float* right, int numSamples) { lines.process (left, right, numSamples); }

    int latency() const { return lines.latency(); }
    double tailSeconds() const { return lines.latency() > 0 ? length + lines.lineSeconds() : 0.0; }

private:
    using Lines = LineSwitch<SmearLine, 1>;
    Lines lines;
    double length = 0.0;
};

} // namespace nebula::fx
