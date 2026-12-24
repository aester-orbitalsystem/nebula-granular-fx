#include "HeardBands.h"

#include <algorithm>
#include <cmath>

namespace nebula::ui
{

// Only the notes of a normal sound should shine: they are between -35 and -20 dB, over a floor near -50 dB.
float HeardBands::brightnessOf (float decibels) { return std::pow (std::clamp ((decibels + 60.0f) / 45.0f, 0.0f, 1.0f), 1.5f); }

void HeardBands::advance (const fx::Bands& levels, float seconds)
{
    // A loud or dense sound must not turn many threads white at once, so it is dimmed until only its strongest is near that.
    constexpr float brightest = -29.0f, riseSeconds = 0.15f, fallSeconds = 2.0f;
    const float strongest = *std::max_element (levels.begin(), levels.end());
    loudest += (1.0f - std::exp (-seconds / (strongest > loudest ? riseSeconds : fallSeconds))) * (strongest - loudest);
    const float dimmed = std::min (0.0f, brightest - loudest);
    untilNext -= std::min (seconds, static_cast<float> (past.size()) * secondsPerValue);
    while (untilNext <= 0.0f)
    {
        untilNext += secondsPerValue;
        newest = (newest + 1) % past.size();
        std::transform (levels.begin(), levels.end(), past[newest].begin(), [&] (float level) { return brightnessOf (level + dimmed); });
    }
}

float HeardBands::at (int band, float valuesAgo) const
{
    // The newest value moves on between two calls, so the light flows evenly.
    const float ago = std::max (0.0f, valuesAgo - (1.0f - untilNext / secondsPerValue));
    const auto smooth = [&] (int whole)
    {
        constexpr std::array<float, 5> weights { 1.0f, 2.0f, 3.0f, 2.0f, 1.0f };
        float sum = 0.0f;
        for (int i = 0; i < 5; ++i)
        {
            const auto back = static_cast<std::size_t> (std::clamp (whole + i - 2, 0, static_cast<int> (past.size()) - 1));
            sum += weights[static_cast<std::size_t> (i)] * past[(newest + past.size() - back) % past.size()][static_cast<std::size_t> (band)];
        }
        return sum / 9.0f;
    };
    const auto whole = static_cast<int> (ago);
    const float part = ago - static_cast<float> (whole);
    return std::min (1.0f, 1.3f * (smooth (whole) * (1.0f - part) + smooth (whole + 1) * part));
}

float HeardBands::softly (int band, float valuesAgo, float width) const
{
    float sum = 0.0f;
    for (int i = 0; i < 4; ++i)
        sum += at (band, valuesAgo + width * static_cast<float> (i) / 3.0f);
    return 0.25f * sum;
}

float HeardBands::overall() const
{
    float sum = 0.0f;
    for (int band = 0; band < fx::numBands; ++band)
        sum += at (band, 2.0f);
    return std::min (1.0f, 4.2f * sum / fx::numBands);
}

} // namespace nebula::ui
