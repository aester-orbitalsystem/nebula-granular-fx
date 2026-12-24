#pragma once

#include "../../dsp/fx/FxParams.h"

#include <array>

namespace nebula::ui
{

// How bright each band of frequencies was over the last seconds, for threads that light up with the sound.
class HeardBands
{
public:
    static constexpr float secondsPerValue = 0.03f;

    void advance (const fx::Bands& levels, float seconds);
    float at (int band, float valuesAgo) const;                          // from 0 to 1. 0 values ago is now
    float softly (int band, float valuesAgo, float width) const;         // the mean from there to `width` values before
    float overall() const;                                               // all the bands together, now
    static float brightnessOf (float decibels);

private:
    std::array<fx::Bands, 256> past {};   // brightness, newest at `newest`
    std::size_t newest = 0;
    float untilNext = secondsPerValue;
    float loudest = fx::silence;          // lately, in dB
};

} // namespace nebula::ui
