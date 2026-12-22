#pragma once

#include "Glass.h"
#include "Nebula.h"
#include "Theme.h"
#include "telemetry/VisualFeed.h"

#include <juce_opengl/juce_opengl.h>

namespace nebula::ui
{

enum class NebulaMode { full, light, off };   // projects store the index

// The nebula's place in the window. It has its own OpenGL area and thread, so if the graphics driver
// refuses, the controls and the sound are not affected and the area stays plain.
//
// In MAIN it is a strip. In ADV it grows behind the panels, which are its children, so the same nebula goes on.
class NebulaView final : public juce::Component, private juce::OpenGLRenderer, private juce::AsyncUpdater
{
public:
    explicit NebulaView (VisualFeed&);
    ~NebulaView() override;

    void setMode (NebulaMode);
    int framesPerSecond() const;   // over the last second or so, 0 while nothing is drawn
    bool isDrawing() const { return framesPerSecond() > 0; }
    void paint (juce::Graphics&) override;

    // Where it is in the window: the strip, and everything it covers behind the panels. Panels are in the window too.
    void setPlaces (juce::Rectangle<int> strip, juce::Rectangle<int> whole, const std::vector<juce::Rectangle<float>>& panels, float corner);
    void setBehindPanels (bool);
    bool isStrip() const { return getBounds() == strip; }
    void update();   // call often: it gives the room back to MAIN once it has closed
    void parentHierarchyChanged() override;

private:
    void newOpenGLContextCreated() override;
    void renderOpenGL() override;
    void openGLContextClosing() override;
    void handleAsyncUpdate() override;
    void applyBounds();

    juce::Rectangle<int> strip, whole;
    std::atomic<bool> behindPanels { false };
    std::atomic<float> openness { 0.0f };     // from 0 for the strip to 1
    juce::SpinLock layoutLock;
    Glass::Layout layout;                     // in the window's own units, from the upper left corner of the strip

    VisualFeed& feed;
    juce::OpenGLContext context;
    NebulaMode mode = NebulaMode::off;
    juce::String problem;
    std::atomic<visual::Quality> quality { visual::Quality::full };
    std::atomic<float> expectedSeconds { 1.0f / 60.0f };
    std::atomic<float> averageSeconds { 0.0f };

    // Used only on the OpenGL thread.
    visual::Nebula nebula;
    Glass glass;
    float opened = 0.0f;
    visual::Quality usedQuality = visual::Quality::full;
    bool ready = false;
    double lastTime = 0.0;
    float secondsWithoutSound = 0.0f;
    std::vector<float> audio;
    std::vector<GrainEvent> events;
    std::vector<visual::GrainStart> grains;
};

} // namespace nebula::ui
