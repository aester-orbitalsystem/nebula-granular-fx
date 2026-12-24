#include "SkyCaption.h"

#include "Theme.h"

#include <cmath>

namespace nebula::ui
{

namespace
{
constexpr float comes = 1.6f, stays = 9.0f, goes = 2.4f, breathLasts = 7.0f;   // seconds

float smooth (float x) { x = juce::jlimit (0.0f, 1.0f, x); return x * x * (3.0f - 2.0f * x); }
}

SkyCaption::SkyCaption()
{
    setInterceptsMouseClicks (false, false);
    setAccessible (false);
}

void SkyCaption::say (const sky::Words& now)
{
    words = now;
    age = 0.0f;
}

void SkyCaption::advance (float seconds)
{
    if (isSpeaking() && (age += seconds) >= comes + stays + goes)
        words = {};
    const float before = std::exchange (shown, isSpeaking() ? smooth (age / comes) * (1.0f - smooth ((age - comes - stays) / goes)) : 0.0f);
    star = juce::jlimit (0.0f, 1.0f, star + (breathes ? seconds : -seconds) / 4.0f);
    breath = std::fmod (breath + seconds / breathLasts, 1.0f);
    waited += seconds;
    const bool isMoving = star > 0.0f && waited > 0.045f;   // it is slow, so 20 pictures a second are enough
    if (std::abs (shown - before) > 0.0f || isMoving || (star <= 0.0f && std::exchange (wasThere, false)))
    {
        waited = 0.0f;
        wasThere = star > 0.0f;
        repaint();
    }
}

void SkyCaption::paint (juce::Graphics& g)
{
    if (star > 0.0f)
    {
        // As a Cepheid does: it brightens quickly and dims slowly.
        const float light = breath < 0.32f ? smooth (breath / 0.32f) : 1.0f - smooth ((breath - 0.32f) / 0.68f), there = smooth (star);
        const juce::Point centre { 26.0f, 30.0f };
        const float reach = 17.0f + 9.0f * light;
        juce::ColourGradient halo { colour::ink.withAlpha (there * (0.16f + 0.24f * light)), centre, colour::ink.withAlpha (0.0f), centre.translated (reach, 0.0f), true };
        halo.addColour (0.22, colour::ink.withAlpha (there * (0.07f + 0.13f * light)));
        halo.addColour (0.55, colour::ink.withAlpha (there * (0.015f + 0.035f * light)));
        g.setGradientFill (halo);
        g.fillEllipse (juce::Rectangle<float> { 2.0f * reach, 2.0f * reach }.withCentre (centre));
        const float size = 1.9f + 0.7f * light;
        g.setColour (colour::ink.withAlpha (there * (0.62f + 0.38f * light)));
        g.fillEllipse (juce::Rectangle<float> { 2.0f * size, 2.0f * size }.withCentre (centre));
    }
    if (shown <= 0.0f || ! isSpeaking())
        return;
    const auto area = getLocalBounds().toFloat();
    drawText (g, words.name, titleFont (27.0f), colour::ink.withMultipliedAlpha (0.92f * shown), area.withHeight (32.0f), juce::Justification::centredLeft);
    drawText (g, words.line, textFont (15.0f, 0.02f), colour::muted.withMultipliedAlpha (shown), area.withTop (34.0f).withHeight (22.0f), juce::Justification::centredLeft);
}

} // namespace nebula::ui
