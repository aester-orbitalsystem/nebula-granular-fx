#include "LfoLinks.h"

#include "Formats.h"

namespace nebula::ui
{

namespace
{
struct Name { const char *control, *algorithm; };

// In the order of ModTarget.
constexpr std::array<Name, numModTargets> targetNames { {
    { "", "" }, { "SIZE", "" }, { "DENSITY", "" }, { "POSITION", "" }, { "TEXTURE", "" }, { "MIX", "" }, { "REACH", "DRIFT" }, { "WANDER", "DRIFT" },
    { "SHAPE", "" }, { "REVERSE", "" }, { "MEMORY", "" }, { "STRETCH", "" }, { "RADIUS", "ORBIT" }, { "GAP", "ORBIT" }, { "GLOW", "HALO" },
    { "DIFFUSE", "HALO" }, { "TINT", "HALO" }, { "FLOW", "TIDE" }, { "SWELL", "TIDE" }, { "WAVES", "TIDE" }, { "EXPOSE", "AFTERIMAGE" },
    { "BLUR", "AFTERIMAGE" }, { "SPREAD", "" }, { "JITTER", "" }, { "RANGE", "" }, { "ROAM", "" }, { "WIDTH", "" }, { "PAN", "" },
    { "RATE", "DRIFT" }, { "RATE", "ORBIT" }, { "RATE", "TIDE" }, { "RATE", "AFTERIMAGE" }, { "BLOOM", "HALO" }, { "LINGER", "AFTERIMAGE" },
    { "RETURN", "" }, { "MONO LOW", "" } } };

juce::String called (int lfo) { return "LFO " + juce::String (lfo + 1); }
}

juce::String targetName (ModTarget t) { return targetNames[static_cast<std::size_t> (t)].control; }
juce::String targetAlgorithm (ModTarget t) { return targetNames[static_cast<std::size_t> (t)].algorithm; }
juce::String shownAmount (float amount) { return inSignedPercent (100.0f * amount); }

void drawDot (juce::Graphics& g, juce::Point<float> centre, int lfo, float radius)
{
    const auto disc = [&] (float r, juce::Colour c)
    {
        g.setColour (c);
        g.fillEllipse (juce::Rectangle<float> { 2.0f * r, 2.0f * r }.withCentre (centre));
    };
    disc (radius + 2.5f, colour::background);
    disc (radius, link::colourOf (lfo));
    drawText (g, juce::String (lfo + 1), mediumFont (1.45f * radius), colour::field, juce::Rectangle<float> { 3.0f * radius, 3.0f * radius }.withCentre (centre));
}

void drawArrows (juce::Graphics& g, juce::Point<float> centre, int lfo, float radius, float bounce)
{
    constexpr float half = 0.5f * link::arrow;
    juce::Path arrows;
    for (const float way : { -1.0f, 1.0f })
    {
        const float tip = centre.y + way * (radius + half + 3.0f + juce::jmax (0.0f, bounce));
        arrows.startNewSubPath (centre.x - half, tip - way * half);
        arrows.lineTo (centre.x, tip);
        arrows.lineTo (centre.x + half, tip - way * half);
    }
    g.setColour (link::colourOf (lfo));
    g.strokePath (arrows, juce::PathStrokeType { link::arrowWidth, juce::PathStrokeType::curved, juce::PathStrokeType::rounded });
}

LfoLinks::LfoLinks (NebulaProcessor& p, MenuLook& look) : menuLook (look), processor (p) { refresh(); }

void LfoLinks::refresh()
{
    amounts = processor.lfoAmounts();
    for (int lfo = 0; lfo < numLfos; ++lfo)
    {
        const auto& p = processor.parameter (id::lfo (lfo + 1, "Depth"));
        depths[static_cast<std::size_t> (lfo)] = p.convertFrom0to1 (p.getValue()) / 100.0f;
        auto& list = order[static_cast<std::size_t> (lfo)];
        std::erase_if (list, [&] (ModTarget t) { return ! amounts.get (lfo, t).has_value(); });
        for (std::size_t t = 1; t < numModTargets; ++t)
            if (const auto target = static_cast<ModTarget> (t); amounts.get (lfo, target).has_value() && std::find (list.begin(), list.end(), target) == list.end())
                list.push_back (target);
    }
}

std::vector<ModTarget> LfoLinks::targetsOf (int lfo) const { return order[static_cast<std::size_t> (lfo)]; }

MovedTargets LfoLinks::moved() const
{
    MovedTargets result {};
    for (int lfo = 0; lfo < numLfos; ++lfo)
        for (std::size_t t = 1; t < numModTargets; ++t)
            result[t] |= std::abs (depth (lfo) * amounts.get (lfo, static_cast<ModTarget> (t)).value_or (0.0f)) > 0.0f;
    return result;
}

void LfoLinks::set (Link l, float amount)
{
    processor.setLfoAmount (l.lfo, l.target, std::round (1000.0f * juce::jlimit (-1.0f, 1.0f, amount)) / 1000.0f);
    refresh();
}

void LfoLinks::finish() { processor.lfoAmountsChanged(); }

void LfoLinks::drop (Link l)
{
    const auto name = targetName (l.target);
    if (amount (l).has_value())
        say (called (l.lfo) + " already moves " + name + ". Drag its dot up or down to set how far");
    else
    {
        set (l, link::firstAmount);
        finish();
        say (called (l.lfo) + " moves " + name + ". Drag its dot up or down to set how far", 4.0f);
        last = l;
        lastUntil = now() + 6.0;
    }
    juce::NullCheckedInvocation::invoke (onChoose, l.lfo);
}

void LfoLinks::remove (Link l)
{
    if (! amount (l).has_value())
        return;
    processor.setLfoAmount (l.lfo, l.target, {});
    refresh();
    finish();
    say (called (l.lfo) + " no longer moves " + targetName (l.target));
}

std::optional<LfoLinks::Link> LfoLinks::dropped() const { return now() < lastUntil && last.has_value() && amount (*last).has_value() ? last : std::nullopt; }

void LfoLinks::say (const juce::String& text, float seconds)
{
    said = text;
    saidUntil = now() + static_cast<double> (seconds);
}

juce::String LfoLinks::note() const
{
    if (! carry.has_value())
        return now() < saidUntil ? said : juce::String {};
    if (under != ModTarget::off)
        return "Release to move " + targetName (under) + " with " + called (carry->lfo);
    return {};
}

juce::String LfoLinks::hintFor (Link l, const char* gesture)
{
    return juce::String (gesture) + ": how far " + called (l.lfo) + " moves " + targetName (l.target) + ". Double-click removes it";
}

} // namespace nebula::ui
