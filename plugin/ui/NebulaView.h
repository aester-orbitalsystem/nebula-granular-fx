#pragma once

#include "Glass.h"
#include "Nebula.h"
#include "NebulaOpening.h"
#include "Theme.h"
#include "telemetry/VisualFeed.h"

#include <juce_opengl/juce_opengl.h>

namespace nebula::ui
{

enum class NebulaMode { full, light, off };   // projects store the index

// The nebula's place in the window. It has its own OpenGL area and thread, so if the graphics driver
// refuses, the controls and the sound are not affected and the area stays plain.
//
// It covers the window and draws the nebula at one fixed place. The header, MAIN's controls and ADV's panels are its children, painted over it.
class NebulaView final : public juce::Component, private juce::OpenGLRenderer, private juce::AsyncUpdater
{
public:
    NebulaView (VisualFeed&, NebulaOpening&);
    ~NebulaView() override;

    void setMode (NebulaMode);
    int framesPerSecond() const;   // over the last second or so, 0 while nothing is drawn
    void paint (juce::Graphics&) override;

    // In this component: where the nebula is, ADV's panels, and the one that opens over MAIN.
    void setPlaces (juce::Rectangle<int> strip, const std::vector<juce::Rectangle<float>>& panels, juce::Rectangle<float> cover, float corner);
    void setGlass (float amount);   // from 0, the nebula alone, to 1, seen behind ADV's panels
    void setCover (float amount);   // the same for the panel over MAIN
    bool isDrawn() const { return context.isAttached() && problem.isEmpty(); }
    juce::String graphicsCard() const;   // empty until OpenGL has started
    void parentHierarchyChanged() override;

    // The hidden moments, see visual/README.md.
    void setHeld (bool);
    void setSky (bool isOn) { sky = isOn; }
    void sendStar() { starWanted = true; }   // clears NebulaOpening::star if it passes
    visual::Stage stage() const;             // the usual one when no picture came for a while, so the controls always come back

private:
    void newOpenGLContextCreated() override;
    void renderOpenGL() override;
    void openGLContextClosing() override;
    void handleAsyncUpdate() override;
    visual::Signature signatureNow();

    juce::Rectangle<int> strip;   // in this component
    std::atomic<float> glassAmount { 0.0f }, coverAmount { 0.0f };
    juce::SpinLock layoutLock;
    Glass::Layout layout;                     // in this component's own units
    juce::CriticalSection cardLock;
    juce::String card;

    VisualFeed& feed;
    NebulaOpening& opening;
    juce::OpenGLContext context;
    NebulaMode mode = NebulaMode::off;
    juce::String problem;
    std::atomic<visual::Quality> quality { visual::Quality::full };
    std::atomic<float> expectedSeconds { 1.0f / 60.0f };
    std::atomic<float> averageSeconds { 0.0f };

    std::atomic<bool> held { false }, sky { false }, calm { false }, starWanted { false };
    mutable juce::SpinLock stageLock;
    visual::Stage shownStage;
    double stageTime = 0.0;

    // Used only on the OpenGL thread.
    visual::Nebula nebula;
    Glass glass;
    visual::Quality usedQuality = visual::Quality::full;
    bool ready = false;
    double lastTime = 0.0;
    float secondsWithoutSound = 0.0f;
    std::vector<float> audio;
    std::vector<GrainEvent> events;
    VisualFeed::Peaks peaks {};
    std::vector<visual::GrainStart> grains;
};

} // namespace nebula::ui
