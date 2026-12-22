#pragma once

#include <juce_core/juce_core.h>

#include <atomic>

namespace nebula::ui
{

// How the nebula begins. The plugin keeps it, not the window: hosts make the window again at any time, and the
// opening plays only once per loading. Projects do not store it.
struct NebulaOpening
{
    const std::uint32_t form = static_cast<std::uint32_t> (juce::Random::getSystemRandom().nextInt());   // the same nebula in every window
    std::atomic<bool> seen { false };
    std::atomic<bool> star { juce::Random::getSystemRandom().nextInt (50) == 0 };   // whether a shooting star has yet to pass
};

// Finds a calm moment for the star: 3 to 8 s in a row while somebody looks at the nebula and turns nothing.
class StarWait
{
public:
    // True when it may pass. If it could not after all, the next try comes 3 s later.
    bool advance (float seconds, bool isCalm)
    {
        if (! isCalm)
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

private:
    float left = -1.0f;
};

} // namespace nebula::ui
