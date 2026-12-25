#include "Presets.h"

#include "Parameters.h"

#include <NebulaPresets.h>

#include <array>

namespace nebula
{

namespace
{
constexpr int formatVersion = 1;
constexpr juce::int64 largestFile = 256 * 1024;   // real ones are about 2 KB
constexpr int longestName = 60;
const juce::String extension { ".nebula" };
const juce::StringArray groupOrder { "Space", "Motion", "Rhythm", "Traces", "Extremes" };   // others come after

juce::String cleaned (const juce::var& text, int longest = longestName)
{
    return text.toString().removeCharacters ("\r\n\t").trim().substring (0, longest).trim();
}

// A name that Windows, macOS and Linux all accept for a file or a folder.
juce::String fileNameFor (const juce::String& name)
{
    auto legal = juce::File::createLegalFileName (name).trim().trimCharactersAtEnd (". ").trimCharactersAtStart (".");
    const auto stem = legal.upToFirstOccurrenceOf (".", false, false).trim();
    const bool reserved = juce::StringArray { "con", "prn", "aux", "nul" }.contains (stem, true)
                          || (stem.length() == 4 && (stem.startsWithIgnoreCase ("com") || stem.startsWithIgnoreCase ("lpt")) && juce::CharacterFunctions::isDigit (stem[3]));
    return legal.isEmpty() || reserved ? "_" + legal : legal;
}

std::vector<Preset> readBuiltIn()
{
    std::vector<Preset> found;
    juce::MemoryInputStream data { presets::presets_zip, static_cast<std::size_t> (presets::presets_zipSize), false };
    juce::ZipFile zip { data };
    for (int i = 0; i < zip.getNumEntries(); ++i)
    {
        const auto& path = zip.getEntry (i)->filename;
        if (! path.endsWithIgnoreCase (extension))
            continue;
        const std::unique_ptr<juce::InputStream> stream { zip.createStreamForEntry (i) };
        auto preset = stream != nullptr ? Preset::fromJson (stream->readEntireStreamAsString()) : std::nullopt;
        jassert (preset.has_value());
        if (! preset.has_value())
            continue;
        // Factory/<group>/<name>.nebula or Artist/<artist>/<name>.nebula
        const auto folders = juce::StringArray::fromTokens (path, "/", {});
        const bool factory = folders[0] == "Factory";
        if (factory)
            preset->artist = {};
        else if (preset->artist.isEmpty())
            preset->artist = folders[1];
        preset->group = factory ? folders[1] : juce::String {};
        found.push_back (std::move (*preset));
    }
    return found;
}

juce::File settingsFile (const juce::File& root) { return root.getSiblingFile ("LastArtist.txt"); }
}

const juce::StringArray& presetTags()
{
    static const juce::StringArray tags { "DRUMS", "GUITAR", "KEYS", "VOCALS", "PADS", "TEXTURES" };
    return tags;
}

const Preset& initPreset()
{
    static const Preset init { .name = "Init", .artist = {}, .group = {}, .values = { { "texture", 0.0 }, { "monoLow", 40.0 } }, .file = {} };
    return init;
}

namespace
{
const std::pair<const char*, float> oldDefaults[] { { "texture", 25.0f }, { "monoLow", 20.0f } };

// Where a parameter goes when a preset does not name it.
float unnamedPlace (const juce::RangedAudioParameter& p)
{
    for (const auto& [name, value] : oldDefaults)
        if (p.getParameterID() == name)
            return p.convertTo0to1 (value);
    return p.getDefaultValue();
}
}

void keepOldDefaults (juce::ValueTree& state)
{
    for (const auto& [name, value] : oldDefaults)
        if (! state.getChildWithProperty ("id", name).isValid())
            state.appendChild ({ "PARAM", { { "id", name }, { "value", value } } }, nullptr);
}

juce::String Preset::toJson() const
{
    auto* content = new juce::DynamicObject;
    const juce::var json { content };
    content->setProperty ("nebulaPreset", formatVersion);
    content->setProperty ("name", name);
    if (artist.isNotEmpty())
        content->setProperty ("artist", artist);
    if (! tags.isEmpty())
        content->setProperty ("tags", tags);
    if (description.isNotEmpty())
        content->setProperty ("description", description);
    auto* list = new juce::DynamicObject;
    for (const auto& value : values)
        list->setProperty (value.name, value.value);
    content->setProperty ("values", list);
    if (connections.has_value())
        content->setProperty ("connections", connections->toVar());
    return juce::JSON::toString (json) + "\n";
}

std::optional<Preset> Preset::fromJson (const juce::String& text)
{
    juce::var json;
    if (juce::JSON::parse (text, json).failed() || ! json.hasProperty ("nebulaPreset"))
        return std::nullopt;
    const auto* values = json["values"].getDynamicObject();
    Preset preset { .name = cleaned (json["name"]), .artist = cleaned (json["artist"]), .group = {}, .values = {}, .file = {} };
    if (values == nullptr || preset.name.isEmpty())
        return std::nullopt;
    preset.values = values->getProperties();
    if (json.hasProperty ("connections"))
        preset.connections = LfoAmounts::fromVar (json["connections"]);
    if (const auto* tags = json["tags"].getArray())
        for (const auto& tag : presetTags())
            if (std::any_of (tags->begin(), tags->end(), [&] (const juce::var& t) { return tag.equalsIgnoreCase (t.toString()); }))
                preset.tags.add (tag);
    if (json["description"].isString())
        preset.description = cleaned (json["description"], longestDescription);
    return preset;
}

bool belongsToPresets (const juce::RangedAudioParameter& p)
{
    const auto parameter = p.getParameterID();
    return parameter != id::freeze.getParamID() && parameter != id::bypass.getParamID() && parameter != id::cleanLowOn.getParamID() && parameter != id::cleanLow.getParamID();
}

juce::var presetValue (const juce::RangedAudioParameter& p)
{
    const float value = p.convertFrom0to1 (p.getValue());
    if (const auto* choice = dynamic_cast<const juce::AudioParameterChoice*> (&p))
        return choice->choices[choice->getIndex()];
    if (p.isBoolean())
        return value >= 0.5f;
    return std::round (static_cast<double> (value) * 1000.0) / 1000.0;   // no finer than any parameter's own step
}

namespace
{
// In alpha 1, an LFO that moved nothing had its DEPTH at 50 %. It now starts at 100 %, and that cannot be heard.
bool isUnusedDepth (const juce::RangedAudioParameter& p, const Preset& preset)
{
    const auto& name = p.getParameterID();
    if (preset.connections.has_value() || ! name.startsWith ("lfo") || ! name.endsWith ("Depth"))
        return false;
    const auto target = preset.values[juce::Identifier { name.replace ("Depth", "Target") }];
    const auto depth = preset.values.getWithDefault (juce::Identifier { name }, 50.0);
    return (target.isVoid() || target.toString().equalsIgnoreCase ("Off")) && depth.equals (50.0);
}
}

float placeInPreset (const juce::RangedAudioParameter& p, const Preset& preset)
{
    if (isUnusedDepth (p, preset))
        return 1.0f;
    const auto* stored = preset.values.getVarPointer (p.getParameterID());
    if (stored == nullptr)
        return unnamedPlace (p);
    if (const auto* choice = dynamic_cast<const juce::AudioParameterChoice*> (&p))
    {
        const int index = choice->choices.indexOf (stored->toString(), true);
        return index < 0 ? p.getDefaultValue() : p.convertTo0to1 (static_cast<float> (index));
    }
    if (p.isBoolean() && stored->isBool())
        return static_cast<bool> (*stored) ? 1.0f : 0.0f;
    if (! (stored->isDouble() || stored->isInt() || stored->isInt64()) || ! std::isfinite (static_cast<double> (*stored)))
        return unnamedPlace (p);
    const auto& range = p.getNormalisableRange();
    return p.convertTo0to1 (range.snapToLegalValue (static_cast<float> (juce::jlimit (static_cast<double> (range.start), static_cast<double> (range.end), static_cast<double> (*stored)))));
}

LfoAmounts movedInPreset (const Preset& preset, const juce::RangedAudioParameter& firstTarget, const juce::RangedAudioParameter& secondTarget)
{
    const auto old = [&] (const juce::RangedAudioParameter& p) { return targetOf (p.convertFrom0to1 (placeInPreset (p, preset))); };
    return withOldTargets (preset.connections.value_or (LfoAmounts {}), { old (firstTarget), old (secondTarget) });
}

PresetLibrary::PresetLibrary (const juce::File& presetsFolder) : PresetLibrary (presetsFolder, readBuiltIn()) {}

PresetLibrary::PresetLibrary (const juce::File& presetsFolder, std::vector<Preset> shipped) : root (presetsFolder), builtIn (std::move (shipped))
{
    refresh();
}

juce::File PresetLibrary::defaultFolder()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("ORBITAL SYSTEM/Nebula/Presets");
}

