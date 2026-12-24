#include "Filaments.h"

namespace nebula::ui
{

namespace
{
float eased (float x)
{
    x = juce::jlimit (0.0f, 1.0f, x);
    return x * x * (3.0f - 2.0f * x);
}

// How fast each thread travels beside the others, in no order.
float paceOf (int thread)
{
    const float x = 43758.5f * std::sin (12.9898f * static_cast<float> (thread + 1));
    return 0.6f + 0.8f * (x - std::floor (x));
}
}

void Filaments::advance (const fx::Bands& levels, Aurora now, float seconds)
{
    time += seconds;
    aurora = now;
    travelled += seconds * 3.2f * std::pow (aurora.rate, 1.4f);
    heard.advance (levels, seconds);
}

void Filaments::drawThreads (bool inColour, float width, float height)
{
    const float scale = light.scale();
    const int columns = light.columns(), rows = light.rows();
    auto& pixels = light.pixels();
    // Three lines over each other. With an empty fourth, the compiler can use vector instructions.
    constexpr std::array<float, 4> thicknesses { Light::usualWidths[0], Light::usualWidths[1], Light::usualWidths[2], 0.0f };
    std::array<float, 4> furthest, most;   // how far each one shines from its middle, and how much
    for (std::size_t i = 0; i < thicknesses.size(); ++i)
    {
        furthest[i] = 0.5f * thicknesses[i] * scale + 0.5f;
        most[i] = std::min (1.0f, thicknesses[i] * scale);
    }
    const auto t = static_cast<float> (std::fmod (time, 20.0 * juce::MathConstants<double>::twoPi / 0.05));   // both waves close there
    for (int thread = 0; thread < numThreads; ++thread)
    {
        const float up = static_cast<float> (thread) / static_cast<float> (numThreads - 1);
        // The light at some places of the thread, and between them a mix of the two nearest.
        struct Stop { std::array<float, 3> colour; std::array<float, 3> alpha; };
        std::array<Stop, numStops + 1> stops;
        for (int i = 0; i <= numStops; ++i)
        {
            const float e = static_cast<float> (i) / numStops;
            const float v = heard.at (thread, e * numShown), square = v * v;
            const float ends = (0.25f + 0.75f * eased (e / 0.4f)) * std::min (1.0f, 10.0f * e) * std::min (1.0f, 3.2f * (1.0f - e)) * (inColour ? 1.0f : 0.35f);
            stops[static_cast<std::size_t> (i)] = { inColour ? Light::colourOf (up, v) : std::array { 150.0f + 40.0f * v, 146.0f + 39.0f * v, 190.0f + 30.0f * v }, { ends * (0.15f + 0.85f * v), ends * std::min (1.0f, 1.15f * square), ends * 0.3f * square } };
        }
        const auto roved = static_cast<float> (std::fmod (travelled * paceOf (thread), juce::MathConstants<double>::twoPi));
        const auto heightAt = [&] (float e)
        {
            return 0.5f * height + (0.5f - up) * (height - 12.0f) * (0.13f + 0.87f * eased (e / 0.55f))
                   + (1.5f + 5.5f * e) * std::sin (5.2f * e - 0.55f * t + 2.3f * up)
                   + (0.6f + 2.2f * e) * std::sin (11.0f * e - 0.8f * t + 0.9f * static_cast<float> (thread))
                   + aurora.width * (5.0f + 8.0f * up) * eased (e / 0.45f) * std::sin (3.4f * e + 2.4f * static_cast<float> (thread) - roved);
        };
        const auto first = static_cast<int> (std::ceil (Light::room * scale)), last = std::min (columns, static_cast<int> ((Light::room + width) * scale));
        float y = heightAt (0.0f);
        for (int column = first; column < last; ++column)
        {
            const float e = juce::jlimit (0.0f, 1.0f, ((static_cast<float> (column) + 0.5f) / scale - Light::room) / width);
            const float nextY = heightAt (e), slope = (nextY - y) * scale, across = 1.0f / std::sqrt (1.0f + slope * slope);
            y = nextY;
            const float place = e * numStops, part = place - std::floor (place);
            const auto& a = stops[std::min<std::size_t> (static_cast<std::size_t> (place), numStops - 1)];
            const auto& b = *(&a + 1);
            const auto between = [part] (float from, float to) { return from + (to - from) * part; };
            const std::array<float, 3> colour { between (a.colour[0], b.colour[0]), between (a.colour[1], b.colour[1]), between (a.colour[2], b.colour[2]) };
            const std::array<float, 4> alpha { between (a.alpha[0], b.alpha[0]), between (a.alpha[1], b.alpha[1]), between (a.alpha[2], b.alpha[2]), 0.0f };
            const float middle = (Light::room + y) * scale - 0.5f, reach = furthest[2] / across;
            const Light::Pixel full { colour[0], colour[1], colour[2], 255.0f };
            const int top = std::max (0, static_cast<int> (std::ceil (middle - reach))), bottom = std::min (rows - 1, static_cast<int> (middle + reach));
            for (int row = top; row <= bottom; ++row)
            {
                const float away = std::abs (static_cast<float> (row) - middle) * across;
                std::array<float, 4> amounts;
                for (std::size_t i = 0; i < amounts.size(); ++i)
                    amounts[i] = alpha[i] * std::min (most[i], std::max (0.0f, furthest[i] - away));
                const float amount = amounts[0] + amounts[1] + amounts[2];
                Light::add (pixels[static_cast<std::size_t> (row * columns + column)], full, amount);
            }
        }
    }
}

// Curtains of light that stand on the threads, fainter with height.
void Filaments::makeCurtains()
{
    const auto& glow = light.cells();
    const int across = light.cellColumns(), down = light.cellRows();
    curtains.assign (glow.size(), {});
    if (aurora.width <= 0.0f)
        return;
    for (int y = 0; y < down; ++y)
        for (int x = 0; x < across; ++x)
        {
            const float e = (static_cast<float> (x) + 0.5f) / static_cast<float> (across), high = (static_cast<float> (y * light.cellSize()) / light.scale()) / 22.0f;
            const float inside = juce::jlimit (0.0f, 1.0f, e / 0.22f) * juce::jlimit (0.0f, 1.0f, (0.96f - e) / 0.26f) * std::min (1.0f, high);
            for (int i = 1; i < 12 && y + i < down; ++i)
                Light::add (curtains[static_cast<std::size_t> (y * across + x)], glow[static_cast<std::size_t> ((y + i) * across + x)], 0.15f * aurora.width * inside * (1.0f - static_cast<float> (i) / 12.0f));
        }
}

void Filaments::draw (juce::Graphics& g, juce::Rectangle<float> area, bool inColour)
{
    light.open (g, area.getWidth(), area.getHeight());
    drawThreads (inColour, area.getWidth(), area.getHeight());
    if (inColour)
    {
        light.shrink();
        makeCurtains();
        light.blur();
        for (std::size_t i = 0; i < curtains.size(); ++i)
            Light::add (light.cells()[i], curtains[i], 1.0f);
    }
    light.show (g, area, inColour);
}

} // namespace nebula::ui
