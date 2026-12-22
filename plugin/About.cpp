#include "About.h"

namespace nebula
{

namespace
{
const char* const project = "https://github.com/orbitalsystembyoka/nebula-granular-fx";

// A tab of the feedback site, which needs no account. What follows the # stays in the browser: the site receives it only
// when the reader sends the form. JUCE escapes all of it once more, and the page expects that.
juce::URL feedbackPage (const juce::String& tab, std::initializer_list<std::pair<const char*, juce::String>> values)
{
    auto anchor = tab;
    for (const auto& [name, value] : values)
        anchor << "&" << name << "=" << juce::URL::addEscapeChars (value, true);
    return juce::URL { "https://orbitalsystembyoka.github.io/nebula-feedback/" }.withAnchor (anchor);
}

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
    return feedbackPage ("problem", { { "version", pluginVersion() }, { "daw", setup.daw }, { "system", setup.system }, { "graphics", setup.graphics }, { "audio", setup.audio } });
}

juce::URL ideaForm() { return feedbackPage ("idea", { { "version", pluginVersion() } }); }
juce::URL projectPage() { return juce::URL { project }; }
juce::URL manualPage() { return juce::URL { juce::String { project } + "/blob/main/docs/manual.md" }; }
juce::URL licencesPage() { return juce::URL { juce::String { project } + "#licence" }; }   // the README's list, with every link

juce::URL releasePage (const juce::String& version) { return juce::URL { juce::String { project } + "/releases/tag/v" + version }; }
juce::URL releasesList() { return juce::URL { "https://api.github.com/repos/orbitalsystembyoka/nebula-granular-fx/releases?per_page=10" }; }

} // namespace nebula
