#pragma once

#include "FxParams.h"
#include "SpectralLine.h"

namespace nebula::fx
{

// COMB: the sound makes an imaginary string vibrate. It has no delay.
class Comb
{
public:
    void prepare (double sampleRate);
    void start (const FxValues::Comb&);     // the first values, without a blend
    void advance (const FxValues::Comb&);   // every interval samples
    void process (float* left, float* right, int numSamples);

    double tailSeconds() const { return engaged ? ring : 0.0; }

private:
    void clear();

    double rate = 48000.0;
    double ring = 0.0;                          // seconds
    bool engaged = false;
    std::array<std::vector<float>, 2> string;   // a ring of what went round, softened
    std::size_t at = 0;
    std::array<std::array<float, 2>, 2> last {};   // what went round, before it is softened
    float softening = 0.0f;                     // at every round
    double period = 0.0, wantedPeriod = 0.0, glide = 0.0;   // samples
    float feedback = 0.0f, feedbackStep = 0.0f;
    float direct = 1.0f, directStep = 0.0f, wet = 0.0f, wetStep = 0.0f;
    std::array<float, 2> slow {};               // of each side, too slow to strike the string. It stays as it is
    double energyBefore = 0.0, energyAfter = 0.0;
    LevelMatch match;
    LinearRamp blend;
};

} // namespace nebula::fx
