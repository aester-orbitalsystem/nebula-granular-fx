#include "Parameters.h"

#include "fx/Sink.h"

namespace nebula
{

namespace
{
juce::NormalisableRange<float> range (float low, float high, float centre, float step)
{
    juce::NormalisableRange<float> r (low, high, step);
    r.setSkewForCentre (centre);
    return r;
}

// An on/off parameter that always reports exactly 0 or 1. juce::AudioParameterBool keeps whatever
// value the host sent, such as 0.77, and so does not restore to the same value.
class SwitchParameter final : public juce::RangedAudioParameter
{
public:
    SwitchParameter (const juce::ParameterID& parameter, const juce::String& title)
        : RangedAudioParameter (parameter, title) {}

    const juce::NormalisableRange<float>& getNormalisableRange() const override { return values; }
    float getValue() const override { return on ? 1.0f : 0.0f; }
    void setValue (float value) override { on = value >= 0.5f; }
    float getDefaultValue() const override { return 0.0f; }
    int getNumSteps() const override { return 2; }
    bool isDiscrete() const override { return true; }
    bool isBoolean() const override { return true; }
    juce::String getText (float value, int) const override { return value >= 0.5f ? "On" : "Off"; }
    float getValueForText (const juce::String& text) const override
    {
        return text.trim().equalsIgnoreCase ("on") || text.getFloatValue() >= 0.5f ? 1.0f : 0.0f;
    }

private:
    const juce::NormalisableRange<float> values { 0.0f, 1.0f, 1.0f };
    std::atomic<bool> on { false };
};

std::unique_ptr<juce::AudioParameterFloat> number (const juce::ParameterID& parameter, const juce::String& name,
                                                   juce::NormalisableRange<float> values, float initial,
                                                   const juce::String& unit, int decimals = 0)
{
    return std::make_unique<juce::AudioParameterFloat> (
        parameter, name, values, initial,
        juce::AudioParameterFloatAttributes().withLabel (unit).withStringFromValueFunction (
            [decimals] (float value, int) { return juce::String (value, decimals); }));
}
}

namespace
{
constexpr float silentDb = -60.0f;

// From silence to +12 dB, with 0 dB at 70 % of the travel.
std::unique_ptr<juce::AudioParameterFloat> level (const juce::ParameterID& parameter, const juce::String& name)
{
    juce::NormalisableRange<float> values { silentDb, 12.0f, 0.1f };
    values.skew = std::log (0.7f) / std::log (60.0f / 72.0f);
    return std::make_unique<juce::AudioParameterFloat> (
        parameter, name, values, 0.0f,
        juce::AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction (
            [] (float db, int) { return db <= silentDb ? juce::String ("-inf") : juce::String (db, 1); }));
}

float gainOf (float db) { return db <= silentDb ? 0.0f : std::pow (10.0f, db / 20.0f); }

// The choices are the note divisions, in order. "from" is the first one, or withZero to put "0" in front.
constexpr int withZero = -1;
constexpr int quarterNote = 11;
constexpr int eighthNote = 8;

std::unique_ptr<juce::AudioParameterChoice> notes (const juce::ParameterID& parameter, const juce::String& name,
                                                   const juce::String& initial, int from = 0)
{
    juce::StringArray names;
    if (from == withZero)
        names.add ("0");
    for (auto i = static_cast<std::size_t> (std::max (0, from)); i < noteDivisions.size(); ++i)
        names.add (noteDivisions[i].name);
    return std::make_unique<juce::AudioParameterChoice> (parameter, name, names, names.indexOf (initial));
}

NoteLength noteAt (float index, int from = 0)
{
    const int i = juce::roundToInt (index) + from;
    return i < 0 ? NoteLength {} : noteDivisions[std::min (static_cast<std::size_t> (i), noteDivisions.size() - 1)].length;
}

// Menus of FREEZE. Projects store the index, so add new ones at the end.
constexpr std::array<NoteDivision, 6> freezeStarts { { { "Free", {} }, { "1/16", { 0.25 } }, { "1/8", { 0.5 } }, { "1/4", { 1.0 } }, { "1/2", { 2.0 } }, { "1 BAR", { 0.0, 1.0 } } } };
constexpr std::array<NoteDivision, 5> freezeLengths { { { "1/4", { 1.0 } }, { "1/2", { 2.0 } }, { "1 BAR", { 0.0, 1.0 } }, { "2 BARS", { 0.0, 2.0 } }, { "4 BARS", { 0.0, 4.0 } } } };

// CYCLE of SINK, which always follows the song.
constexpr std::array<NoteDivision, 6> sinkCycles { { { "1 BAR", { 0.0, 1.0 } }, { "2 BARS", { 0.0, 2.0 } }, { "4 BARS", { 0.0, 4.0 } }, { "8 BARS", { 0.0, 8.0 } },
                                                     { "16 BARS", { 0.0, 16.0 } }, { "32 BARS", { 0.0, 32.0 } } } };

// MATTER of RECAST. SQUARE came after a release, so the first three keep the places that hosts have stored for them, 0, a half
// and 1, and SQUARE has the one at three quarters. The five steps are those quarters: the first two are both near SINE.
class MatterParameter final : public juce::AudioParameterChoice
{
public:
    MatterParameter()
        : AudioParameterChoice (id::recastMatter, "Recast Matter", { "SINE", "ORGAN", "SAW", "SQUARE" }, 2) {}   // in the order of Matter

    const juce::NormalisableRange<float>& getNormalisableRange() const override { return places; }
    juce::StringArray getAllValueStrings() const override { return choices; }   // each once, in the order of the menu

private:
    float getDefaultValue() const override { return 1.0f; }
    int getNumSteps() const override { return 5; }

