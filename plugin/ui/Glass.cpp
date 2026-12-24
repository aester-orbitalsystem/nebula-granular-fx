#include "Glass.h"

#include "Theme.h"

namespace nebula::ui
{

namespace
{
using namespace juce::gl;

// One triangle that covers everything.
const char* const vertexShader = R"(#version 150
void main() { vec2 p = vec2 (gl_VertexID == 1 ? 3. : -1., gl_VertexID == 2 ? 3. : -1.); gl_Position = vec4 (p, 0., 1.); }
)";

const char* const blurShader = R"(#version 150
uniform sampler2D source;
uniform vec2 size, direction;
out vec4 colour;
float noise (vec2 p) { return fract (sin (dot (p, vec2 (12.9898, 78.233))) * 43758.5453) * .98 - .49; }
void main()
{
    vec2 at = gl_FragCoord.xy / size;
    vec3 sum = vec3 (0.);
    float total = 0.;
    for (int i = -6; i <= 6; ++i)
    {
        float weight = exp (-float (i * i) / 14.);
        sum += weight * texture (source, at + float (i) * direction).rgb;
        total += weight;
    }
    // Eight bits are too few for dark gradients. Without the noise they would show as bands.
    colour = vec4 (sum / total + noise (gl_FragCoord.xy) / 255., 1.);
}
)";

const char* const showShader = R"(#version 150
uniform sampler2D source, soft;
uniform vec2 size;
uniform vec4 place;        // of the picture: left, bottom, width, height
uniform vec4 panels[12];   // centre and half size
uniform float shown[12];
uniform int count;
uniform vec4 cover;        // the same, for a panel over MAIN
uniform float corner, dark, coverOpen, light, grey;
uniform bool plain;        // nothing lies over the nebula
uniform vec3 background;
out vec4 colour;
float noise (vec2 p) { return fract (sin (dot (p, vec2 (12.9898, 78.233))) * 43758.5453) * .98 - .49; }
// The nebula while Nebula is bypassed, or comes back after PANIC. At light 1 and grey 0 nothing changes.
vec3 dimmed (vec3 c)
{
    return mix (background, mix (c, vec3 (dot (c, vec3 (.299, .587, .114))), grey), light);
}
float within (vec4 panel)
{
    vec2 d = abs (gl_FragCoord.xy - panel.xy) - panel.zw + corner;
    return clamp (.5 + corner - length (max (d, 0.)) - min (max (d.x, d.y), 0.), 0., 1.);
}
void main()
{
    vec2 p = gl_FragCoord.xy, at = (p - place.xy) / place.zw;
    bool inside = all (greaterThanEqual (at, vec2 (0.))) && all (lessThanEqual (at, vec2 (1.)));
    vec3 sharp = inside ? dimmed (texture (source, at).rgb) : background;
    if (plain)
    {
        colour = vec4 (sharp, 1.);
        return;
    }
    float glass = 0.;
    for (int i = 0; i < count; ++i)
        glass = max (glass, shown[i] * within (panels[i]));
    // The panels below the nebula catch its glow, turned over as in a mirror and fading downwards.
    float below = max (0., -at.y);
    vec3 frosted = mix (background, dimmed (texture (soft, vec2 (at.x, abs (at.y))).rgb), .6 * clamp (1. - below, 0., 1.) + .4 * float (inside));
    // Faint places are lifted a little, and no colour ever passes .34, so text stays readable whatever the nebula shows.
    float brightest = max (frosted.r, max (frosted.g, frosted.b));
    frosted *= .34 * (1. - exp (-4.6 * brightest)) / max (brightest, .001);
    vec3 seen = mix (mix (sharp, sharp * .62 + background * .38, dark), frosted, glass);
    seen = mix (seen, frosted, coverOpen * within (cover));
    colour = vec4 (seen + noise (p) / 255., 1.);
}
)";
}

std::unique_ptr<juce::OpenGLShaderProgram> Glass::build (const char* fragment)
{
    auto program = std::make_unique<juce::OpenGLShaderProgram> (*context);
    if (program->addVertexShader (vertexShader) && program->addFragmentShader (fragment) && program->link())
        return program;
    return nullptr;
}

bool Glass::create (juce::OpenGLContext& c)
{
    context = &c;
    blur = build (blurShader);
    show = build (showShader);
    glGenVertexArrays (1, &vertices);
    return blur != nullptr && show != nullptr;
}

void Glass::release()
{
    for (auto* buffer : { &picture, &across, &soft })
        buffer->release();
    blur.reset();
    show.reset();
    if (vertices != 0)
        glDeleteVertexArrays (1, &vertices);
    vertices = 0;
}

