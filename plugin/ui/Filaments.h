#pragma once

#include "HeardBands.h"
#include "Light.h"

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

private:
    static constexpr int numThreads = fx::numBands, numShown = 118, numStops = 56;

    void drawThreads (bool inColour, float width, float height);
    void makeCurtains();

    HeardBands heard;
    double time = 0.0, travelled = 0.0;
    Aurora aurora;
    Light light;
    std::vector<Light::Pixel> curtains;   // in the cells of its glow
};

} // namespace nebula::ui