    static float matterAt (float, float, float place)
    {
        if (place > 0.7f && place < 0.8f)
            return 3.0f;
        return static_cast<float> (juce::roundToInt (2.0f * juce::jlimit (0.0f, 1.0f, place)));
    }
    static float placeOf (float, float, float matter)
    {
        const int index = juce::roundToInt (matter);
        return index == 3 ? 0.75f : 0.5f * static_cast<float> (index);
    }
    static float legal (float start, float end, float matter) { return static_cast<float> (juce::roundToInt (juce::jlimit (start, end, matter))); }

    const juce::NormalisableRange<float> places { 0.0f, 3.0f, matterAt, placeOf, legal };
};

const juce::StringArray scaleNames { "NO SCALE", "ALL NOTES", "MAJOR", "MINOR", "HARMONIC", "MAJ PENTA", "MIN PENTA" };   // in the order of Scale
const juce::StringArray keyNames { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

template <std::size_t size>
std::unique_ptr<juce::AudioParameterChoice> choice (const juce::ParameterID& parameter, const juce::String& name,
                                                    const std::array<NoteDivision, size>& options, const juce::String& initial)
{
    juce::StringArray names;
    for (const auto& option : options)
        names.add (option.name);
    return std::make_unique<juce::AudioParameterChoice> (parameter, name, names, names.indexOf (initial));
}

template <std::size_t size>
NoteLength chosen (const std::array<NoteDivision, size>& options, float index)
{
    return options[static_cast<std::size_t> (juce::jlimit (0, static_cast<int> (size) - 1, juce::roundToInt (index)))].length;
}

constexpr float deepestSink = 12.0f;   // as stored

// DEPTH of SINK keeps the value that projects and presets have always stored, and is written as what one hears.
std::unique_ptr<juce::AudioParameterFloat> sinkDepthParameter()
{
    return std::make_unique<juce::AudioParameterFloat> (
        id::sinkDepth, "Sink Depth", juce::NormalisableRange<float> { 0.0f, deepestSink, 0.01f }, 3.0f,
        juce::AudioParameterFloatAttributes().withLabel ("st").withStringFromValueFunction ([] (float value, int) { return juce::String (sunkBy (value), 1); })
            .withValueFromStringFunction ([] (const juce::String& text) { return sinkDepthFor (text.getFloatValue()); }));
}

// LINGER, and TAIL of SINK, go one step further than the note divisions, from 1/4 to 8 BARS.
std::unique_ptr<juce::AudioParameterChoice> lingerNotes (const juce::ParameterID& parameter, const juce::String& name, const juce::String& initial)
{
    juce::StringArray names;
    for (std::size_t i = quarterNote; i < noteDivisions.size(); ++i)
        names.add (noteDivisions[i].name);
    names.add ("8 BARS");
    return std::make_unique<juce::AudioParameterChoice> (parameter, name, names, names.indexOf (initial));
}

NoteLength lingerAt (float index)
{
    const int i = juce::roundToInt (index) + quarterNote;
    return i < static_cast<int> (noteDivisions.size()) ? noteAt (index, quarterNote) : NoteLength { .bars = 8.0 };
}

// The opposite of noteAt, for any length. Between two notes it gives a fraction.
float indexOfNote (double quarters, int from = 0)
{
    const auto length = [] (std::size_t i) { return noteDivisions[i].length.inQuarters (4.0); };
    std::size_t next = 0;
    while (next < noteDivisions.size() && length (next) < quarters)
        ++next;
    const auto offset = static_cast<float> (from);
    if (next == 0)
        return from == withZero ? static_cast<float> (quarters / length (0)) : 0.0f;
    if (next == noteDivisions.size())
        return static_cast<float> (next - 1) - offset;
    return static_cast<float> (next) - offset - static_cast<float> (std::log2 (length (next) / quarters) / std::log2 (length (next) / length (next - 1)));
}
}

namespace
{
// In the order of ModTarget and LfoShape. Never add to a list: hosts store automation as a fraction of it, which would
// then choose something else. Newer targets are reached through LfoAmounts only, and newer shapes through bankNames.
const juce::StringArray targetNames { "Off", "Size", "Density", "Position", "Texture", "Mix", "Reach", "Wander", "Shape", "Reverse", "Memory", "Stretch", "Radius", "Gap", "Glow", "Diffuse", "Tint", "Flow", "Swell", "Waves", "Expose", "Blur", "Spread", "Jitter", "Range", "Roam", "Width", "Pan" };
const juce::StringArray algorithmNames { "Off", "Drift", "Orbit", "Halo", "Tide", "Afterimage" };   // in the order of Algorithm
const juce::StringArray resonanceNames { "1:1:1", "1:2:4", "2:3:4" };   // in the order of Resonance
const juce::StringArray siftSizes { "512", "1024", "2048", "4096" };   // each twice the one before
const juce::StringArray shapeNames { "Sine", "Triangle", "Ramp up", "Ramp down", "Square" };
// The first leaves the choice to Shape, as in projects and presets from before the bank. The others follow LfoShape.
const juce::StringArray bankNames { "Basic", "Rise", "Pluck", "Breath", "Heart", "Bounce", "Pulse", "3-3-2", "Stairs", "Pyramid", "Gallop", "Ripple", "Tremor", "Spiral", "Echoes", "Eclipse", "Hills", "Float", "Chaos", "Leaps" };

void addLfo (juce::AudioProcessorValueTreeState::ParameterLayout& layout, int index)
{
    const auto name = "LFO " + juce::String (index) + " ";
    layout.add (std::make_unique<juce::AudioParameterChoice> (id::lfo (index, "Target"), name + "Target", targetNames, 0),
                std::make_unique<juce::AudioParameterChoice> (id::lfo (index, "Shape"), name + "Shape", shapeNames, 0),
                number (id::lfo (index, "Rate"), name + "Rate", range (0.01f, 20.0f, 1.0f, 0.001f), 0.5f, "Hz", 2),
                notes (id::lfo (index, "RateNote"), name + "Rate (Sync)", "1 BAR"),
                number (id::lfo (index, "Depth"), name + "Depth", { -100.0f, 100.0f, 0.1f }, 50.0f, "%"),
                number (id::lfo (index, "Phase"), name + "Phase", { 0.0f, 360.0f, 1.0f }, 0.0f, "deg"));
}

void addLfoBank (juce::AudioProcessorValueTreeState::ParameterLayout& layout, int index)
{
    const auto name = "LFO " + juce::String (index) + " ";
    layout.add (std::make_unique<juce::AudioParameterChoice> (id::lfo (index, "Bank"), name + "Bank", bankNames, 0),
                number (id::lfo (index, "Lean"), name + "Lean", { -100.0f, 100.0f, 0.1f }, 0.0f, "%"),
                number (id::lfo (index, "Smooth"), name + "Smooth", { 0.0f, 100.0f, 0.1f }, 0.0f, "%"),
                number (id::lfo (index, "Wild"), name + "Flare", { 0.0f, 100.0f, 0.1f }, 75.0f, "%"));   // called WILD at first: its id stays
}
}

float sunkBy (float sinkDepth) { return static_cast<float> (fx::Sink::sunk (sinkDepth)); }
float sinkDepthFor (float sunk) { return juce::jmin (deepestSink, static_cast<float> (fx::Sink::depthThatSinks (sunk))); }

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout {
        number (id::size, "Size", range (5.0f, 2000.0f, 150.0f, 0.1f), 120.0f, "ms"),
        number (id::density, "Density", range (0.5f, 64.0f, 8.0f, 0.01f), 8.0f, "grains", 1),
        number (id::position, "Position", range (0.0f, 4000.0f, 500.0f, 0.1f), 200.0f, "ms"),
        std::make_unique<juce::AudioParameterInt> (
            id::pitch, "Pitch", -12, 12, 0,
            juce::AudioParameterIntAttributes().withLabel ("st").withStringFromValueFunction (
                [] (int value, int) { return (value > 0 ? "+" : "") + juce::String (value); })),
        number (id::texture, "Texture", { 0.0f, 100.0f, 0.1f }, 0.0f, "%"),
        std::make_unique<SwitchParameter> (id::freeze, "Freeze"),
        number (id::mix, "Mix", { 0.0f, 100.0f, 0.1f }, 50.0f, "%"),
        std::make_unique<SwitchParameter> (id::sync, "Sync"),
        notes (id::sizeNote, "Size (Sync)", "1/8"),
        notes (id::densityNote, "Density (Sync)", "1/8"),
        notes (id::positionNote, "Position (Sync)", "1/4", withZero),
        std::make_unique<juce::AudioParameterChoice> (id::algorithm, "Algorithm", algorithmNames, 0),
        number (id::driftReach, "Drift Reach", range (0.0f, 4000.0f, 500.0f, 0.1f), 500.0f, "ms"),
        notes (id::driftReachNote, "Drift Reach (Sync)", "1/4", withZero),
        number (id::driftRate, "Drift Rate", range (0.02f, 2.0f, 0.2f, 0.001f), 0.1f, "Hz", 2),
        notes (id::driftRateNote, "Drift Rate (Sync)", "2 BARS", quarterNote),
        number (id::driftWander, "Drift Wander", { 0.0f, 100.0f, 0.1f }, 50.0f, "%"),
        std::make_unique<SwitchParameter> (id::driftReverse, "Drift Reverse"),
        number (id::shape, "Shape", { -100.0f, 100.0f, 0.1f }, 0.0f, "%"),
        number (id::reverse, "Reverse", { 0.0f, 100.0f, 0.1f }, 0.0f, "%"),
        number (id::memory, "Memory", { 0.0f, 100.0f, 0.1f }, 0.0f, "%"),
        number (id::stretch, "Stretch", { 0.0f, 90.0f, 0.1f }, 0.0f, "%"),
        number (id::stretchTime, "Stretch Return", range (50.0f, 8000.0f, 1000.0f, 0.1f), 2000.0f, "ms"),
        notes (id::stretchTimeNote, "Stretch Return (Sync)", "1 BAR"),
        number (id::orbitRadius, "Orbit Radius", { 0.0f, 100.0f, 0.1f }, 60.0f, "%"),
        number (id::orbitRate, "Orbit Rate", range (0.02f, 2.0f, 0.2f, 0.001f), 0.1f, "Hz", 2),
        notes (id::orbitRateNote, "Orbit Rate (Sync)", "2 BARS", quarterNote),
        number (id::orbitGap, "Orbit Gap", range (0.0f, 2000.0f, 300.0f, 0.1f), 250.0f, "ms"),
        notes (id::orbitGapNote, "Orbit Gap (Sync)", "1/8", withZero),
        std::make_unique<juce::AudioParameterChoice> (id::orbitResonance, "Orbit Resonance", resonanceNames, 1),
        std::make_unique<juce::AudioParameterChoice> (id::orbitPlay, "Orbit Play (Sync)", juce::StringArray { "3-3-2", "All 3" }, 0),
        number (id::haloGlow, "Halo Glow", { 0.0f, 100.0f, 0.1f }, 45.0f, "%"),
        number (id::haloDiffuse, "Halo Diffuse", { 0.0f, 100.0f, 0.1f }, 15.0f, "%"),
        number (id::haloBloom, "Halo Bloom", range (200.0f, 20000.0f, 2500.0f, 1.0f), 2000.0f, "ms"),
        notes (id::haloBloomNote, "Halo Bloom (Sync)", "1 BAR", eighthNote),
        number (id::haloTint, "Halo Tint", { -100.0f, 100.0f, 0.1f }, 0.0f, "%"),
        number (id::tideFlow, "Tide Flow", range (0.0f, 2000.0f, 300.0f, 0.1f), 250.0f, "ms"),
        notes (id::tideFlowNote, "Tide Flow (Sync)", "1/8", withZero),
        number (id::tideRate, "Tide Rate", range (0.02f, 2.0f, 0.2f, 0.001f), 0.15f, "Hz", 2),
        notes (id::tideRateNote, "Tide Rate (Sync)", "2 BARS", quarterNote),
        number (id::tideSwell, "Tide Swell", { 0.0f, 100.0f, 0.1f }, 40.0f, "%"),
        number (id::tideWaves, "Tide Waves", range (tide::fewestWaves, tide::mostWaves, 1.5f, 0.01f), 1.0f, "", 2),
        std::make_unique<juce::AudioParameterChoice> (id::freezeMode, "Freeze Mode", juce::StringArray { "Hold", "Loop bar" }, 0),
        choice (id::freezeStart, "Freeze Start", freezeStarts, "Free"),
        choice (id::freezeLength, "Freeze Length", freezeLengths, "1 BAR"),
        number (id::spread, "Spread", { 0.0f, 100.0f, 0.1f }, 0.0f, "%"),
        number (id::jitter, "Jitter", { 0.0f, 100.0f, 0.1f }, 0.0f, "%"),
        number (id::range, "Range", range (0.0f, 2000.0f, 300.0f, 0.1f), 0.0f, "ms"),
        notes (id::rangeNote, "Range (Sync)", "0", withZero),
        number (id::roam, "Roam", { 0.0f, 100.0f, 0.1f }, 0.0f, "%"),
        number (id::width, "Width", { 0.0f, 200.0f, 0.1f }, 100.0f, "%"),
        number (id::pan, "Pan", { -100.0f, 100.0f, 0.1f }, 0.0f, "%"),
        // The lowest place is off.
        std::make_unique<juce::AudioParameterFloat> (
            id::monoLow, "Mono Low", range (StereoField::lowestHz, StereoField::highestHz, 120.0f, 1.0f), 40.0f,
            juce::AudioParameterFloatAttributes().withLabel ("Hz").withStringFromValueFunction (
                [] (float hz, int) { return hz <= StereoField::lowestHz ? juce::String ("Off") : juce::String (juce::roundToInt (hz)); })),
        level (id::inLevel, "In"),
        level (id::outLevel, "Out"),
        number (id::afterExpose, "Afterimage Expose", { 0.0f, 100.0f, 0.1f }, 68.0f, "%"),
        number (id::afterRate, "Afterimage Rate", range (0.1f, 4.0f, 1.0f, 0.001f), 1.1f, "Hz", 2),
        notes (id::afterRateNote, "Afterimage Rate (Sync)", "1/4D", eighthNote),
        number (id::afterLinger, "Afterimage Linger", range (500.0f, 30000.0f, 5000.0f, 1.0f), 10000.0f, "ms"),
        lingerNotes (id::afterLingerNote, "Afterimage Linger (Sync)", "4 BARS"),
        number (id::afterBlur, "Afterimage Blur", { 0.0f, 100.0f, 0.1f }, 60.0f, "%"),
    };
    addLfo (layout, 1);
    addLfo (layout, 2);
    // Everything newer goes to the end, because some hosts know a parameter by its number.
    layout.add (std::make_unique<SwitchParameter> (id::siftOn, "Sift"),
                number (id::siftAmount, "Sift Amount", { 0.0f, 100.0f, 0.1f }, 72.0f, "%"),
                number (id::siftTilt, "Sift Tilt", { -100.0f, 100.0f, 0.1f }, 30.0f, "%"),
                std::make_unique<juce::AudioParameterChoice> (id::siftSize, "Sift FFT", siftSizes, 1),
                std::make_unique<SwitchParameter> (id::smearOn, "Smear"),
                number (id::smearAmount, "Smear Amount", { 0.0f, 100.0f, 0.1f }, 55.0f, "%"),
                number (id::smearLength, "Smear Length", range (100.0f, 4000.0f, 900.0f, 0.1f), 900.0f, "ms"),
                notes (id::smearLengthNote, "Smear Length (Sync)", "1/2"),
                std::make_unique<SwitchParameter> (id::combOn, "Comb"),
                number (id::combFreq, "Comb Freq", range (20.0f, 2000.0f, 200.0f, 0.01f), 87.0f, "Hz", 1),
                number (id::combRing, "Comb Ring", range (20.0f, 8000.0f, 900.0f, 0.1f), 900.0f, "ms"),
                notes (id::combRingNote, "Comb Ring (Sync)", "1/2"),
                number (id::combAmount, "Comb Amount", { 0.0f, 100.0f, 0.1f }, 60.0f, "%"),
                std::make_unique<SwitchParameter> (id::sinkOn, "Sink"),
                choice (id::sinkCycle, "Sink Cycle", sinkCycles, "8 BARS"),
                sinkDepthParameter(),
                number (id::sinkTail, "Sink Tail", range (200.0f, 20000.0f, 4000.0f, 1.0f), 13000.0f, "ms"),
                lingerNotes (id::sinkTailNote, "Sink Tail (Sync)", "4 BARS"),
                std::make_unique<SwitchParameter> (id::recastOn, "Recast"),
                std::make_unique<MatterParameter>(),
                number (id::recastAmount, "Recast Amount", { 0.0f, 100.0f, 0.1f }, 100.0f, "%"),
                number (id::recastNotes, "Recast Notes", { 1.0f, static_cast<float> (fx::mostNotes), 1.0f }, 5.0f, ""),
                number (id::recastBright, "Recast Bright", { 0.0f, 100.0f, 0.1f }, 55.0f, "%"),
                std::make_unique<SwitchParameter> (id::auroraOn, "Aurora"),
                number (id::auroraWidth, "Aurora Width", { 0.0f, 100.0f, 0.1f }, 65.0f, "%"),
                number (id::auroraRate, "Aurora Rate", { 0.0f, 100.0f, 0.1f }, 35.0f, "%"));
    addLfoBank (layout, 1);
    addLfoBank (layout, 2);
    layout.add (std::make_unique<SwitchParameter> (id::cleanLowOn, "Clean Low"),
                number (id::cleanLow, "Clean Low Frequency", range (CleanLow::lowestHz, CleanLow::highestHz, 120.0f, 1.0f), 120.0f, "Hz"));
    layout.add (std::make_unique<SwitchParameter> (id::bypass, "Bypass"));
    layout.add (std::make_unique<juce::AudioParameterChoice> (id::recastScale, "Recast Scale", scaleNames, 0),
                std::make_unique<juce::AudioParameterChoice> (id::recastKey, "Recast Key", keyNames, 0),
                number (id::recastRetune, "Recast Retune", range (0.0f, 500.0f, 60.0f, 0.1f), 40.0f, "ms"));
    return layout;
}

float movedByLfos (const juce::RangedAudioParameter& p, ModTarget target, bool synced, const Modulation& m)
{
    const float value = p.convertFrom0to1 (p.getValue());
    const auto place = [&] (float moved) { return p.convertTo0to1 (juce::jlimit (p.getNormalisableRange().start, p.getNormalisableRange().end, moved)); };
    // The index is not rounded, so the mark also moves between notes.
    const auto placeOfNote = [&] (double quarters, int from) {
        return juce::jlimit (0.0f, 1.0f, indexOfNote (quarters, from) / p.getNormalisableRange().end);
    };
    const auto quarters = [&] (int from = 0) { return noteAt (value, from).inQuarters (4.0); };
    const auto scale = [] (float amount) { return std::max (0.0f, 1.0f + amount); };
    const auto length = [&] (float octaves, int from) {
        return synced ? placeOfNote (quarters (from) * std::exp2 (std::round (octaves)), from) : place (value * std::exp2 (octaves));
    };
    // LINGER and TAIL have a longer note than the others.
    const auto longLength = [&] (float octaves)
    {
        if (! synced)
            return length (octaves, 0);
        const double moved = lingerAt (value).inQuarters (4.0) * std::exp2 (std::round (octaves));
        const auto last = static_cast<float> (noteDivisions.size()) - quarterNote - 1.0f;
        const double longest = noteDivisions.back().length.inQuarters (4.0);
        const float index = moved > longest ? last + static_cast<float> (std::log2 (moved / longest)) : indexOfNote (moved, quarterNote);
        return juce::jlimit (0.0f, 1.0f, index / p.getNormalisableRange().end);
    };
    const auto rate = [&] (float octaves, int from) {   // the note is one turn, so a faster rate is a shorter note
        return synced ? length (-octaves, from) : place (value * std::exp2 (octaves));
    };
    switch (target)
    {
        case ModTarget::size:     return synced ? placeOfNote (quarters() * std::exp2 (std::round (m.size)), 0) : place (value * std::exp2 (m.size));
        case ModTarget::density:  return synced ? placeOfNote (quarters() * std::exp2 (-std::round (m.density)), 0) : place (value * std::exp2 (m.density));
        case ModTarget::position: return synced ? placeOfNote (quarters (withZero) * std::round (4.0f * scale (m.position)) / 4.0, withZero) : place (value * scale (m.position));
        case ModTarget::reach:    return synced ? placeOfNote (quarters (withZero) * scale (m.reach), withZero) : place (value * scale (m.reach));
        case ModTarget::texture:  return place (value + 100.0f * m.texture);
        case ModTarget::mix:      return place (value + 100.0f * m.mix);
        case ModTarget::wander:   return place (value + 100.0f * m.wander);
        case ModTarget::shape:    return place (value + 100.0f * m.shape);
        case ModTarget::reverse:  return place (value + 100.0f * m.reverse);
        case ModTarget::memory:   return place (value + 100.0f * m.memory);
        case ModTarget::stretch:  return place (value + 100.0f * m.stretch);
        case ModTarget::radius:   return place (value + 100.0f * m.radius);
        case ModTarget::gap:      return synced ? placeOfNote (quarters (withZero) * std::round (4.0f * scale (m.gap)) / 4.0, withZero) : place (value * scale (m.gap));
        case ModTarget::glow:     return place (value + 100.0f * m.glow);
        case ModTarget::diffuse:  return place (value + 100.0f * m.diffuse);
        case ModTarget::tint:     return place (value + 100.0f * m.tint);
        case ModTarget::flow:     return synced ? placeOfNote (quarters (withZero) * std::round (4.0f * scale (m.flow)) / 4.0, withZero) : place (value * scale (m.flow));
        case ModTarget::swell:    return place (value + 100.0f * m.swell);
        case ModTarget::waves:    return place (value * scale (m.waves));
        case ModTarget::expose:   return place (value + 100.0f * m.expose);
        case ModTarget::blur:     return place (value + 100.0f * m.blur);
        case ModTarget::spread:   return place (value + 100.0f * m.spread);
        case ModTarget::jitter:   return place (value + 100.0f * m.jitter);
        case ModTarget::range:    return synced ? placeOfNote (quarters (withZero) * std::round (4.0f * scale (m.range)) / 4.0, withZero) : place (value * scale (m.range));
        case ModTarget::roam:     return place (value + 100.0f * m.roam);
        case ModTarget::width:    return place (value + 100.0f * m.width);
        case ModTarget::pan:      return place (value + 100.0f * m.pan);
        case ModTarget::driftRate:
        case ModTarget::orbitRate:
        case ModTarget::tideRate:  return rate (target == ModTarget::driftRate ? m.driftRate : target == ModTarget::orbitRate ? m.orbitRate : m.tideRate, quarterNote);
        case ModTarget::imageRate: return rate (m.imageRate, eighthNote);
        case ModTarget::bloom:     return length (m.bloom, eighthNote);
        case ModTarget::returns:   return length (m.returns, 0);
        case ModTarget::linger:    return longLength (m.linger);
        case ModTarget::monoLow:  return place (std::max (value, StereoField::lowestHz) * std::exp2 (m.monoLow));
        case ModTarget::siftAmount:  return place (value + 100.0f * m.siftAmount);
        case ModTarget::siftTilt:    return place (value + 100.0f * m.siftTilt);
        case ModTarget::smearAmount: return place (value + 100.0f * m.smearAmount);
        case ModTarget::smearLength: return length (m.smearLength, 0);
        case ModTarget::combFreq:    return place (value * std::exp2 (m.combFreq));
        case ModTarget::combRing:    return length (m.combRing, 0);
        case ModTarget::combAmount:  return place (value + 100.0f * m.combAmount);
        case ModTarget::sinkDepth:   return place (value + m.sinkDepth);
        case ModTarget::sinkTail:    return longLength (m.sinkTail);
        case ModTarget::recastAmount: return place (value + 100.0f * m.recastAmount);
        case ModTarget::recastNotes:  return place (value + m.recastNotes);
        case ModTarget::recastBright: return place (value + 100.0f * m.recastBright);
        case ModTarget::auroraWidth:  return place (value + 100.0f * m.auroraWidth);
        case ModTarget::auroraRate:   return place (value + 100.0f * m.auroraRate);
        case ModTarget::off:      break;
    }
    return p.getValue();
}

float placeOfSeconds (const juce::RangedAudioParameter& p, bool synced, double seconds, double secondsPerQuarter)
{
    const auto& range = p.getNormalisableRange();
    if (synced)
        return juce::jlimit (0.0f, 1.0f, indexOfNote (seconds / juce::jmax (0.01, secondsPerQuarter), withZero) / range.end);
    return p.convertTo0to1 (juce::jlimit (range.start, range.end, static_cast<float> (1000.0 * seconds)));
}

ModTarget targetOf (float value) { return static_cast<ModTarget> (juce::jlimit (0, targetNames.size() - 1, juce::roundToInt (value))); }

LfoShape shapeOf (float shape, float place)
{
    const int inBank = juce::jlimit (0, bankNames.size() - 1, juce::roundToInt (place));
    return static_cast<LfoShape> (inBank > 0 ? shapeNames.size() - 1 + inBank : juce::jlimit (0, shapeNames.size() - 1, juce::roundToInt (shape)));
}

LfoPlace placeOf (LfoShape shape)
{
    const int index = static_cast<int> (shape), basics = shapeNames.size();
    return index < basics ? LfoPlace { index, 0 } : LfoPlace { -1, index - basics + 1 };
}

juce::String nameOf (LfoShape shape)
{
    const auto place = placeOf (shape);
    return place.bank > 0 ? bankNames[place.bank] : shapeNames[place.shape];
}

ParameterReader::LfoReader::LfoReader (juce::AudioProcessorValueTreeState& state, const SharedLfoAmounts& a, int number)
    : amounts (a),
      index (number - 1),
      target (*state.getRawParameterValue (id::lfo (number, "Target").getParamID())),
      shape (*state.getRawParameterValue (id::lfo (number, "Shape").getParamID())),
      rate (*state.getRawParameterValue (id::lfo (number, "Rate").getParamID())),
      rateNote (*state.getRawParameterValue (id::lfo (number, "RateNote").getParamID())),
      depth (*state.getRawParameterValue (id::lfo (number, "Depth").getParamID())),
      phase (*state.getRawParameterValue (id::lfo (number, "Phase").getParamID())),
      bank (*state.getRawParameterValue (id::lfo (number, "Bank").getParamID())),
      lean (*state.getRawParameterValue (id::lfo (number, "Lean").getParamID())),
      smooth (*state.getRawParameterValue (id::lfo (number, "Smooth").getParamID())),
      wild (*state.getRawParameterValue (id::lfo (number, "Wild").getParamID()))
{
}

LfoParams ParameterReader::LfoReader::read() const
{
    std::array<float, numModTargets> shares {};
    for (std::size_t t = 1; t < numModTargets; ++t)
        shares[t] = amounts.get (index, static_cast<ModTarget> (t)).value_or (0.0f);
    const auto old = targetOf (target);
    return { .target = amounts.get (index, old).has_value() ? ModTarget::off : old,
             .shape = shapeOf (shape, bank),
             .rateHz = rate,
             .rateNote = noteAt (rateNote),
             .depth = depth / 100.0f,
             .phase = phase / 360.0f,
             .lean = lean / 100.0f,
             .smooth = smooth / 100.0f,
             .wild = wild / 100.0f,
             .amounts = shares };
}

ParameterReader::ParameterReader (juce::AudioProcessorValueTreeState& state, const SharedLfoAmounts& amounts)
    : size (*state.getRawParameterValue (id::size.getParamID())),
      density (*state.getRawParameterValue (id::density.getParamID())),
      position (*state.getRawParameterValue (id::position.getParamID())),
      pitch (*state.getRawParameterValue (id::pitch.getParamID())),
      texture (*state.getRawParameterValue (id::texture.getParamID())),
      freeze (*state.getRawParameterValue (id::freeze.getParamID())),
      mix (*state.getRawParameterValue (id::mix.getParamID())),
      sync (*state.getRawParameterValue (id::sync.getParamID())),
      sizeNote (*state.getRawParameterValue (id::sizeNote.getParamID())),
      densityNote (*state.getRawParameterValue (id::densityNote.getParamID())),
      positionNote (*state.getRawParameterValue (id::positionNote.getParamID())),
      algorithm (*state.getRawParameterValue (id::algorithm.getParamID())),
      driftReach (*state.getRawParameterValue (id::driftReach.getParamID())),
      driftReachNote (*state.getRawParameterValue (id::driftReachNote.getParamID())),
      driftRate (*state.getRawParameterValue (id::driftRate.getParamID())),
      driftRateNote (*state.getRawParameterValue (id::driftRateNote.getParamID())),
      driftWander (*state.getRawParameterValue (id::driftWander.getParamID())),
      driftReverse (*state.getRawParameterValue (id::driftReverse.getParamID())),
      shape (*state.getRawParameterValue (id::shape.getParamID())),
      reverse (*state.getRawParameterValue (id::reverse.getParamID())),
      memory (*state.getRawParameterValue (id::memory.getParamID())),
      stretch (*state.getRawParameterValue (id::stretch.getParamID())),
      stretchTime (*state.getRawParameterValue (id::stretchTime.getParamID())),
      stretchTimeNote (*state.getRawParameterValue (id::stretchTimeNote.getParamID())),
      orbitRadius (*state.getRawParameterValue (id::orbitRadius.getParamID())),
      orbitRate (*state.getRawParameterValue (id::orbitRate.getParamID())),
      orbitRateNote (*state.getRawParameterValue (id::orbitRateNote.getParamID())),
      orbitGap (*state.getRawParameterValue (id::orbitGap.getParamID())),
      orbitGapNote (*state.getRawParameterValue (id::orbitGapNote.getParamID())),
      orbitResonance (*state.getRawParameterValue (id::orbitResonance.getParamID())),
      orbitPlay (*state.getRawParameterValue (id::orbitPlay.getParamID())),
      haloGlow (*state.getRawParameterValue (id::haloGlow.getParamID())),
      haloDiffuse (*state.getRawParameterValue (id::haloDiffuse.getParamID())),
      haloBloom (*state.getRawParameterValue (id::haloBloom.getParamID())),
      haloBloomNote (*state.getRawParameterValue (id::haloBloomNote.getParamID())),
      haloTint (*state.getRawParameterValue (id::haloTint.getParamID())),
      tideFlow (*state.getRawParameterValue (id::tideFlow.getParamID())),
      tideFlowNote (*state.getRawParameterValue (id::tideFlowNote.getParamID())),
      tideRate (*state.getRawParameterValue (id::tideRate.getParamID())),
      tideRateNote (*state.getRawParameterValue (id::tideRateNote.getParamID())),
      tideSwell (*state.getRawParameterValue (id::tideSwell.getParamID())),
      tideWaves (*state.getRawParameterValue (id::tideWaves.getParamID())),
      freezeMode (*state.getRawParameterValue (id::freezeMode.getParamID())),
      freezeStart (*state.getRawParameterValue (id::freezeStart.getParamID())),
      freezeLength (*state.getRawParameterValue (id::freezeLength.getParamID())),
      spread (*state.getRawParameterValue (id::spread.getParamID())),
      jitter (*state.getRawParameterValue (id::jitter.getParamID())),
      range (*state.getRawParameterValue (id::range.getParamID())),
      rangeNote (*state.getRawParameterValue (id::rangeNote.getParamID())),
      roam (*state.getRawParameterValue (id::roam.getParamID())),
      width (*state.getRawParameterValue (id::width.getParamID())),
      pan (*state.getRawParameterValue (id::pan.getParamID())),
      monoLow (*state.getRawParameterValue (id::monoLow.getParamID())),
      inLevel (*state.getRawParameterValue (id::inLevel.getParamID())),
      outLevel (*state.getRawParameterValue (id::outLevel.getParamID())),
      afterExpose (*state.getRawParameterValue (id::afterExpose.getParamID())),
      afterRate (*state.getRawParameterValue (id::afterRate.getParamID())),
      afterRateNote (*state.getRawParameterValue (id::afterRateNote.getParamID())),
      afterLinger (*state.getRawParameterValue (id::afterLinger.getParamID())),
      afterLingerNote (*state.getRawParameterValue (id::afterLingerNote.getParamID())),
      afterBlur (*state.getRawParameterValue (id::afterBlur.getParamID())),
      siftOn (*state.getRawParameterValue (id::siftOn.getParamID())),
      siftAmount (*state.getRawParameterValue (id::siftAmount.getParamID())),
      siftTilt (*state.getRawParameterValue (id::siftTilt.getParamID())),
      siftSize (*state.getRawParameterValue (id::siftSize.getParamID())),
      smearOn (*state.getRawParameterValue (id::smearOn.getParamID())),
      smearAmount (*state.getRawParameterValue (id::smearAmount.getParamID())),
      smearLength (*state.getRawParameterValue (id::smearLength.getParamID())),
      smearLengthNote (*state.getRawParameterValue (id::smearLengthNote.getParamID())),
      combOn (*state.getRawParameterValue (id::combOn.getParamID())),
      combFreq (*state.getRawParameterValue (id::combFreq.getParamID())),
      combRing (*state.getRawParameterValue (id::combRing.getParamID())),
      combRingNote (*state.getRawParameterValue (id::combRingNote.getParamID())),
      combAmount (*state.getRawParameterValue (id::combAmount.getParamID())),
      sinkOn (*state.getRawParameterValue (id::sinkOn.getParamID())),
      sinkCycle (*state.getRawParameterValue (id::sinkCycle.getParamID())),
      sinkDepth (*state.getRawParameterValue (id::sinkDepth.getParamID())),
      sinkTail (*state.getRawParameterValue (id::sinkTail.getParamID())),
      sinkTailNote (*state.getRawParameterValue (id::sinkTailNote.getParamID())),
      recastOn (*state.getRawParameterValue (id::recastOn.getParamID())),
      recastMatter (*state.getRawParameterValue (id::recastMatter.getParamID())),
      recastAmount (*state.getRawParameterValue (id::recastAmount.getParamID())),
      recastNotes (*state.getRawParameterValue (id::recastNotes.getParamID())),
      recastBright (*state.getRawParameterValue (id::recastBright.getParamID())),
      recastScale (*state.getRawParameterValue (id::recastScale.getParamID())),
      recastKey (*state.getRawParameterValue (id::recastKey.getParamID())),
      recastRetune (*state.getRawParameterValue (id::recastRetune.getParamID())),
      auroraOn (*state.getRawParameterValue (id::auroraOn.getParamID())),
      auroraWidth (*state.getRawParameterValue (id::auroraWidth.getParamID())),
      auroraRate (*state.getRawParameterValue (id::auroraRate.getParamID())),
      cleanLowOn (*state.getRawParameterValue (id::cleanLowOn.getParamID())),
      cleanLow (*state.getRawParameterValue (id::cleanLow.getParamID())),
      lfos { LfoReader { state, amounts, 1 }, LfoReader { state, amounts, 2 } }
{
}

EngineParams ParameterReader::read() const
{
    return { .sizeMs = size,
             .density = density,
             .positionMs = position,
             .pitchSemitones = pitch,
             .texture = texture / 100.0f,
             .mix = mix / 100.0f,
             .freeze = freeze > 0.5f,
             .sync = sync > 0.5f,
             .sizeNote = noteAt (sizeNote),
             .densityNote = noteAt (densityNote),
             .positionNote = noteAt (positionNote, withZero),
             .algorithm = static_cast<Algorithm> (juce::jlimit (0, algorithmNames.size() - 1, juce::roundToInt (algorithm.load()))),
             .drift = { .reachMs = driftReach,
                        .rateHz = driftRate,
                        .wander = driftWander / 100.0f,
                        .reachNote = noteAt (driftReachNote, withZero),
                        .rateNote = noteAt (driftRateNote, quarterNote),
                        .reverse = driftReverse > 0.5f },
             .lfos = { lfos[0].read(), lfos[1].read() },
             .shape = shape / 100.0f,
             .reverse = reverse / 100.0f,
             .memory = memory / 100.0f,
             .stretch = stretch / 100.0f,
             .stretchMs = stretchTime,
             .stretchNote = noteAt (stretchTimeNote),
             .orbit = { .radius = orbitRadius / 100.0f,
                        .rateHz = orbitRate,
                        .gapMs = orbitGap,
                        .rateNote = noteAt (orbitRateNote, quarterNote),
                        .gapNote = noteAt (orbitGapNote, withZero),
                        .resonance = static_cast<Resonance> (juce::jlimit (0, resonanceNames.size() - 1, juce::roundToInt (orbitResonance.load()))),
                        .together = orbitPlay > 0.5f },
             .halo = { .glow = haloGlow / 100.0f,
                       .diffuse = haloDiffuse / 100.0f,
                       .bloomMs = haloBloom,
                       .bloomNote = noteAt (haloBloomNote, eighthNote),
                       .tint = haloTint / 100.0f },
             .tide = { .flowMs = tideFlow,
                       .rateHz = tideRate,
                       .flowNote = noteAt (tideFlowNote, withZero),
                       .rateNote = noteAt (tideRateNote, quarterNote),
                       .swell = tideSwell / 100.0f,
                       .waves = tideWaves },
             .afterimage = { .expose = afterExpose / 100.0f,
                             .rateHz = afterRate,
                             .lingerMs = afterLinger,
                             .blur = afterBlur / 100.0f,
                             .rateNote = noteAt (afterRateNote, eighthNote),
                             .lingerNote = lingerAt (afterLingerNote) },
             .freezeLoops = freezeMode > 0.5f,
             .spread = spread / 100.0f,
             .jitter = jitter / 100.0f,
             .rangeMs = range,
             .rangeNote = noteAt (rangeNote, withZero),
             .roam = roam / 100.0f,
             .width = width / 100.0f,
             .pan = pan / 100.0f,
             .monoLowHz = monoLow <= StereoField::lowestHz ? 0.0f : monoLow.load(),
             .cleanLowHz = cleanLowOn > 0.5f ? cleanLow.load() : 0.0f,
             .inGain = gainOf (inLevel),
             .outGain = gainOf (outLevel),
             .freezeStart = chosen (freezeStarts, freezeStart),
             .freezeLength = chosen (freezeLengths, freezeLength),
             .recast = { .on = recastOn > 0.5f,
                         .matter = static_cast<Matter> (juce::roundToInt (recastMatter.load())),
                         .amount = recastAmount / 100.0f,
                         .notes = juce::roundToInt (recastNotes.load()),
                         .bright = recastBright / 100.0f,
                         .scale = static_cast<Scale> (juce::roundToInt (recastScale.load())),
                         .key = juce::roundToInt (recastKey.load()),
                         .retuneMs = recastRetune },
             .sift = { .on = siftOn > 0.5f,
                       .amount = siftAmount / 100.0f,
                       .tilt = siftTilt / 100.0f,
                       .size = 512 << juce::jlimit (0, siftSizes.size() - 1, juce::roundToInt (siftSize.load())) },
             .smear = { .on = smearOn > 0.5f,
                        .amount = smearAmount / 100.0f,
                        .lengthMs = smearLength,
                        .lengthNote = noteAt (smearLengthNote) },
             .aurora = { .on = auroraOn > 0.5f,
                         .width = auroraWidth / 100.0f,
                         .rate = auroraRate / 100.0f },
             .comb = { .on = combOn > 0.5f,
                       .hz = combFreq,
                       .ringMs = combRing,
                       .ringNote = noteAt (combRingNote),
                       .amount = combAmount / 100.0f },
             .sink = { .on = sinkOn > 0.5f,
                       .cycle = chosen (sinkCycles, sinkCycle),
                       .semitones = sinkDepth,
                       .tailMs = sinkTail,
                       .tailNote = lingerAt (sinkTailNote) } };
}

} // namespace nebula