const Preset* PresetLibrary::find (const Preset& wanted) const
{
    const auto found = std::find_if (all.begin(), all.end(), [&] (const Preset& p) { return p.isSameAs (wanted); });
    return found == all.end() ? nullptr : &*found;
}

void PresetLibrary::refresh()
{
    all = builtIn;
    for (const auto& entry : juce::RangedDirectoryIterator (root, true, "*" + extension, juce::File::findFiles, juce::File::FollowSymlinks::noCycles))
    {
        if (entry.getFileSize() > largestFile)
            continue;
        const auto file = entry.getFile();
        auto preset = Preset::fromJson (file.loadFileAsString());
        if (! preset.has_value())
            continue;
        if (preset->artist.isEmpty())
        {
            const auto parent = file.getParentDirectory();
            preset->artist = parent == root || parent == userFolder() || parent == root.getChildFile ("Artist") ? juce::String { "Unknown" } : parent.getFileName();
        }
        preset->file = file;
        preset->own = true;   // wherever it is: only the plugin has artists
        all.push_back (std::move (*preset));
    }
    std::stable_sort (all.begin(), all.end(), [] (const Preset& a, const Preset& b)
    {
        if (a.isFactory() != b.isFactory())
            return a.isFactory();
        const auto place = [] (const Preset& p) { return static_cast<unsigned> (groupOrder.indexOf (p.group)); };
        if (place (a) != place (b))
            return place (a) < place (b);
        if (a.own != b.own)
            return a.own;
        const auto parts = a.own ? std::array { &Preset::name, &Preset::artist } : std::array { &Preset::artist, &Preset::name };
        for (const auto part : parts)
            if (const int order = (a.*part).compareNatural (b.*part); order != 0)
                return order < 0;
        return a.file.getFullPathName() < b.file.getFullPathName();
    });
}

