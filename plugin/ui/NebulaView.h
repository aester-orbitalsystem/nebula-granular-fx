#pragma once

#include "Nebula.h"
#include "Theme.h"
#include "telemetry/VisualFeed.h"

#include <juce_opengl/juce_opengl.h>

namespace nebula::ui
{

enum class NebulaMode { full, light, off };   // projects store the index

// The nebula's place in the window. It has its own OpenGL area and thread, so if the graphics driver
// refuses, the controls and the sound are not affected and the area stays plain.
class NebulaView final : public juce::Component, private juce::OpenGLRenderer, private juce::AsyncUpdater
{
public:
    explicit NebulaView (VisualFeed&);
    ~NebulaView() override;

    void setMode (NebulaMode);
    int framesPerSecond() const;   // over the last second or so, 0 while nothing is drawn
    void paint (juce::Graphics&) override;
    void parentHierarchyChanged() override;

private:
    void newOpenGLContextCreated() override;
    void renderOpenGL() override;
    void openGLContextClosing() override;
    void handleAsyncUpdate() override;

    VisualFeed& feed;
    juce::OpenGLContext context;
    NebulaMode mode = NebulaMode::off;
    juce::String problem;
    std::atomic<visual::Quality> quality { visual::Quality::full };
    std::atomic<float> expectedSeconds { 1.0f / 60.0f };
    std::atomic<float> averageSeconds { 0.0f };

    // Used only on the OpenGL thread.
    visual::Nebula nebula;
    visual::Quality usedQuality = visual::Quality::full;
    bool ready = false;
    double lastTime = 0.0;
    float secondsWithoutSound = 0.0f;
    std::vector<float> audio;
    std::vector<GrainEvent> events;
    std::vector<visual::GrainStart> grains;
};

} // namespace nebula::ui
