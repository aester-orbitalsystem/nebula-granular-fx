#pragma once

#include "NebulaRenderer.h"

namespace nebula::visual
{

// Everything one picture needs. The pointers only have to live during the call.
struct Input
{
    float seconds = 1.0f / 60.0f;           // since the last picture
    float expectedSeconds = 1.0f / 60.0f;   // between pictures at the rate the window asks for
    double sampleRate = 48000.0;
    const float* mono = nullptr;            // new samples of the plugin's output, any number
    int numSamples = 0;
    const GrainStart* grains = nullptr;     // started since the last picture, any number
    int numGrains = 0;
    Controls controls;
    Signature signature;
    Surprises surprises;
};

enum class Quality { full, light };

// The living nebula. One object per plugin window; objects share nothing that changes.
// Call everything on the thread that owns the OpenGL 3.2 Core context.
class Nebula
{
public:
    // False with a reason in error() if this computer cannot draw it. Never throws for a driver problem.
    bool create (GetFunction getFunction) { return renderer.create (getFunction); }
    const char* error() const { return renderer.error(); }

    // Call after create(), else the nebula is already there when the first picture comes.
    // form: any number, the same one gives the same nebula again. orbit: play the opening, a point of light on the ellipse of the logo.
    // It must play once per loading of the plugin, so the processor remembers it: see the README.
    void open (std::uint32_t form, bool orbit) { renderer.open (form, orbit); }
    // True once the opening has been on screen for a second, or when there is none.
    bool orbitSeen() const { return renderer.orbitSeen(); }

    // Frees the OpenGL objects while their context is current. The matter is lost, what was heard is kept.
    void release() { renderer.destroy(); }

    // Draws into the framebuffer, from its lower left corner. Changes the bound program, textures,
    // framebuffer, viewport and vertex array, and turns off blending, depth, stencil, scissor and culling.
    void render (const Input& input, unsigned framebuffer, int width, int height);

    // The hidden moments, see the README. Call these after render().
    // Sends a shooting star across the picture. False when it cannot pass now, during the opening or a supernova.
    bool shootingStar() { return renderer.shootingStar(); }
    // What the window has to do during a supernova.
    Stage stage() const { return renderer.stage(); }
    // Adds the light of a supernova to the whole window, width x height pixels. Without one it does nothing.
    void drawOverWindow (unsigned framebuffer, int width, int height, const View& nebula) { renderer.drawOverWindow (framebuffer, width, height, nebula); }

    // Full still lowers itself when the graphics card cannot keep up.
    void setQuality (Quality quality) { renderer.setQuality (quality == Quality::full ? 0 : 2); }

private:
    void take (const float* samples, int count);

    NebulaRenderer renderer;
    Listener listener;
    double preparedRate = 0.0;
    int divide = 1, inSum = 0, head = 0;
    float sum = 0.0f;
    std::array<float, Listener::blockSize> recent {}, ordered {};
};

} // namespace nebula::visual
