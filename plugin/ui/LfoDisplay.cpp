#include "LfoDisplay.h"

#include "modulation/LfoShapes.h"

namespace nebula::ui
{

namespace
{
using Light = std::array<float, 3>;
constexpr Light hot { 255.0f, 238.0f, 250.0f };

Light mixed (const Light& a, const Light& b, float part)
{
    return { a[0] + (b[0] - a[0]) * part, a[1] + (b[1] - a[1]) * part, a[2] + (b[2] - a[2]) * part };
}

LightCanvas::Ink ink (const Light& c, float strength) { return { c[0], c[1], c[2], strength }; }

juce::Colour colourOf (const Light& c, float strength)
{
    return juce::Colour::fromFloatRGBA (c[0] / 255.0f, c[1] / 255.0f, c[2] / 255.0f, juce::jlimit (0.0f, 1.0f, strength));
}
}

void LightCanvas::clear (int width, int height, float newScale)
{
    scale = newScale;
    columns = juce::roundToInt (static_cast<float> (width) * scale);
    rows = juce::roundToInt (static_cast<float> (height) * scale);
    light.assign (static_cast<std::size_t> (columns * rows), {});
}

// Every piece lights the pixels beside it only, and none beyond its ends, so that no place counts twice.
void LightCanvas::line (const std::vector<Spot>& spots)
{
    for (std::size_t i = 0, next = 0; i + 1 < spots.size(); i = next)
    {
        // Pieces too short to see are joined: one pixel, or a quarter of the width of a wide line.
        const auto& a = spots[i];
        const auto from = a.at * scale;
        const float least = juce::jmax (1.0f, 0.25f * a.width * scale);
        for (next = i + 1; next + 1 < spots.size() && (spots[next].at * scale).getDistanceFrom (from) < least;)
            ++next;
        const auto& b = spots[next];
        const auto way = b.at * scale - from;
        const float length = way.getDistanceFromOrigin();
        if (length < 1.0e-4f || a.ink.strength + b.ink.strength < 0.002f)
            continue;
        const float width = 0.5f * (a.width + b.width) * scale, furthest = 0.5f * width + 0.5f, most = juce::jmin (1.0f, width);
        const auto along = way / length;
        const float left = juce::jmin (from.x, from.x + way.x) - furthest, right = juce::jmax (from.x, from.x + way.x) + furthest;
        const float top = juce::jmin (from.y, from.y + way.y) - furthest, bottom = juce::jmax (from.y, from.y + way.y) + furthest;
        for (int y = juce::jmax (0, static_cast<int> (std::floor (top))); y <= juce::jmin (rows - 1, static_cast<int> (std::ceil (bottom))); ++y)
            for (int x = juce::jmax (0, static_cast<int> (std::floor (left))); x <= juce::jmin (columns - 1, static_cast<int> (std::ceil (right))); ++x)
            {
                const juce::Point<float> to { static_cast<float> (x) + 0.5f - from.x, static_cast<float> (y) + 0.5f - from.y };
                const float place = to.x * along.x + to.y * along.y, aside = std::abs (to.x * along.y - to.y * along.x);
                if (aside >= furthest)
                    continue;
                // A piece shorter than a pixel lights its share of it.
                const float share = juce::jlimit (0.0f, 1.0f, place + 0.5f) - juce::jlimit (0.0f, 1.0f, place - length + 0.5f);
                const float cover = share * juce::jmin (most, furthest - aside);
                if (cover <= 0.0f)
                    continue;
                const float part = juce::jlimit (0.0f, 1.0f, place / length);
                const auto between = [part] (float p, float q) { return p + (q - p) * part; };
                const float strength = cover * between (a.ink.strength, b.ink.strength);
                auto& pixel = light[static_cast<std::size_t> (y * columns + x)];
                pixel.red += strength * between (a.ink.red, b.ink.red);
                pixel.green += strength * between (a.ink.green, b.ink.green);
                pixel.blue += strength * between (a.ink.blue, b.ink.blue);
                pixel.strength += strength;
            }
    }
}

void LightCanvas::draw (juce::Graphics& g)
{
    if (columns == 0 || rows == 0)
        return;
    if (image.getWidth() != columns || image.getHeight() != rows)
        image = juce::Image (juce::Image::ARGB, columns, rows, false, juce::SoftwareImageType());
    {
        const juce::Image::BitmapData pixels (image, juce::Image::BitmapData::writeOnly);
        for (int y = 0; y < rows; ++y)
        {
            const auto* from = light.data() + y * columns;
            auto* to = reinterpret_cast<juce::PixelARGB*> (pixels.getLinePointer (y));
            for (int x = 0; x < columns; ++x)
            {
                const float alpha = juce::jmin (255.0f, 255.0f * from[x].strength);
                const auto byte = [alpha] (float v) { return static_cast<juce::uint8> (juce::jmin (alpha, v) + 0.5f); };
                to[x].setARGB (static_cast<juce::uint8> (alpha + 0.5f), byte (from[x].red), byte (from[x].green), byte (from[x].blue));
            }
        }
    }
    g.setOpacity (1.0f);
    g.drawImageTransformed (image, juce::AffineTransform::scale (1.0f / scale));
}

LfoDisplay::LfoDisplay()
{
    setTitle ("LFO");
    setComponentID ("lfoDisplay");
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void LfoDisplay::mouseDown (const juce::MouseEvent& e)
{
    if (! e.mods.isPopupMenu())
        juce::NullCheckedInvocation::invoke (onClick);
}

void LfoDisplay::advance (const LfoParams& now, int number, double at, bool movesSomething, float seconds)
{
    lfo = now;
    index = number;
    cycles = at;
    isUsed = movesSomething;
    time += seconds;
    repaint();
}

float LfoDisplay::value (double at) const { return lfoValue (lfo, static_cast<std::size_t> (index), at); }

// Thin strokes over each other and a faint wide one, like the threads of SPECTRAL. `power` is how much light there is
// at a place of the line, from 0 to 1.
template <typename Power>
void LfoDisplay::glow (const std::vector<juce::Point<float>>& points, Light own, Light halo, float strength, Power&& power)
{
    const auto stroke = [&] (float width, auto&& inkOf)
    {
        spots.clear();
        for (std::size_t i = 0; i < points.size(); ++i)
            spots.push_back ({ points[i], inkOf (power (static_cast<float> (i) / static_cast<float> (points.size() - 1))), width });
        canvas.line (spots);
    };
    stroke (14.0f, [&] (float v) { return ink (halo, 0.035f * v * v * strength); });
    stroke (6.0f, [&] (float v) { return ink (halo, 0.09f * v * v * strength); });
    stroke (2.4f, [&] (float v) { return ink (own, 0.3f * v * v * strength); });
    stroke (1.1f, [&] (float v) { return ink (mixed (own, hot, 0.45f * v * v), (0.55f + 0.35f * v) * strength); });
}

// The path itself, about 56 turns of it, which slowly turns around its upright axis. Height is still the value.
juce::Point<float> LfoDisplay::drawChaos (Light own, Light halo, float strength)
{
    constexpr int count = 2700;
    constexpr double step = 1.0 / 48.0;
    const auto turned = static_cast<float> (std::fmod (0.22 * time, juce::MathConstants<double>::twoPi));
    const float across = std::cos (turned), towards = std::sin (turned), turn = chaosTurn (lfo.wild);
    const float size = juce::jmin (0.58f * area.getWidth(), 1.9f * area.getHeight());
    struct Place { juce::Point<float> at; float depth; };
    const auto placeOf = [&] (double when)
    {
        const auto p = chaosPlace (lfo, static_cast<std::size_t> (index), when);
        const float x = p.depth * (1.0f - turn) + p.height * turn, z = p.side * (1.0f - turn) + (p.depth - 0.6f * p.side) * 1.4f * turn;
        const float depth = z * across - x * towards;
        return Place { { area.getCentreX() + 1.1f * size * (x * across + z * towards) / (1.25f - 0.3f * depth), middle - 1.18f * reach * lfo.depth * value (when) }, depth };
    };
    std::vector<Place> path;
    path.reserve (count + 1);
    path.push_back (placeOf (cycles));
    const double last = std::floor (cycles / step) * step;
    for (int i = 0; i < count; ++i)
        path.push_back (placeOf (last - i * step));

    const auto stroke = [&] (auto&& spotOf)
    {
        spots.clear();
        for (int i = 0; i <= count; ++i)
        {
            const auto& p = path[static_cast<std::size_t> (i)];
            const float age = static_cast<float> (i) / count, front = 0.55f + 0.45f * juce::jlimit (0.0f, 1.0f, 0.5f * (p.depth + 1.0f));
            const float shown = (0.2f * (1.0f - age) + 0.3f * std::exp (-22.0f * age)) * strength * front;
            spots.push_back (spotOf (p.at, age, front, shown));
        }
        canvas.line (spots);
    };
    stroke ([&] (juce::Point<float> at, float, float, float shown) { return LightCanvas::Spot { at, ink (halo, 0.2f * shown), 5.0f }; });
    stroke ([&] (juce::Point<float> at, float age, float front, float shown)
            { return LightCanvas::Spot { at, ink (mixed (own, halo, juce::jmin (1.0f, 5.0f * age)), 0.8f * shown), 0.7f + 1.1f * std::exp (-6.0f * age) * front }; });
    std::vector<juce::Point<float>> newest;
    for (int i = 0; i < 55; ++i)
        newest.push_back (path[static_cast<std::size_t> (i)].at);
    glow (newest, own, halo, 0.8f * strength, [] (float u) { return 0.7f * std::pow (1.0f - u, 1.5f); });
    return newest.front();
}

// Two cycles of a shape, or the last cycles of a living LFO and, paler, the next ones.
juce::Point<float> LfoDisplay::drawShape (juce::Graphics& g, Light own, Light halo, float strength)
{
    constexpr int pieces = 150;
    constexpr double living = 5.0;   // cycles shown
    const bool lives = isLiving (lfo.shape);
    const double turns = std::floor (cycles);
    const float now = lives ? 0.66f : static_cast<float> (0.5 * (cycles - turns) + (std::fmod (std::abs (turns), 2.0) > 0.5 ? 0.5 : 0.0));
    const auto valueAt = [&] (float place) { return value (lives ? cycles + (place - now) * living : 2.0 * juce::jmin (place, 0.99999f)); };
    const auto pointAt = [&] (float place) { return juce::Point<float> { area.getX() + place * area.getWidth(), middle - reach * lfo.depth * valueAt (place) }; };

    // The same movement a little earlier, again and again, further away.
    constexpr int echoes = 26;
    const auto clock = static_cast<float> (std::fmod (time, 20.0 * juce::MathConstants<double>::twoPi / 0.55));
    for (int r = echoes; r > 0; --r)
    {
        const auto order = static_cast<float> (r);
        const float far = order / echoes, height = middle - 0.3f * area.getHeight() * far, near = (1.0f - 0.35f * far) / (1.0f + 0.55f * far);
        const float earlier = lives ? -0.081f * order : 0.022f * order * std::sin (0.55f * clock + 0.16f * order);
        const auto shown = ink (mixed (own, halo, juce::jmin (1.0f, 1.5f * far)), 0.16f * std::pow (1.0f - far, 1.25f) * strength);
        spots.clear();
        for (int i = 0; i <= pieces / 2; ++i)
        {
            const float u = 2.0f * static_cast<float> (i) / pieces;
            const float v = value ((lives ? cycles + (u - now) * living : 2.0 * u) + earlier);
            spots.push_back ({ { area.getCentreX() + (u - 0.5f) * 1.02f * area.getWidth() * (1.0f - 0.16f * far), height - reach * lfo.depth * near * v }, shown, 1.1f });
        }
        canvas.line (spots);
    }

    std::vector<juce::Point<float>> seen, coming;
    for (int i = 0; i <= pieces; ++i)
    {
        const float u = static_cast<float> (i) / pieces;
        const auto p = pointAt (u);
        if (! lives || u <= now + 0.0001f)
            seen.push_back (p);
        if (lives && u >= now - 0.0001f)
            coming.push_back (p);
    }
    const float floor = middle + reach + 8.0f;
    juce::Path under;
    under.startNewSubPath (seen.front().withY (floor));
    for (const auto p : seen)
        under.lineTo (p);
    under.lineTo (seen.back().withY (floor));
    under.closeSubPath();
    juce::ColourGradient fill = lives ? juce::ColourGradient::horizontal (colourOf (halo, 0.0f), area.getX(), colourOf (halo, 0.0f), seen.back().x)
                                      : juce::ColourGradient::vertical (colourOf (own, 0.1f * strength), middle - reach, colourOf (halo, 0.0f), floor);
    if (lives)
        fill.addColour (0.45, colourOf (halo, 0.06f * strength));
    g.setGradientFill (fill);
    g.fillPath (under);

    glow (seen, own, halo, strength, [&] (float u)
    {
        const float behind = now - u * (lives ? now : 1.0f);
        return 0.12f + 0.88f * std::exp (-6.0f * (behind < 0.0f ? behind + 1.0f : behind));
    });
    spots.clear();
    for (const auto p : coming)
        spots.push_back ({ p, ink (own, 0.26f * strength), 1.8f });
    canvas.line (spots);

    // Where the LFO is now leaves a light behind it.
    spots.clear();
    constexpr int trail = 26;
    for (int i = 0; i <= trail && now - 0.007f * static_cast<float> (i) >= 0.0f; ++i)
    {
        const float age = static_cast<float> (i) / trail;
        spots.push_back ({ pointAt (now - 0.007f * static_cast<float> (i)), ink (mixed (hot, own, age), 0.4f * std::pow (1.0f - age, 1.5f) * strength), 2.6f * (1.0f - age) + 0.6f });
    }
    canvas.line (spots);
    return pointAt (now);
}

void LfoDisplay::paint (juce::Graphics& g)
{
    area = getLocalBounds().withTrimmedTop (overlap).toFloat();
    middle = area.getY() + 0.54f * area.getHeight();
    reach = 0.38f * area.getHeight();
    const Light own = index == 0 ? Light { 255.0f, 148.0f, 207.0f } : Light { 127.0f, 180.0f, 255.0f };
    const Light halo = index == 0 ? Light { 150.0f, 84.0f, 255.0f } : Light { 96.0f, 84.0f, 255.0f };
    const float strength = isUsed ? 1.0f : 0.6f;
    // Beyond 1.25 the light looks the same and costs much more.
    canvas.clear (getWidth(), getHeight(), juce::jlimit (0.5f, 1.25f, g.getInternalContext().getPhysicalPixelScaleFactor()));

    {
        const juce::Graphics::ScopedSaveState state (g);
        g.addTransform (juce::AffineTransform::scale (0.55f * area.getWidth(), 0.47f * area.getHeight()).translated (area.getCentreX(), middle));
        g.setGradientFill ({ colourOf (halo, 0.1f * strength), 0.0f, 0.0f, colourOf (halo, 0.0f), 1.0f, 0.0f, true });
        g.fillRect (-1.0f, -1.0f, 2.0f, 2.0f);
    }
    const float lines = strength * (isLiving (lfo.shape) ? 1.25f : 1.0f);   // a living LFO draws fewer lines
    const auto point = lfo.shape == LfoShape::chaos ? drawChaos (own, halo, lines) : drawShape (g, own, halo, lines);
    canvas.draw (g);

    constexpr float shine = 15.0f, core = 2.8f;
    juce::ColourGradient star { colourOf (hot, 0.75f * strength), point, colourOf (own, 0.0f), point.translated (shine, 0.0f), true };
    star.addColour (0.12, colourOf (own, 0.45f * strength));
    star.addColour (0.4, colourOf (own, 0.1f * strength));
    g.setGradientFill (star);
    g.fillEllipse (juce::Rectangle<float> { 2.0f * shine, 2.0f * shine }.withCentre (point));
    g.setColour (juce::Colours::white.withAlpha (strength));
    g.fillEllipse (juce::Rectangle<float> { 2.0f * core, 2.0f * core }.withCentre (point));
}

} // namespace nebula::ui
