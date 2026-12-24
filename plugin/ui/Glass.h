#pragma once

#include <juce_opengl/juce_opengl.h>

namespace nebula::ui
{

// Puts the finished picture of the nebula on the screen. It stays where it is, and what lies under a
// panel is seen through frosted glass. In ADV the rest is a little darker. It knows nothing about how the nebula is drawn. Use it on the OpenGL thread only.
class Glass
{
public:
    static constexpr int mostPanels = 12;

    struct Layout
    {
        juce::Rectangle<float> strip;                         // the nebula's place
        std::array<juce::Rectangle<float>, mostPanels> panels {};
        std::array<float, mostPanels> shown {};               // how much of each panel, from 0 to 1
        int numPanels = 0;
        float corner = 0.0f;
        float light = 1.0f, grey = 0.0f;                      // of the nebula itself, for PANIC and BYPASS
        float dark = 0.0f;                                    // around the panels, 1 = as in ADV
        juce::Rectangle<float> cover;                         // a panel that opens over MAIN, where nothing else darkens
        float coverOpen = 0.0f;
    };

    // False when the graphics driver refuses.
    bool create (juce::OpenGLContext&);
    void release();

    // Draw the picture into the framebuffer returned, then call finish(). 0 means that there is none.
    unsigned begin (int width, int height);
    // Everything is in pixels, from the upper left corner.
    void finish (unsigned framebuffer, int width, int height, const Layout&);

private:
    std::unique_ptr<juce::OpenGLShaderProgram> build (const char* fragment);
    void fill (juce::OpenGLShaderProgram&, unsigned framebuffer, unsigned texture, int width, int height);

    juce::OpenGLContext* context = nullptr;
    std::unique_ptr<juce::OpenGLShaderProgram> blur, show;
    juce::OpenGLFrameBuffer picture, across, soft;
    unsigned vertices = 0;
};

} // namespace nebula::ui