unsigned Glass::begin (int width, int height)
{
    const auto fit = [this] (juce::OpenGLFrameBuffer& buffer, int w, int h)
    {
        if (buffer.getWidth() == w && buffer.getHeight() == h)
            return true;
        if (! buffer.initialise (*context, w, h))
            return false;
        glBindTexture (GL_TEXTURE_2D, buffer.getTextureID());
        for (const auto wrap : { GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T })
            glTexParameteri (GL_TEXTURE_2D, wrap, GL_CLAMP_TO_EDGE);
        for (const auto filter : { GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER })
            glTexParameteri (GL_TEXTURE_2D, filter, GL_LINEAR);
        return true;
    };
    const int smallWidth = juce::jmax (1, width / 6), smallHeight = juce::jmax (1, height / 6);
    const bool ready = fit (picture, width, height) && fit (across, smallWidth, smallHeight) && fit (soft, smallWidth, smallHeight);
    return ready ? picture.getFrameBufferID() : 0;
}

void Glass::fill (juce::OpenGLShaderProgram& program, unsigned framebuffer, unsigned texture, int width, int height)
{
    glBindFramebuffer (GL_FRAMEBUFFER, framebuffer);
    glViewport (0, 0, width, height);
    glActiveTexture (GL_TEXTURE0);
    glBindTexture (GL_TEXTURE_2D, texture);
    program.setUniform ("source", 0);
    program.setUniform ("size", static_cast<float> (width), static_cast<float> (height));
    glDrawArrays (GL_TRIANGLES, 0, 3);
}

void Glass::finish (unsigned framebuffer, int width, int height, const Layout& layout)
{
    for (const auto feature : { GL_BLEND, GL_DEPTH_TEST, GL_SCISSOR_TEST, GL_CULL_FACE, GL_STENCIL_TEST })
        glDisable (feature);
    glBindVertexArray (vertices);
    const auto lastShown = layout.shown.begin() + layout.numPanels;
    const bool plain = layout.dark <= 0.0f && layout.coverOpen <= 0.0f && std::all_of (layout.shown.begin(), lastShown, [] (float s) { return s <= 0.0f; });
    if (! plain)
    {
        const int w = soft.getWidth(), h = soft.getHeight();
        blur->use();
        blur->setUniform ("direction", 1.0f / static_cast<float> (w), 0.0f);
        fill (*blur, across.getFrameBufferID(), picture.getTextureID(), w, h);
        blur->setUniform ("direction", 0.0f, 1.0f / static_cast<float> (h));
        fill (*blur, soft.getFrameBufferID(), across.getTextureID(), w, h);
    }

    const auto whole = juce::Rectangle { static_cast<float> (width), static_cast<float> (height) };
    const auto& place = layout.strip;
    const auto centreAndHalf = [&] (const juce::Rectangle<float>& panel) {
        return std::array { panel.getCentreX(), whole.getHeight() - panel.getCentreY(), 0.5f * panel.getWidth(), 0.5f * panel.getHeight() };
    };
    std::array<float, 4 * mostPanels> panels {};
    for (int i = 0; i < layout.numPanels; ++i)
    {
        const auto values = centreAndHalf (layout.panels[static_cast<std::size_t> (i)]);
        std::copy (values.begin(), values.end(), panels.begin() + 4 * i);
    }
    const auto cover = centreAndHalf (layout.cover);
    show->use();
    show->setUniform ("place", place.getX(), whole.getHeight() - place.getBottom(), place.getWidth(), place.getHeight());
    glUniform4fv (show->getUniformIDFromName ("panels"), mostPanels, panels.data());
    show->setUniform ("count", layout.numPanels);
    show->setUniform ("corner", layout.corner);
    glUniform1fv (show->getUniformIDFromName ("shown"), mostPanels, layout.shown.data());
    show->setUniform ("dark", layout.dark);
    show->setUniform ("light", layout.light);
    show->setUniform ("grey", layout.grey);
    show->setUniform ("plain", plain ? 1 : 0);
    show->setUniform ("cover", cover[0], cover[1], cover[2], cover[3]);
    show->setUniform ("coverOpen", layout.coverOpen);
    show->setUniform ("background", colour::background.getFloatRed(), colour::background.getFloatGreen(), colour::background.getFloatBlue());
    show->setUniform ("soft", 1);
    glActiveTexture (GL_TEXTURE1);
    glBindTexture (GL_TEXTURE_2D, soft.getTextureID());
    fill (*show, framebuffer, picture.getTextureID(), width, height);

    glActiveTexture (GL_TEXTURE1);
    glBindTexture (GL_TEXTURE_2D, 0);
    glActiveTexture (GL_TEXTURE0);
    glBindTexture (GL_TEXTURE_2D, 0);
    glUseProgram (0);
    glBindVertexArray (0);
}

} // namespace nebula::ui
