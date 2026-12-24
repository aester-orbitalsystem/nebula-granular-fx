#pragma once

#include "LfoLinks.h"
#include "SoftValue.h"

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
// The rest is its past, further away. A click opens the bank of shapes. Settings glide, a new shape grows out of the old
// one, and the point moves evenly although the engine only says where it is once per audio block.
class LfoDisplay final : public juce::Component
{
public:
    LfoDisplay();
    void advance (const LfoParams&, int lfo, double cycles, bool movesSomething, float seconds);
    std::function<void()> onClick;
    // What is drawn at a place from 0 (left) to 1, and where the LFO is.
    float shownAt (float place) const { return depth.now() * heightAt (0, place) + offsetAt (0, place); }
    double shownCycles() const { return cycles; }

    bool hitTest (int, int y) override { return y >= overlap; }
    void mouseDown (const juce::MouseEvent&) override;
    void paint (juce::Graphics&) override;

    static constexpr int overlap = 24;   // the light may shine this far into the names above it

private:
    using Ink = LightCanvas::Ink;
    using Spots = std::vector<LightCanvas::Spot>;
    using Light = std::array<float, 3>;
    struct Place { juce::Point<float> at; float depth; };
    static constexpr int pieces = 150, echoes = 26, turnsOfPath = 2700;
    static constexpr double living = 5.0;   // cycles shown of a living LFO

    void layOut();
    bool follow (double at, bool starts, float seconds);   // true when the LFO is somewhere else at once
    float naturalNow() const;
    float shownNow() const { return juce::jlimit (0.0f, 1.0f, naturalNow() + nowShift); }
    float value (double at) const;
    float heightAt (int row, float place) const;   // before DEPTH. Row 0 is the bright line, the others its echoes.
    float offsetAt (int row, float place) const;
    std::vector<float> heights() const;
    std::vector<Place> path() const;
    juce::Point<float> drawChaos (Light own, Light halo, float strength);
    juce::Point<float> drawShape (juce::Graphics&, Light own, Light halo, float strength);
    template <typename Power>
    void glow (const std::vector<juce::Point<float>>&, Light own, Light halo, float strength, Power&&);

    LfoParams lfo;   // as drawn
    int index = 0;
    double cycles = 0.0, time = 0.0, lastAt = 0.0, speed = 0.0;   // speed in cycles a second
    bool hasStarted = false;
    SoftValue depth, lean, smooth, wild, start, tint, used, lively, chaotic;
    float startAsked = 0.0f;   // in turns, never back from 1 to 0
    // What is left of the picture before the last jump. It fades out.
    std::vector<float> offsets;
    std::vector<juce::Point<float>> pathOffsets;
    float nowShift = 0.0f;
    juce::Rectangle<float> area;
    float middle = 0.0f, reach = 0.0f;   // where 0 is, and how far 1 is from it
    LightCanvas canvas;
    Spots spots;
};

} // namespace nebula::ui
