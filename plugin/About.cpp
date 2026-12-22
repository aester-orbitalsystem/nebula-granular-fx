#include "About.h"

namespace nebula
{

namespace
{
const char* const project = "https://github.com/orbitalsystembyoka/nebula-granular-fx";

juce::String nameOfHost()
{
    const juce::PluginHostType host;
    const auto file = juce::File::getSpecialLocation (juce::File::hostApplicationPath);
    if (host.type == juce::PluginHostType::UnknownHost)
        return (file.getFileNameWithoutExtension() + " " + file.getVersion()).trim();
    // FL Studio may load plugins in a program of its own, which has another version.
    const bool isBridge = file.getFileName().containsIgnoreCase ("bridge");
    return (juce::String { host.getHostDescription() } + " " + (isBridge ? juce::String {} : file.getVersion())).trim();
}
}

juce::String pluginVersion() { return NEBULA_VERSION; }

Setup setupOf (const juce::AudioProcessor& p, const juce::String& graphicsCard)
{
    static const auto host = nameOfHost();
    static const auto system = juce::SystemStats::getOperatingSystemName();
    const double rate = p.getSampleRate();
    const auto card = graphicsCard.upToFirstOccurrenceOf ("/", false, false).trim();
    return { .daw = host,
             .system = system,
             .graphics = card.isEmpty() ? juce::String { "Unavailable" } : card,
             .audio = rate > 0.0 ? juce::String (juce::roundToInt (rate) / 1000.0) + " kHz, " + juce::String (p.getBlockSize()) + " samples" : juce::String { "Not running" } };
}

juce::String detailsOf (const Setup& setup, int framesPerSecond)
{
    return "Nebula " + pluginVersion() + "\nDAW: " + setup.daw + "\nSystem: " + setup.system + "\nGraphics: " + setup.graphics
           + (framesPerSecond > 0 ? ", " + juce::String (framesPerSecond) + " frames/s" : juce::String {}) + "\nAudio: " + setup.audio + "\n";
}

juce::URL problemForm (const Setup& setup)
{
    // The names are those of the fields in .github/ISSUE_TEMPLATE/1-problem.yml.
    return juce::URL { juce::String { project } + "/issues/new" }
        .withParameter ("template", "1-problem.yml")
        .withParameter ("version", pluginVersion())
        .withParameter ("daw", setup.daw)
        .withParameter ("computer", setup.system + ", " + setup.graphics);
}

juce::URL ideaForm() { return juce::URL { juce::String { project } + "/issues/new" }.withParameter ("template", "2-feedback.yml"); }
juce::URL projectPage() { return juce::URL { project }; }
juce::URL manualPage() { return juce::URL { juce::String { project } + "/blob/main/docs/manual.md" }; }
juce::URL licencesPage() { return juce::URL { juce::String { project } + "#licence" }; }   // the README's list, with every link

} // namespace nebula
