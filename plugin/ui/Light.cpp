#include "Light.h"

#include <bit>

namespace nebula::ui
{

void Light::add (Pixel& to, const Pixel& from, float amount)
{
    to.red += amount * from.red;
    to.green += amount * from.green;
    to.blue += amount * from.blue;
    to.alpha += amount * from.alpha;
}

Light::Colour Light::colourOf (float height, float brightness)
{
    constexpr std::array<Colour, 3> steps { { { 96.0f, 98.0f, 255.0f }, { 176.0f, 104.0f, 255.0f }, { 255.0f, 132.0f, 222.0f } } };
    const auto below = height < 0.5f ? 0u : 1u;
    Colour mixed;
    for (std::size_t i = 0; i < 3; ++i)
    {
        const float hue = steps[below][i] + (steps[below + 1][i] - steps[below][i]) * (2.0f * height - static_cast<float> (below));
        mixed[i] = hue + (255.0f - hue) * 0.75f * brightness * brightness;
    }
    return mixed;
}

Light::Point Light::point (juce::Point<float> at, float height, float level, float opacity)
{
    const float square = level * level;
    return { at, colourOf (juce::jlimit (0.0f, 1.0f, height), 0.72f * level),
             { opacity * (0.15f + 0.85f * level), opacity * std::min (1.0f, 1.1f * square), opacity * 0.24f * square } };
}

void Light::open (const juce::Graphics& g, float areaWidth, float areaHeight)
{
    pixelsPerUnit = juce::jlimit (0.5f, 2.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    width = juce::roundToInt ((areaWidth + 2.0f * room) * pixelsPerUnit);
    height = juce::roundToInt ((areaHeight + 2.0f * room) * pixelsPerUnit);
    lights.assign (static_cast<std::size_t> (width * height), {});
}

void Light::addThread (std::span<const Point> points, const Widths& widths)
{
    using Place = juce::Point<float>;
    const auto dot = [] (Place a, Place b) { return a.x * b.x + a.y * b.y; };
    constexpr float shortest = 1.0e-3f, faintest = 0.012f;

    // Points on the same place are one, or the thread would have no direction there.
    joints.clear();
    for (const auto& p : points)
        joints.push_back ({ Place { (room + p.at.x) * pixelsPerUnit - 0.5f, (room + p.at.y) * pixelsPerUnit - 0.5f }, {} });
    const auto directionAfter = [&] (std::size_t i) -> Place
    {
        const auto d = joints[i + 1].at - joints[i].at;
        const float length = std::sqrt (dot (d, d));
        return length < shortest ? Place {} : d / length;
    };
    // Two pieces share the pixels around a joint along the line halfway between them, so none is lit twice or left dark.
    for (std::size_t i = 0; i < joints.size(); ++i)
    {
        const auto before = i > 0 ? directionAfter (i - 1) : Place {}, after = i + 1 < joints.size() ? directionAfter (i) : Place {};
        joints[i].across = before + after;
    }

    for (std::size_t n = 0; n + 1 < joints.size(); ++n)
    {
        const auto direction = directionAfter (n);
        if (dot (direction, direction) < 0.5f)
            continue;
        const auto &from = points[n], &to = points[n + 1];
        std::array<float, 3> furthest, most;   // how far each line shines from its middle, and how much
        for (std::size_t i = 0; i < widths.size(); ++i)
        {
            const float thickness = widths[i] * 0.5f * (from.size + to.size) * pixelsPerUnit;
            furthest[i] = 0.5f * thickness + 0.5f;
            most[i] = std::min (1.0f, thickness);
        }
        float reach = 0.0f;
        for (std::size_t i = 0; i < widths.size(); ++i)
            if (std::max (from.alpha[i], to.alpha[i]) >= faintest)
                reach = std::max (reach, furthest[i]);
        if (reach <= 0.0f)
            continue;

        const auto a = joints[n].at, b = joints[n + 1].at;
        // At a turn back, the halves would reach far out. There each piece ends square.
        const auto edge = [&] (Place across) { return dot (across, direction) > 0.5f ? across : direction; };
        const auto start = edge (joints[n].across), end = edge (joints[n + 1].across);

        const auto light = [&] (int x, int y)
        {
            const Place p { static_cast<float> (x), static_cast<float> (y) };
            const float past = dot (p - a, start), left = dot (b - p, end);
            if (past < 0.0f || left <= 0.0f)
                return;
            const float away = std::abs ((p.x - a.x) * direction.y - (p.y - a.y) * direction.x);
            const float t = past / (past + left);
            float amount = 0.0f;
            for (std::size_t i = 0; i < widths.size(); ++i)
                amount += (from.alpha[i] + (to.alpha[i] - from.alpha[i]) * t) * std::min (most[i], std::max (0.0f, furthest[i] - away));
            const auto mix = [t] (float u, float v) { return u + (v - u) * t; };
            add (lights[static_cast<std::size_t> (y * width + x)],
                 { mix (from.colour[0], to.colour[0]), mix (from.colour[1], to.colour[1]), mix (from.colour[2], to.colour[2]), 255.0f }, amount);
        };

        // Along the longer side, only what lies near the middle of the line.
        const bool isFlat = std::abs (direction.x) >= std::abs (direction.y);
        const float along = isFlat ? direction.x : direction.y, aside = isFlat ? direction.y : direction.x;
        const float slope = aside / along, half = reach / std::abs (along), slack = reach * std::abs (aside) + 1.0f;
        const float a1 = isFlat ? a.x : a.y, a2 = isFlat ? a.y : a.x, b1 = isFlat ? b.x : b.y;
        const int size1 = isFlat ? width : height, size2 = isFlat ? height : width;
        const int first = std::max (0, static_cast<int> (std::ceil (std::min (a1, b1) - slack))), last = std::min (size1 - 1, static_cast<int> (std::floor (std::max (a1, b1) + slack)));
        for (int i = first; i <= last; ++i)
        {
            const float middle = a2 + slope * (static_cast<float> (i) - a1);
            const int low = std::max (0, static_cast<int> (std::ceil (middle - half))), high = std::min (size2 - 1, static_cast<int> (std::floor (middle + half)));
            for (int k = low; k <= high; ++k)
                isFlat ? light (i, k) : light (k, i);
        }
    }
}

void Light::addLamp (juce::Point<float> centre, float radius, Colour colour, float strength)
{
    const float x = (room + centre.x) * pixelsPerUnit - 0.5f, y = (room + centre.y) * pixelsPerUnit - 0.5f, r = radius * pixelsPerUnit;
    if (r <= 0.0f || strength <= 0.0f)
        return;
    const Pixel full { colour[0], colour[1], colour[2], 255.0f };
    for (int row = std::max (0, static_cast<int> (std::ceil (y - r))); row <= std::min (height - 1, static_cast<int> (std::floor (y + r))); ++row)
        for (int column = std::max (0, static_cast<int> (std::ceil (x - r))); column <= std::min (width - 1, static_cast<int> (std::floor (x + r))); ++column)
        {
            const float away = std::hypot (static_cast<float> (column) - x, static_cast<float> (row) - y) / r;
            if (away < 1.0f)
                add (lights[static_cast<std::size_t> (row * width + column)], full, strength * (away < 0.35f ? 1.0f - 0.62f * away / 0.35f : 0.38f * (1.0f - away) / 0.65f));
        }
}

void Light::shrink()
{
    cell = std::max (1, juce::roundToInt (2.5f * pixelsPerUnit));
    across = (width + cell - 1) / cell;
    down = (height + cell - 1) / cell;
    glow.assign (static_cast<std::size_t> (across * down), {});
    const float share = 1.0f / static_cast<float> (cell * cell);
    // Like a screen, a pixel holds no more light than white.
    const auto held = [] (const Pixel& l) { return Pixel { std::min (255.0f, l.red), std::min (255.0f, l.green), std::min (255.0f, l.blue), std::min (255.0f, l.alpha) }; };
    for (int y = 0; y < height; ++y)
    {
        const auto* light = lights.data() + y * width;
        auto* sum = glow.data() + y / cell * across;
        for (int x = 0; x < width; x += cell, ++sum)
            for (int i = 0; i < std::min (cell, width - x); ++i)
                add (*sum, held (*light++), share);
    }
}

void Light::blur()
{
    const float spread = 5.0f * pixelsPerUnit / static_cast<float> (cell);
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
    for (auto& light : glow)
        light = { glowStrength * light.red, glowStrength * light.green, glowStrength * light.blue, glowStrength * light.alpha };
}

Light::Between Light::between (int pixel, int numCells) const
{
    const float in = juce::jlimit (0.0f, static_cast<float> (numCells - 1), (static_cast<float> (pixel) + 0.5f) / static_cast<float> (cell) - 0.5f);
    const int first = std::min (static_cast<int> (in), std::max (0, numCells - 2));
    return { first, std::min (first + 1, numCells - 1), in - static_cast<float> (first) };
}

void Light::addCellsTo (int row)
{
    const auto [top, bottom, partY] = between (row, down);
    const Pixel *above = glow.data() + top * across, *below = glow.data() + bottom * across;
    auto* pixel = lights.data() + row * width;
    for (const auto& [left, right, partX] : places)
    {
        add (*pixel, above[left], (1.0f - partX) * (1.0f - partY));
        add (*pixel, above[right], partX * (1.0f - partY));
        add (*pixel, below[left], (1.0f - partX) * partY);
        add (*pixel, below[right], partX * partY);
        ++pixel;
    }
}

void Light::draw (juce::Graphics& g, juce::Rectangle<float> area, float opacity)
{
    shrink();
    blur();
    show (g, area, true, opacity);
}

void Light::show (juce::Graphics& g, juce::Rectangle<float> area, bool withCells, float opacity)
{
    if (withCells)
    {
        places.resize (static_cast<std::size_t> (width));
        for (int x = 0; x < width; ++x)
            places[static_cast<std::size_t> (x)] = between (x, across);
    }
    if (image.getWidth() != width || image.getHeight() != height)
        image = juce::Image (juce::Image::ARGB, width, height, false, juce::SoftwareImageType());
    {
        const juce::Image::BitmapData data (image, juce::Image::BitmapData::writeOnly);
        // Adding this leaves the nearest whole number in the lowest bits, which is quicker than rounding.
        const auto byte = [] (float light, float most) { return static_cast<juce::uint8> (std::bit_cast<std::uint32_t> (std::min (light, most) + 12582912.0f)); };
        for (int y = 0; y < height; ++y)
        {
            if (withCells)
                addCellsTo (y);
            const auto* light = lights.data() + y * width;
            auto* pixel = reinterpret_cast<juce::PixelARGB*> (data.getLinePointer (y));
            for (int x = 0; x < width; ++x, ++light)
            {
                const float alpha = std::min (255.0f, light->alpha);
                // JUCE's pixels are already multiplied by their alpha, as the light is.
                pixel[x].setARGB (byte (alpha, 255.0f), byte (light->red, alpha), byte (light->green, alpha), byte (light->blue, alpha));
            }
        }
    }
    g.setOpacity (opacity);
    g.drawImage (image, area.expanded (room));
}

} // namespace nebula::ui
