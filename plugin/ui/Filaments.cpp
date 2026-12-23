#include "Filaments.h"

#include <bit>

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

void Filaments::add (Light& to, const Light& from, float amount)
{
    to.red += amount * from.red;
    to.green += amount * from.green;
    to.blue += amount * from.blue;
    to.alpha += amount * from.alpha;
}

std::array<float, 3> Filaments::colourOf (float height, float brightness)
{
    constexpr std::array<std::array<float, 3>, 3> steps { { { 96.0f, 98.0f, 255.0f }, { 176.0f, 104.0f, 255.0f }, { 255.0f, 132.0f, 222.0f } } };
    const auto below = height < 0.5f ? 0u : 1u;
    std::array<float, 3> mixed;
    for (std::size_t i = 0; i < 3; ++i)
    {
        const float hue = steps[below][i] + (steps[below + 1][i] - steps[below][i]) * (2.0f * height - static_cast<float> (below));
        mixed[i] = hue + (255.0f - hue) * 0.75f * brightness * brightness;
    }
    return mixed;
}

// Only the notes of a normal sound should shine: they are between -35 and -20 dB, over a floor near -50 dB.
float Filaments::brightnessOf (float decibels) { return std::pow (juce::jlimit (0.0f, 1.0f, (decibels + 60.0f) / 45.0f), 1.5f); }

void Filaments::advance (const fx::Bands& levels, Aurora now, float seconds)
{
    time += seconds;
    aurora = now;
    travelled += seconds * 3.2f * std::pow (aurora.rate, 1.4f);
    // A loud or dense sound must not turn many threads white at once, so it is dimmed until only its strongest is near that.
    constexpr float brightest = -29.0f, riseSeconds = 0.15f, fallSeconds = 2.0f;
    const float strongest = *std::max_element (levels.begin(), levels.end());
    loudest += (1.0f - std::exp (-seconds / (strongest > loudest ? riseSeconds : fallSeconds))) * (strongest - loudest);
    const float dimmed = std::min (0.0f, brightest - loudest);
    untilNext -= std::min (seconds, static_cast<float> (past.size()) * secondsPerValue);
    while (untilNext <= 0.0f)
    {
        untilNext += secondsPerValue;
        newest = (newest + 1) % past.size();
        std::transform (levels.begin(), levels.end(), past[newest].begin(), [&] (float level) { return brightnessOf (level + dimmed); });
    }
}

float Filaments::levelAt (int thread, float valuesAgo) const
{
    const auto smooth = [&] (int ago)
    {
        constexpr std::array<float, 5> weights { 1.0f, 2.0f, 3.0f, 2.0f, 1.0f };
        float sum = 0.0f;
        for (int i = 0; i < 5; ++i)
        {
            const auto back = static_cast<std::size_t> (juce::jlimit (0, static_cast<int> (past.size()) - 1, ago + i - 2));
            sum += weights[static_cast<std::size_t> (i)] * past[(newest + past.size() - back) % past.size()][static_cast<std::size_t> (thread)];
        }
        return sum / 9.0f;
    };
    const auto whole = static_cast<int> (valuesAgo);
    const float part = valuesAgo - static_cast<float> (whole);
    return std::min (1.0f, 1.3f * (smooth (whole) * (1.0f - part) + smooth (whole + 1) * part));
}

