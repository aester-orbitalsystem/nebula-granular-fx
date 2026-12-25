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

    // In this component: where the nebula is, the panels of every view, and the one that opens over MAIN.
    void setPlaces (juce::Rectangle<int> strip, const std::vector<juce::Rectangle<float>>& panels, juce::Rectangle<float> cover, float corner);
    // How much of each panel is there, from 0 to 1, and how dark it is around them.
    void setGlass (const std::vector<float>& shown, float dark);
    void setCover (float amount);   // the same for the panel over MAIN
    void setLight (float amount, float greyness);   // 1 and 0 = the nebula as it is
    bool isDrawn() const { return context.isAttached() && problem.isEmpty(); }
    juce::String graphicsCard() const;   // empty until OpenGL has started
    int picturesShown() const { return pictures; }   // since the start, for the tests
    void parentHierarchyChanged() override;

    // The hidden moments, see visual/README.md.
    void setHeld (bool);
    void setSky (bool isOn) { sky = isOn; }
    void setHand (const visual::Surprises::Hand&);   // the mouse, where no control is
    // The same place for the mouse: from the middle of the nebula, up and right, in its heights.
    juce::Point<float> placeOf (juce::Point<float> inThis) const;
    void setStorm (float amount) { storm = amount; }
    bool isCalm() const { return calm; }     // the system asked for less motion when the mouse was last pressed
    void setFeed (VisualFeed&);   // the plugin that it shows
    void setVisitors (const visual::Visitors&);
    void sendStar() { starWanted = true; }   // takes one from NebulaOpening::stars if it passes
    visual::Stage stage() const;             // the usual one when no picture came for a while, so the controls always come back

private:
    void newOpenGLContextCreated() override;
    void renderOpenGL() override;
    void openGLContextClosing() override;
    void handleAsyncUpdate() override;
    visual::Signature signatureNow();
    void attach();

    juce::Rectangle<int> strip;   // in this component
    std::atomic<float> coverAmount { 0.0f }, light { 1.0f }, grey { 0.0f };
    juce::SpinLock layoutLock;
    Glass::Layout layout;                     // in this component's own units
    juce::CriticalSection cardLock;
    juce::String card;

    juce::CriticalSection feedLock;           // while the picture reads
    VisualFeed* feed;
    NebulaOpening& opening;
    juce::OpenGLContext context;
    NebulaMode mode = NebulaMode::off;
    juce::String problem;
    std::atomic<visual::Quality> quality { visual::Quality::full };
    std::atomic<float> expectedSeconds { 1.0f / 60.0f };
    std::atomic<float> averageSeconds { 0.0f };
    std::atomic<int> pictures { 0 };

    std::atomic<bool> held { false }, sky { false }, calm { false }, starWanted { false };
    std::atomic<float> storm { 0.0f };
    visual::Surprises::Hand hand;             // under layoutLock
    mutable juce::SpinLock stageLock;
    visual::Stage shownStage;
    double stageTime = 0.0;
    visual::Visitors visitors;   // under stageLock too

    // Used only on the OpenGL thread.
    visual::Nebula nebula;
    Glass glass;
    visual::Quality usedQuality = visual::Quality::full;
    std::atomic<bool> ready { false };
    double lastTime = 0.0;
    float secondsWithoutSound = 0.0f;
    std::vector<float> audio;
    std::vector<GrainEvent> events;
    VisualFeed::Peaks peaks {};
    std::vector<visual::GrainStart> grains;
};

} // namespace nebula::ui
