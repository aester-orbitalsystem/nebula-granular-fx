#pragma once

#include <algorithm>
#include <cmath>

namespace nebula
{

// Safety limiter: transparent below full scale, and nothing leaves above it.
class Limiter
{
public:
    void prepare (double sampleRate)
    {
        release = static_cast<float> (std::exp (-1.0 / (0.1 * sampleRate)));
        reset();
    }

    void reset() { envelope = 1.0f; }

    bool isAtRest() const { return envelope <= 1.0f; }

    void process (float& left, float& right)
    {
        envelope = std::max ({ 1.0f, envelope * release, std::abs (left), std::abs (right) });
        left /= envelope;
        right /= envelope;
    }

private:
    float release = 0.0f;
    float envelope = 1.0f;
};

} // namespace nebula