void Filaments::drawThreads (float scale, bool inColour, float width, float height)
{
    // Three lines over each other. With an empty fourth, the compiler can use vector instructions.
    constexpr std::array<float, 4> thicknesses { 0.9f, 2.4f, 6.0f, 0.0f };
    std::array<float, 4> furthest, most;   // how far each one shines from its middle, and how much
    for (std::size_t i = 0; i < thicknesses.size(); ++i)
    {
        furthest[i] = 0.5f * thicknesses[i] * scale + 0.5f;
        most[i] = std::min (1.0f, thicknesses[i] * scale);
    }
    const float sinceNewest = 1.0f - untilNext / secondsPerValue;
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
            const float v = levelAt (thread, std::max (0.0f, e * numShown - sinceNewest)), square = v * v;
            const float ends = (0.25f + 0.75f * eased (e / 0.4f)) * std::min (1.0f, 10.0f * e) * std::min (1.0f, 3.2f * (1.0f - e)) * (inColour ? 1.0f : 0.35f);
            stops[static_cast<std::size_t> (i)] = { inColour ? colourOf (up, v) : std::array { 150.0f + 40.0f * v, 146.0f + 39.0f * v, 190.0f + 30.0f * v }, { ends * (0.15f + 0.85f * v), ends * std::min (1.0f, 1.15f * square), ends * 0.3f * square } };
        }
        const auto roved = static_cast<float> (std::fmod (travelled * paceOf (thread), juce::MathConstants<double>::twoPi));
        const auto heightAt = [&] (float e)
        {
            return 0.5f * height + (0.5f - up) * (height - 12.0f) * (0.13f + 0.87f * eased (e / 0.55f))
                   + (1.5f + 5.5f * e) * std::sin (5.2f * e - 0.55f * t + 2.3f * up)
                   + (0.6f + 2.2f * e) * std::sin (11.0f * e - 0.8f * t + 0.9f * static_cast<float> (thread))
                   + aurora.width * (5.0f + 8.0f * up) * eased (e / 0.45f) * std::sin (3.4f * e + 2.4f * static_cast<float> (thread) - roved);
        };
        const auto first = static_cast<int> (std::ceil (glowRoom * scale)), last = std::min (columns, static_cast<int> ((glowRoom + width) * scale));
        float y = heightAt (0.0f);
        for (int column = first; column < last; ++column)
        {
            const float e = juce::jlimit (0.0f, 1.0f, ((static_cast<float> (column) + 0.5f) / scale - glowRoom) / width);
            const float nextY = heightAt (e), slope = (nextY - y) * scale, across = 1.0f / std::sqrt (1.0f + slope * slope);
            y = nextY;
            const float place = e * numStops, part = place - std::floor (place);
            const auto& a = stops[std::min<std::size_t> (static_cast<std::size_t> (place), numStops - 1)];
            const auto& b = *(&a + 1);
            const auto between = [part] (float from, float to) { return from + (to - from) * part; };
            const std::array<float, 3> colour { between (a.colour[0], b.colour[0]), between (a.colour[1], b.colour[1]), between (a.colour[2], b.colour[2]) };
            const std::array<float, 4> alpha { between (a.alpha[0], b.alpha[0]), between (a.alpha[1], b.alpha[1]), between (a.alpha[2], b.alpha[2]), 0.0f };
            const float middle = (glowRoom + y) * scale - 0.5f, reach = furthest[2] / across;
            const Light light { colour[0], colour[1], colour[2], 255.0f };
            const int top = std::max (0, static_cast<int> (std::ceil (middle - reach))), bottom = std::min (rows - 1, static_cast<int> (middle + reach));
            for (int row = top; row <= bottom; ++row)
            {
                const float away = std::abs (static_cast<float> (row) - middle) * across;
                std::array<float, 4> amounts;
                for (std::size_t i = 0; i < amounts.size(); ++i)
                    amounts[i] = alpha[i] * std::min (most[i], std::max (0.0f, furthest[i] - away));
                const float amount = amounts[0] + amounts[1] + amounts[2];
                add (lights[static_cast<std::size_t> (row * columns + column)], light, amount);
            }
        }
    }
}

