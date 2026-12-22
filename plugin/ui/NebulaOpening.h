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
};

} // namespace nebula::ui
