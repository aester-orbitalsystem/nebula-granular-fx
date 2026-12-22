#include "About.h"

namespace nebula
{

juce::String pluginVersion() { return NEBULA_VERSION; }

juce::String supportInfo (const juce::AudioProcessor& p, const juce::String& graphicsCard)
{
    const juce::PluginHostType host;
    const auto hostFile = juce::File::getSpecialLocation (juce::File::hostApplicationPath);
    const auto hostName = host.type == juce::PluginHostType::UnknownHost ? hostFile.getFileNameWithoutExtension() : juce::String { host.getHostDescription() };
    const bool isRunning = p.getSampleRate() > 0.0;
    juce::StringArray lines;
    lines.add ("Nebula " + pluginVersion() + " (VST3)");
    lines.add ("DAW: " + (hostName + " " + hostFile.getVersion()).trim());
    lines.add ("System: " + juce::SystemStats::getOperatingSystemName());
    lines.add ("Processor: " + juce::SystemStats::getCpuModel().trim() + ", " + juce::String (juce::SystemStats::getNumCpus()) + " threads");
    lines.add ("Graphics: " + (graphicsCard.isEmpty() ? juce::String { "unknown" } : graphicsCard));
    lines.add ("Audio: " + (isRunning ? juce::String (juce::roundToInt (p.getSampleRate())) + " Hz, buffer of up to " + juce::String (p.getBlockSize()) + " samples" : juce::String { "not running" }));
    return lines.joinIntoString ("\n") + "\n";
}

} // namespace nebula
