#include "TypedValue.h"

#include "Parameters.h"

namespace nebula::ui
{

namespace
{
// Small letters without spaces, with one way to write a minus, a decimal point and a multiplication sign.
juce::String tidy (const juce::String& text)
{
    juce::String result;
    for (auto c : text.toLowerCase())
        if (c == 0x2212)
            result += '-';
        else if (c == ',')
            result += '.';
        else if (c == 0xd7)
            result += 'x';
        else if (c == 0x221e)
            result += "inf";
        else if (c != 0xa0 && ! juce::CharacterFunctions::isWhitespace (c))
            result += c;
    return result;
}

bool isDigit (juce::juce_wchar c) { return c >= '0' && c <= '9'; }

struct Quantity
{
    double number = 0.0;
    juce::String unit;
};

// A number, and all that follows it.
std::optional<Quantity> quantityIn (const juce::String& text)
{
    int end = text[0] == '-' || text[0] == '+' ? 1 : 0;
    bool hasDigit = false, hasPoint = false;
    for (;; ++end)
    {
        if (isDigit (text[end]))
            hasDigit = true;
        else if (text[end] == '.' && ! hasPoint)
            hasPoint = true;
        else
            break;
    }
    if (! hasDigit)
        return {};
    return Quantity { text.substring (0, end).trimCharactersAtStart ("+").getDoubleValue(), text.substring (end) };
}

// How many of the parameter's own unit one of this unit is.
std::optional<double> scaleOf (const juce::String& unit, const juce::String& own)
{
    if (unit.isEmpty() || unit == own)
        return 1.0;
    if (own == "ms" && (unit == "s" || unit == "sec"))
        return 1000.0;
    if (own == "hz" && (unit == "khz" || unit == "k"))
        return 1000.0;
    if ((own == "deg" && unit == juce::String::charToString (0xb0)) || (own == "grains" && unit == "x"))
        return 1.0;
    return {};
}

// The length of "1/8", "1/8t", "1/8d", "1/8." or "2bars" in quarter notes, with four in a bar.
std::optional<double> quartersIn (const juce::String& text)
{
    if (text == "0")
        return 0.0;
    const auto whole = [] (const juce::String& s) { return s.isNotEmpty() && s.length() < 4 && s.containsOnly ("0123456789") ? s.getIntValue() : 0; };
    if (text.endsWith ("bar") || text.endsWith ("bars"))
    {
        const int bars = whole (text.upToFirstOccurrenceOf ("bar", false, false));
        return bars > 0 ? std::optional { 4.0 * bars } : std::nullopt;
    }
    const auto last = text.getLastCharacter();
    const double ratio = last == 't' ? 2.0 / 3.0 : last == 'd' || last == '.' ? 1.5 : 1.0;
    const auto plain = isDigit (last) ? text : text.dropLastCharacters (1);
    const int above = whole (plain.upToFirstOccurrenceOf ("/", false, false)), below = whole (plain.fromFirstOccurrenceOf ("/", false, false));
    if (above == 0 || below == 0 || (! isDigit (last) && juce::exactlyEqual (ratio, 1.0)))
        return {};
    return ratio * 4.0 * above / below;
}

// The place in a list of notes. A note beyond either end gives that end, and one that is missing in between nothing.
std::optional<float> noteIn (const juce::StringArray& names, const juce::String& text)
{
    const auto wanted = quartersIn (text);
    if (! wanted.has_value() || names.isEmpty())
        return {};
    for (int i = 0; i < names.size(); ++i)
        if (const auto length = quartersIn (tidy (names[i])); length.has_value() && std::abs (*length - *wanted) < 1.0e-6)
            return static_cast<float> (i);
    const auto shortest = quartersIn (tidy (names[0])), longest = quartersIn (tidy (names[names.size() - 1]));
    if (shortest.has_value() && *wanted < *shortest)
        return 0.0f;
    if (longest.has_value() && *wanted > *longest)
        return static_cast<float> (names.size() - 1);
    return {};
}
}

std::optional<float> typedValue (const juce::String& typed, const juce::RangedAudioParameter& p, const juce::String& shown)
{
    auto text = tidy (typed);
    if (dynamic_cast<const juce::AudioParameterChoice*> (&p) != nullptr)
        return noteIn (p.getAllValueStrings(), text);

    const auto& limits = p.getNormalisableRange().getRange();
    const auto own = p.getLabel().toLowerCase();
    if (text.isNotEmpty() && ! text.containsAnyOf ("0123456789"))   // "Off", or silence
    {
        if (text == "c" && p.getParameterID() == id::pan.getParamID())
            return 0.0f;
        const auto lowest = tidy (p.getText (0.0f, 0));
        return text == lowest || text == lowest + own ? std::optional { limits.getStart() } : std::nullopt;
    }

    double side = 1.0;
    if (p.getParameterID() == id::pan.getParamID())
    {
        const bool isLeft = text.startsWithChar ('l') || text.endsWithChar ('l');
        if (isLeft || text.startsWithChar ('r') || text.endsWithChar ('r'))
        {
            text = text.trimCharactersAtStart ("lr").trimCharactersAtEnd ("lr");
            if (! isDigit (text[0]))
                return {};
            side = isLeft ? -1.0 : 1.0;
        }
    }
    if (own == "grains" && text.startsWithChar ('x'))
        text = text.substring (1);
    const auto quantity = quantityIn (text);
    if (! quantity.has_value())
        return {};
    auto scale = scaleOf (quantity->unit, own);
    if (! scale.has_value())
        return {};
    if (quantity->unit.isEmpty())
        if (const auto now = quantityIn (tidy (shown)); now.has_value())
        {
            const double other = scaleOf (now->unit, own).value_or (1.0);
            const bool onlyFitsOwn = quantity->number * other > limits.getEnd() && quantity->number >= limits.getStart() && quantity->number <= limits.getEnd();
            if (! onlyFitsOwn)
                scale = other;
        }
    if (p.getParameterID() == id::sinkDepth.getParamID())
        return sinkDepthFor (static_cast<float> (side * quantity->number * *scale));
    return static_cast<float> (juce::jlimit<double> (limits.getStart(), limits.getEnd(), side * quantity->number * *scale));
}

} // namespace nebula::ui