// A blurred copy, and the curtains of AURORA. Both are made in small, where it is much quicker and looks the same.
void Filaments::makeGlow (float scale)
{
    cell = std::max (1, juce::roundToInt (2.5f * scale));
    across = (columns + cell - 1) / cell;
    down = (rows + cell - 1) / cell;
    glow.assign (static_cast<std::size_t> (across * down), {});
    const float share = 1.0f / static_cast<float> (cell * cell);
    // Like a screen, a pixel holds no more light than white.
    const auto held = [] (const Light& l) { return Light { std::min (255.0f, l.red), std::min (255.0f, l.green), std::min (255.0f, l.blue), std::min (255.0f, l.alpha) }; };
    for (int y = 0; y < rows; ++y)
    {
        const auto* light = lights.data() + y * columns;
        auto* sum = glow.data() + y / cell * across;
        for (int x = 0; x < columns; x += cell, ++sum)
            for (int i = 0; i < std::min (cell, columns - x); ++i)
                add (*sum, held (*light++), share);
    }

    curtains.assign (glow.size(), {});
    if (aurora.width > 0.0f)
        for (int y = 0; y < down; ++y)
            for (int x = 0; x < across; ++x)
            {
                const float e = (static_cast<float> (x) + 0.5f) / static_cast<float> (across), high = (static_cast<float> (y * cell) / scale) / 22.0f;
                const float inside = juce::jlimit (0.0f, 1.0f, e / 0.22f) * juce::jlimit (0.0f, 1.0f, (0.96f - e) / 0.26f) * std::min (1.0f, high);
                for (int i = 1; i < 12 && y + i < down; ++i)
                    add (curtains[static_cast<std::size_t> (y * across + x)], glow[static_cast<std::size_t> ((y + i) * across + x)], 0.15f * aurora.width * inside * (1.0f - static_cast<float> (i) / 12.0f));
            }

    const float spread = 5.0f * scale / static_cast<float> (cell);
    std::array<float, 7> weights {};
    float total = 0.0f;
    for (std::size_t i = 0; i < weights.size(); ++i)
        total += (i == 0 ? 1.0f : 2.0f) * (weights[i] = std::exp (-0.5f * juce::square (static_cast<float> (i) / spread)));
    for (float& weight : weights)
        weight /= total;
    for (const auto& [stepX, stepY] : { std::pair { 1, 0 }, std::pair { 0, 1 } })
    {
        blurred.assign (glow.size(), {});
        for (int y = 0; y < down; ++y)
            for (int x = 0; x < across; ++x)
            {
                const int place = stepX > 0 ? x : y, size = stepX > 0 ? across : down;
                const auto here = static_cast<std::size_t> (y * across + x);
                for (int i = std::max (-6, -place); i <= std::min (6, size - 1 - place); ++i)
                    add (blurred[here], glow[here + static_cast<std::size_t> (i * (stepX + stepY * across))], weights[static_cast<std::size_t> (std::abs (i))]);
            }
        std::swap (glow, blurred);
    }

    constexpr float strength = 0.65f;
    for (std::size_t i = 0; i < glow.size(); ++i)
        add (curtains[i], glow[i], strength);
    places.resize (static_cast<std::size_t> (columns));
    for (int x = 0; x < columns; ++x)
        places[static_cast<std::size_t> (x)] = between (x, across);
}

Filaments::Between Filaments::between (int pixel, int numCells) const
{
    const float in = juce::jlimit (0.0f, static_cast<float> (numCells - 1), (static_cast<float> (pixel) + 0.5f) / static_cast<float> (cell) - 0.5f);
    const int first = std::min (static_cast<int> (in), std::max (0, numCells - 2));
    return { first, std::min (first + 1, numCells - 1), in - static_cast<float> (first) };
}

void Filaments::addGlowTo (int row)
{
    const auto [top, bottom, partY] = between (row, down);
    const Light *above = curtains.data() + top * across, *below = curtains.data() + bottom * across;
    auto* pixel = lights.data() + row * columns;
    for (const auto& [left, right, partX] : places)
    {
        add (*pixel, above[left], (1.0f - partX) * (1.0f - partY));
        add (*pixel, above[right], partX * (1.0f - partY));
        add (*pixel, below[left], (1.0f - partX) * partY);
        add (*pixel, below[right], partX * partY);
        ++pixel;
    }
}

void Filaments::draw (juce::Graphics& g, juce::Rectangle<float> area, bool inColour)
{
    const float scale = juce::jlimit (0.5f, 2.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    const auto whole = area.expanded (glowRoom);
    columns = juce::roundToInt (whole.getWidth() * scale);
    rows = juce::roundToInt (whole.getHeight() * scale);
    lights.assign (static_cast<std::size_t> (columns * rows), {});
    drawThreads (scale, inColour, area.getWidth(), area.getHeight());
    if (inColour)
        makeGlow (scale);

    if (image.getWidth() != columns || image.getHeight() != rows)
        image = juce::Image (juce::Image::ARGB, columns, rows, false, juce::SoftwareImageType());
    {
        const juce::Image::BitmapData pixels (image, juce::Image::BitmapData::writeOnly);
        // Adding this leaves the nearest whole number in the lowest bits, which is quicker than rounding.
        const auto byte = [] (float light, float most) { return static_cast<juce::uint8> (std::bit_cast<std::uint32_t> (std::min (light, most) + 12582912.0f)); };
        for (int y = 0; y < rows; ++y)
        {
            if (inColour)
                addGlowTo (y);
            const auto* light = lights.data() + y * columns;
            auto* pixel = reinterpret_cast<juce::PixelARGB*> (pixels.getLinePointer (y));
            for (int x = 0; x < columns; ++x, ++light)
            {
                const float alpha = std::min (255.0f, light->alpha);
                // JUCE's pixels are already multiplied by their alpha, as the light is.
                pixel[x].setARGB (byte (alpha, 255.0f), byte (light->red, alpha), byte (light->green, alpha), byte (light->blue, alpha));
            }
        }
    }
    g.setOpacity (1.0f);
    g.drawImage (image, whole);
}

} // namespace nebula::ui
