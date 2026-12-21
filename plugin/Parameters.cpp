#include "Parameters.h"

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
// The choices are the note divisions, in order. POSITION also has "0" in front.
std::unique_ptr<juce::AudioParameterChoice> notes (const juce::ParameterID& parameter, const juce::String& name,
                                                   const juce::String& initial, bool withZero = false)
{
    juce::StringArray names;
    if (withZero)
        names.add ("0");
    for (const auto& division : noteDivisions)
        names.add (division.name);
    return std::make_unique<juce::AudioParameterChoice> (parameter, name, names, names.indexOf (initial));
}

NoteLength noteAt (float index, bool withZero = false)
{
    const int i = juce::roundToInt (index) - (withZero ? 1 : 0);
    return i < 0 ? NoteLength {} : noteDivisions[std::min (static_cast<std::size_t> (i), noteDivisions.size() - 1)].length;
}
}

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    return {
        number (id::size, "Size", range (5.0f, 2000.0f, 150.0f, 0.1f), 120.0f, "ms"),
        number (id::density, "Density", range (0.5f, 64.0f, 8.0f, 0.01f), 8.0f, "grains", 1),
        number (id::position, "Position", range (0.0f, 4000.0f, 500.0f, 0.1f), 200.0f, "ms"),
        std::make_unique<juce::AudioParameterInt> (
            id::pitch, "Pitch", -12, 12, 0,
            juce::AudioParameterIntAttributes().withLabel ("st").withStringFromValueFunction (
                [] (int value, int) { return (value > 0 ? "+" : "") + juce::String (value); })),
        number (id::texture, "Texture", { 0.0f, 100.0f, 0.1f }, 25.0f, "%"),
        std::make_unique<SwitchParameter> (id::freeze, "Freeze"),
        number (id::mix, "Mix", { 0.0f, 100.0f, 0.1f }, 50.0f, "%"),
        std::make_unique<SwitchParameter> (id::sync, "Sync"),
        notes (id::sizeNote, "Size (Sync)", "1/8"),
        notes (id::densityNote, "Density (Sync)", "1/8"),
        notes (id::positionNote, "Position (Sync)", "1/4", true),
    };
}

ParameterReader::ParameterReader (juce::AudioProcessorValueTreeState& state)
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
      positionNote (*state.getRawParameterValue (id::positionNote.getParamID()))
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
             .positionNote = noteAt (positionNote, true) };
}

} // namespace nebula
