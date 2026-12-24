#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <span>
#include <vector>

namespace nebula::ui
{

// The matter of the pictures: thin threads and small lamps that add their light, over one blurred copy of themselves.
// Open it, add the light in design pixels, then draw it.
class Light
{
public:
    using Colour = std::array<float, 3>;       // from 0 to 255
    using Widths = std::array<float, 3>;       // of the lines that lie over each other in one thread
    static constexpr Widths usualWidths { 0.9f, 2.4f, 6.0f };
    static constexpr float room = 14.0f;       // it shines this far around its area
    static constexpr float glowStrength = 0.65f;

    // Colour and light can change along a thread.
    struct Point
    {
        juce::Point<float> at;
        Colour colour;
        std::array<float, 3> alpha;            // of each line
        float size = 1.0f;                     // times the widths of the lines
    };
    struct Pixel { float red = 0.0f, green = 0.0f, blue = 0.0f, alpha = 0.0f; };   // times 255, and already times its alpha

    // Blue for the lows, violet, then pink for the highs, and nearly white where the sound is loud.
    static Colour colourOf (float height, float brightness);
    // A point as most threads have it: its height gives the colour, and its level how much it shines.
    static Point point (juce::Point<float> at, float height, float level, float opacity);

    void open (const juce::Graphics&, float width, float height);
    void addThread (std::span<const Point>, const Widths& = usualWidths);   // in any direction, and it may cross itself
    template <typename PointAt>
    void addThread (int pieces, const Widths& widths, PointAt&& pointAt)   // pointAt gets a number from 0 to pieces
    {
        points.clear();
        for (int i = 0; i <= pieces; ++i)
            points.push_back (pointAt (i));
        addThread (points, widths);
    }
    void addLamp (juce::Point<float> centre, float radius, Colour, float strength);
    void draw (juce::Graphics&, juce::Rectangle<float> area, float opacity = 1.0f);   // with the glow

    // For a painter that writes the pixels itself.
    float scale() const { return pixelsPerUnit; }
    int columns() const { return width; }
    int rows() const { return height; }
    std::vector<Pixel>& pixels() { return lights; }
    static void add (Pixel& to, const Pixel& from, float amount);

    // The glow is made in small, where it is much quicker and looks the same: cells of a few pixels.
    void shrink();
    void blur();
    int cellSize() const { return cell; }
    int cellColumns() const { return across; }
    int cellRows() const { return down; }
    std::vector<Pixel>& cells() { return glow; }
    void show (juce::Graphics&, juce::Rectangle<float> area, bool withCells, float opacity = 1.0f);

private:
    // Between which two cells a pixel lies, and how near to the second.
    struct Between { int first, second; float part; };
    Between between (int pixel, int numCells) const;
    void addCellsTo (int row);

    struct Joint { juce::Point<float> at, across; };   // where two pieces of a thread meet, and the direction between them
    float pixelsPerUnit = 1.0f;
    int width = 0, height = 0;
    int cell = 1, across = 0, down = 0;
    std::vector<Pixel> lights, glow, blurred;
    std::vector<Between> places;
    std::vector<Joint> joints;
    std::vector<Point> points;
    juce::Image image;
};

} // namespace nebula::ui
