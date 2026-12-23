#pragma once

#include "../../dsp/fx/FxParams.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <vector>

namespace nebula::ui
{

// Every band of frequencies is a thread of light, with the highest at the top. The sound enters on the left and runs
// along the threads for 3.5 seconds.
class Filaments
{
public:
    // AURORA moves the threads out of their places and leaves faint curtains above them.
    struct Aurora { float width = 0.0f, rate = 0.0f; };

    // Call it about 30 times a second.
    void advance (const fx::Bands& levels, Aurora, float seconds);
    void draw (juce::Graphics&, juce::Rectangle<float> area, bool inColour);

    static constexpr float glowRoom = 14.0f;   // it shines this far around its area
    static float brightnessOf (float decibels);
    // Blue for the lows, violet, then pink for the highs, and nearly white where the sound is loud. From 0 to 255.
    static std::array<float, 3> colourOf (float height, float brightness);

private:
    static constexpr int numThreads = fx::numBands, numShown = 118, numStops = 56;
    static constexpr float secondsPerValue = 0.03f;
    struct Light { float red = 0.0f, green = 0.0f, blue = 0.0f, alpha = 0.0f; };

    static void add (Light& to, const Light& from, float amount);
    float levelAt (int thread, float valuesAgo) const;
    void drawThreads (float scale, bool inColour, float width, float height);
    void makeGlow (float scale);
    void addGlowTo (int row);

    // Between which two cells of the glow a pixel lies, and how near to the second.
    struct Between { int first, second; float part; };
    Between between (int pixel, int numCells) const;

    std::array<fx::Bands, numShown + 4> past {};   // brightness, newest at `newest`
    std::size_t newest = 0;
    float untilNext = secondsPerValue;
    float loudest = fx::silence;   // lately, in dB
    double time = 0.0, travelled = 0.0;
    Aurora aurora;
    int columns = 0, rows = 0;
    int cell = 1, across = 0, down = 0;   // of the glow: pixels in a cell, and cells
    std::vector<Light> lights, glow, blurred, curtains;
    std::vector<Between> places;
    juce::Image image;
};

} // namespace nebula::ui
