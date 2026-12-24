#pragma once

#include "SkyDates.h"

#include <juce_core/juce_core.h>

#include <atomic>
#include <cmath>

namespace nebula::ui
{

// How the nebula begins. The plugin keeps it, not the window: hosts make the window again at any time, and the
// opening plays only once per loading. Projects do not store it.
struct NebulaOpening
{
    const std::uint32_t form = static_cast<std::uint32_t> (juce::Random::getSystemRandom().nextInt());   // the same nebula in every window
    std::atomic<bool> seen { false };
    std::atomic<int> stars { sky::drawStars (juce::Time::getCurrentTime(), juce::Random::getSystemRandom()) };   // how many shooting stars have yet to pass
    std::uint32_t named = 0;   // what the window has already written the name of, one bit for each sky::Words::number
};

// Finds a calm moment for a star: 3 to 8 s in a row while somebody looks at the nebula and turns nothing.
// After one has passed, the next leaves the sky empty for a while: often half a minute, sometimes 8 s or two minutes.
class StarWait
{
public:
    // True when it may pass. If it could not after all, the next try comes 3 s later.
    bool advance (float seconds, bool isCalm)
    {
        empty -= seconds;
        if (! isCalm || empty > 0.0f)
            left = -1.0f;
        else if (left < 0.0f)
            left = 3.0f + 5.0f * juce::Random::getSystemRandom().nextFloat();
        else if ((left -= seconds) <= 0.0f)
        {
            left = 3.0f;
            return true;
        }
        return false;
    }

    void passed() { empty = juce::jmin (120.0f, 8.0f - 32.0f * std::log (1.0f - juce::Random::getSystemRandom().nextFloat())); }

private:
    float left = -1.0f, empty = 0.0f;
};

} // namespace nebula::ui
