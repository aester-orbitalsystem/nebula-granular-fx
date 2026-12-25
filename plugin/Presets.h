#pragma once

#include "Connections.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <optional>
#include <vector>

namespace nebula
{

// One sound. On disk it is a small JSON file, <name>.nebula, that can be sent to someone as it is.
//
// Numbers are written as shown in the plugin, choices by their name and switches as true or false. A parameter
// that the file does not name takes its default value, so a preset keeps its sound when Nebula gains parameters.
struct Preset
{
    juce::String name;
    juce::String artist;                 // who made it; empty for Factory
    juce::String group;                  // Factory only: its column in the menu
    juce::NamedValueSet values;          // by parameter ID
    juce::File file;                     // only for a preset in the presets folder
    std::optional<LfoAmounts> connections = {};   // absent from the presets of alpha 1
    juce::StringArray tags = {};         // what it works best on, from presetTags and in that order
    juce::String description = {};       // one line, or nothing
    bool own = false;                    // saved from the plugin or put in the presets folder, so in USER whoever made it

    static constexpr int longestDescription = 58;

    // Every preset is in one of FACTORY, USER and ARTIST. ARTIST only has presets that come with Nebula.
    bool isFactory() const { return ! own && artist.isEmpty(); }
    bool isArtist() const { return ! own && artist.isNotEmpty(); }
    bool isInit() const { return isFactory() && name == "Init"; }
    bool isSameAs (const Preset& other) const { return own == other.own && name.equalsIgnoreCase (other.name) && artist.equalsIgnoreCase (other.artist); }

    juce::String toJson() const;
    static std::optional<Preset> fromJson (const juce::String&);
};

// The tags that a preset can have. Files store them by name, so never rename one.
const juce::StringArray& presetTags();

// Where a new Nebula starts: every setting at its default. It is not in the library.
const Preset& initPreset();

// TEXTURE started at 25 % and MONO LOW at OFF until 0.1.0-alpha.3. Presets and projects from then that do not name them
// still count on it. This adds them to a project's state.
void keepOldDefaults (juce::ValueTree& state);

// Every parameter except the FREEZE button, which is played by hand (its mode is included), BYPASS, and CLEAN LOW, which
// belongs to the track and not to the sound: no preset stores them or changes them.
bool belongsToPresets (const juce::RangedAudioParameter&);
juce::var presetValue (const juce::RangedAudioParameter&);
// All that the LFOs move in a preset, the old Target parameters included.
LfoAmounts movedInPreset (const Preset&, const juce::RangedAudioParameter& firstTarget, const juce::RangedAudioParameter& secondTarget);
// Where a preset puts a parameter, from 0 to 1.
float placeInPreset (const juce::RangedAudioParameter&, const Preset&);

// Every preset: the ones built into the plugin (assets/presets) and the files in the presets folder.
class PresetLibrary
{
public:
    explicit PresetLibrary (const juce::File& presetsFolder = defaultFolder());
    PresetLibrary (const juce::File& presetsFolder, std::vector<Preset> builtIn);

    static juce::File defaultFolder();   // Documents/ORBITAL SYSTEM/Nebula/Presets
    const juce::File& folder() const { return root; }
    juce::File userFolder() const { return root.getChildFile ("User"); }

    void refresh();   // reads the folder again
    // Factory first, from the gentlest group to the strongest, then USER by name, then ARTIST by artist.
    const std::vector<Preset>& presets() const { return all; }

    const Preset* find (const Preset&) const;   // the same one as it is now, or null

    // Where a preset is saved: the file it already has, or User/<artist>/<name>.nebula. Until 0.1.0-alpha.3 it was Artist/<artist>/.
    juce::File fileFor (const juce::String& name, const juce::String& artist) const;
    juce::Result save (Preset&);   // replaces the file if there is one, and sets preset.file

    juce::String lastArtist() const;   // the one typed for the last preset saved

private:
    juce::File root;
    std::vector<Preset> builtIn, all;
};

} // namespace nebula