juce::File PresetLibrary::fileFor (const juce::String& name, const juce::String& artist) const
{
    if (const auto* own = find ({ .name = cleaned (name), .artist = cleaned (artist), .group = {}, .values = {}, .file = {}, .own = true }); own != nullptr)
        return own->file;
    return userFolder().getChildFile (fileNameFor (cleaned (artist))).getChildFile (fileNameFor (cleaned (name)) + extension);
}

juce::Result PresetLibrary::save (Preset& preset)
{
    preset.name = cleaned (preset.name);
    preset.artist = cleaned (preset.artist);
    preset.description = cleaned (preset.description, Preset::longestDescription);
    preset.group = {};
    preset.own = true;
    if (preset.name.isEmpty() || preset.artist.isEmpty())
        return juce::Result::fail ("A preset needs a name and an artist");
    preset.file = fileFor (preset.name, preset.artist);
    if (const auto made = preset.file.getParentDirectory().createDirectory(); made.failed())
        return made;
    if (! preset.file.replaceWithText (preset.toJson(), false, false, "\n"))
        return juce::Result::fail ("Could not write " + preset.file.getFullPathName());
    settingsFile (root).replaceWithText (preset.artist);
    refresh();
    return juce::Result::ok();
}

juce::String PresetLibrary::lastArtist() const { return cleaned (settingsFile (root).loadFileAsString()); }

} // namespace nebula
