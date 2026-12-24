#pragma once

#include "LfoLinks.h"

namespace nebula::ui
{

// Lines of light that add up where they cross.
class LightCanvas
{
public:
    struct Ink { float red = 0.0f, green = 0.0f, blue = 0.0f, strength = 0.0f; };   // 0 to 255, and 0 to 1
    struct Spot { juce::Point<float> at; Ink ink; float width = 1.0f; };

    void clear (int width, int height, float scale);
    void line (const std::vector<Spot>&);
    void draw (juce::Graphics&);

private:
    int columns = 0, rows = 0;
    float scale = 1.0f;
    std::vector<Ink> light;   // times its strength
    juce::Image image;
};

// The LFO as a thing made of light. The height of the bright line is the value that goes to the knobs, DEPTH included.
// The rest is its past, further away. A click opens the bank of shapes.
class LfoDisplay final : public juce::Component
{
public:
    LfoDisplay();
    void advance (const LfoParams&, int lfo, double cycles, bool movesSomething, float seconds);
    std::function<void()> onClick;

    bool hitTest (int, int y) override { return y >= overlap; }
    void mouseDown (const juce::MouseEvent&) override;
    void paint (juce::Graphics&) override;

    static constexpr int overlap = 24;   // the light may shine this far into the names above it

private:
    using Ink = LightCanvas::Ink;
    using Spots = std::vector<LightCanvas::Spot>;
    using Light = std::array<float, 3>;
    float value (double at) const;
    juce::Point<float> drawChaos (Light own, Light halo, float strength);
    juce::Point<float> drawShape (juce::Graphics&, Light own, Light halo, float strength);
    template <typename Power>
    void glow (const std::vector<juce::Point<float>>&, Light own, Light halo, float strength, Power&&);

    LfoParams lfo;
    int index = 0;
    double cycles = 0.0, time = 0.0;
    bool isUsed = false;
    juce::Rectangle<float> area;
    float middle = 0.0f, reach = 0.0f;   // where 0 is, and how far 1 is from it
    LightCanvas canvas;
    Spots spots;
};

} // namespace nebula::ui
