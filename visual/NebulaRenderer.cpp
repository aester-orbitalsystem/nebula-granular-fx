#include "NebulaRenderer.h"
#include "NebulaShaders.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <numeric>
#include <utility>

namespace nebula::visual
{

namespace
{
constexpr float twoPi = 6.283f;
constexpr int noiseSize = 64;

constexpr float heartPull = 0.9f;      // how much a beat draws the gas in
constexpr float restingLight = 0.4f;   // how present the nebula is without sound, 0 to 1

// How much of the grains shows. 0 = the calm nebula. 0.3 was chosen by eye in the prototype.
constexpr float dose = 0.3f, waveDose = 1.2f * dose, glowDose = 0.9f * dose;

float fraction (float x) { return x - std::floor (x); }
float hash (float i) { return fraction (std::sin (i * 91.17f + 4.1f) * 43758.5453f); }
float smooth (float x) { x = std::clamp (x, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); }
float rounded (float x) { return std::floor (x + 0.5f); }

// Tiling gradient noise. cells = how many cells fit across the volume.
std::vector<float> noiseLayer (int cells, int offset, const std::array<int, 256>& order, const std::vector<std::array<float, 3>>& slopes)
{
    std::vector<float> out ((size_t) (noiseSize * noiseSize * noiseSize));
    const float cell = (float) noiseSize / (float) cells;
    std::array<float, noiseSize> fade {};
    for (int i = 0; i < noiseSize; ++i)
    {
        const float t = fraction ((float) i / cell);
        fade[(size_t) i] = t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f);
    }
    size_t at = 0;
    for (int z = 0; z < noiseSize; ++z)
        for (int y = 0; y < noiseSize; ++y)
            for (int x = 0; x < noiseSize; ++x)
            {
                const int cx = (int) ((float) x / cell), cy = (int) ((float) y / cell), cz = (int) ((float) z / cell);
                const float fx = (float) x / cell - (float) cx, fy = (float) y / cell - (float) cy, fz = (float) z / cell - (float) cz;
                float sum = 0.0f;
                for (int corner = 0; corner < 8; ++corner)
                {
                    const int a = corner & 1, b = (corner >> 1) & 1, c = corner >> 2;
                    const int first = order[(size_t) (((cx + a) % cells + offset) & 255)];
                    const int second = order[(size_t) ((first + (cy + b) % cells) & 255)];
                    const auto& slope = slopes[(size_t) order[(size_t) ((second + (cz + c) % cells) & 255)]];
                    const float weight = (a ? fade[(size_t) x] : 1.0f - fade[(size_t) x]) * (b ? fade[(size_t) y] : 1.0f - fade[(size_t) y])
                                       * (c ? fade[(size_t) z] : 1.0f - fade[(size_t) z]);
                    sum += weight * (slope[0] * (fx - (float) a) + slope[1] * (fy - (float) b) + slope[2] * (fz - (float) c));
                }
                out[at++] = sum * 1.5f;
            }
    return out;
}

// Red = soft cloud, green = ridged filaments, blue = dark lanes, alpha = slow flow.
// Made once per process and never changed, so reopening a window is quick.
const std::vector<std::uint8_t>& noisePixels()
{
    static const std::vector<std::uint8_t> made = []
    {
        std::int64_t state = 7;
        const auto next = [&state] { state = state * 16807 % 2147483647; return (double) state / 2147483647.0; };
        std::array<int, 256> order {};
        std::iota (order.begin(), order.end(), 0);
        for (int i = 255; i > 0; --i)
            std::swap (order[(size_t) i], order[(size_t) (next() * (i + 1))]);
        std::vector<std::array<float, 3>> slopes (256);
        for (auto& slope : slopes)
        {
            const double z = next() * 2.0 - 1.0, angle = next() * 6.2832, flat = std::sqrt (1.0 - z * z);
            slope = { (float) (flat * std::cos (angle)), (float) (flat * std::sin (angle)), (float) z };
        }

        const auto a = noiseLayer (4, 0, order, slopes), b = noiseLayer (8, 31, order, slopes), c = noiseLayer (16, 77, order, slopes),
                   d = noiseLayer (4, 120, order, slopes), e = noiseLayer (8, 200, order, slopes);
        std::vector<std::uint8_t> pixels (a.size() * 4);
        const auto toByte = [] (float v) { return (std::uint8_t) std::clamp (rounded (v * 255.0f), 0.0f, 255.0f); };
        for (size_t i = 0; i < a.size(); ++i)
        {
            pixels[4 * i] = toByte (0.5f + 0.55f * a[i] + 0.3f * b[i] + 0.16f * c[i]);
            pixels[4 * i + 1] = toByte ((1.0f - std::abs (d[i] + 0.25f * b[i]) * 1.9f) * 0.62f + (1.0f - std::abs (e[i] + 0.2f * c[i]) * 1.9f) * 0.38f);
            pixels[4 * i + 2] = toByte (0.5f + 0.6f * e[i] + 0.3f * c[i]);
            pixels[4 * i + 3] = toByte (0.5f + 0.6f * d[i] + 0.12f * e[i]);
        }
        return pixels;
    }();
    return made;
}
}

//==============================================================================
bool NebulaRenderer::create (GetFunction getFunction)
{
    destroy();
    problem.clear();
    if (const char* missing = gl.load (getFunction))
    {
        problem = std::string ("OpenGL 3.2 is not available, missing ") + missing;
        gl = {};
        return false;
    }
    bursts.reserve (maxBursts + 1);
    shocks.reserve (maxShocks * 2);
    fresh.reserve (1024);
    gl.GenVertexArrays (1, &vertexArray);
    gl.BindVertexArray (vertexArray);

    const std::array<const char*, passCount> sources { shaders::advect, shaders::carry, shaders::origin, shaders::lights, shaders::tide,
                                                       shaders::spread, shaders::hold, shaders::images, shaders::emit, shaders::wave,
                                                       shaders::force, shaders::curl, shaders::swirl, shaders::divergence,
                                                       shaders::solve, shaders::project, shaders::light, shaders::show,
                                                       shaders::hole, shaders::blast };
    for (int i = 0; i < passCount; ++i)
        if (! build ((Pass) i, sources[(size_t) i]))
        {
            const auto reason = problem;
            destroy();
            problem = reason;
            return false;
        }
    createNoise();

    Field probe;
    const bool works = makeField (probe, 16, 16);
    dropField (probe);
    if (! works)
    {
        destroy();
        problem = "This graphics driver cannot draw into RGBA16F textures";
    }
    return works;
}

void NebulaRenderer::destroy()
{
    if (gl.DeleteProgram == nullptr)
        return;
    for (auto* field : { &velocity, &pressure, &scratch, &matter, &origins, &waves, &picture, &marks, &halo, &soft, &imprints, &unbent, &bent })
        dropField (*field);
    for (auto& program : programs)
    {
        if (program.id != 0)
            gl.DeleteProgram (program.id);
        program = {};
    }
    if (noise != 0)
        gl.DeleteTextures (1, &noise);
    if (vertexArray != 0)
        gl.DeleteVertexArrays (1, &vertexArray);
    noise = vertexArray = 0;
    viewWidth = viewHeight = 0;
    signs = {};
    signature = {};
    surprises = {};
    nova.reset();
    comet.reset();
    guests = {};
    opening = true;
    withOrbit = false;
}

bool NebulaRenderer::build (Pass pass, const char* source)
{
    const auto compile = [this] (unsigned type, std::initializer_list<const char*> parts)
    {
        const unsigned shader = gl.CreateShader (type);
        gl.ShaderSource (shader, (int) parts.size(), parts.begin(), nullptr);
        gl.CompileShader (shader);
        int ok = 0;
        gl.GetShaderiv (shader, NEBULA_GL_COMPILE_STATUS, &ok);
        if (! ok)
        {
            std::array<char, 1024> log {};
            gl.GetShaderInfoLog (shader, (int) log.size() - 1, nullptr, log.data());
            problem += log.data();
        }
        return shader;
    };

    const unsigned vertex = compile (NEBULA_GL_VERTEX_SHADER, { shaders::vertex });
    const unsigned fragment = compile (NEBULA_GL_FRAGMENT_SHADER, { shaders::common, source });
    const unsigned id = programs[pass].id = gl.CreateProgram();
    gl.AttachShader (id, vertex);
    gl.AttachShader (id, fragment);
    gl.LinkProgram (id);
    gl.DeleteShader (vertex);
    gl.DeleteShader (fragment);

    int ok = 0;
    gl.GetProgramiv (id, NEBULA_GL_LINK_STATUS, &ok);
    if (! ok && problem.empty())
        problem = "A shader did not link";
    return ok != 0;
}

void NebulaRenderer::createNoise()
{
    gl.GenTextures (1, &noise);
    gl.ActiveTexture (NEBULA_GL_TEXTURE0);
    gl.BindTexture (NEBULA_GL_TEXTURE_3D, noise);
    gl.PixelStorei (NEBULA_GL_UNPACK_ALIGNMENT, 1);
    gl.TexImage3D (NEBULA_GL_TEXTURE_3D, 0, NEBULA_GL_RGBA8, noiseSize, noiseSize, noiseSize, 0, NEBULA_GL_RGBA, NEBULA_GL_UNSIGNED_BYTE, noisePixels().data());
    gl.TexParameteri (NEBULA_GL_TEXTURE_3D, NEBULA_GL_TEXTURE_MIN_FILTER, NEBULA_GL_LINEAR);
    gl.TexParameteri (NEBULA_GL_TEXTURE_3D, NEBULA_GL_TEXTURE_MAG_FILTER, NEBULA_GL_LINEAR);
    for (const auto wrap : { NEBULA_GL_TEXTURE_WRAP_S, NEBULA_GL_TEXTURE_WRAP_T, NEBULA_GL_TEXTURE_WRAP_R })
        gl.TexParameteri (NEBULA_GL_TEXTURE_3D, wrap, NEBULA_GL_REPEAT);
}

//==============================================================================
bool NebulaRenderer::makeField (Field& field, int width, int height, float alpha)
{
    dropField (field);
    field.width = std::max (1, width);
    field.height = std::max (1, height);
    gl.GenTextures (2, field.texture);
    gl.GenFramebuffers (2, field.framebuffer);
    bool complete = true;
    for (int i = 0; i < 2; ++i)
    {
        gl.BindTexture (NEBULA_GL_TEXTURE_2D, field.texture[i]);
        gl.TexImage2D (NEBULA_GL_TEXTURE_2D, 0, NEBULA_GL_RGBA16F, field.width, field.height, 0, NEBULA_GL_RGBA, NEBULA_GL_HALF_FLOAT, nullptr);
        gl.TexParameteri (NEBULA_GL_TEXTURE_2D, NEBULA_GL_TEXTURE_MIN_FILTER, NEBULA_GL_LINEAR);
        gl.TexParameteri (NEBULA_GL_TEXTURE_2D, NEBULA_GL_TEXTURE_MAG_FILTER, NEBULA_GL_LINEAR);
        gl.TexParameteri (NEBULA_GL_TEXTURE_2D, NEBULA_GL_TEXTURE_WRAP_S, NEBULA_GL_CLAMP_TO_EDGE);
        gl.TexParameteri (NEBULA_GL_TEXTURE_2D, NEBULA_GL_TEXTURE_WRAP_T, NEBULA_GL_CLAMP_TO_EDGE);
        gl.BindFramebuffer (NEBULA_GL_FRAMEBUFFER, field.framebuffer[i]);
        gl.FramebufferTexture2D (NEBULA_GL_FRAMEBUFFER, NEBULA_GL_COLOR_ATTACHMENT0, NEBULA_GL_TEXTURE_2D, field.texture[i], 0);
        complete = complete && gl.CheckFramebufferStatus (NEBULA_GL_FRAMEBUFFER) == NEBULA_GL_FRAMEBUFFER_COMPLETE;
        gl.ClearColor (0.0f, 0.0f, 0.0f, alpha);
        gl.Clear (NEBULA_GL_COLOR_BUFFER_BIT);
    }
    return complete;
}

void NebulaRenderer::dropField (Field& field)
{
    if (field.texture[0] != 0)
    {
        gl.DeleteTextures (2, field.texture);
        gl.DeleteFramebuffers (2, field.framebuffer);
    }
    field = {};
}

// Only the picture shrinks with quality. The flow keeps its shape, so the structures stay the same.
void NebulaRenderer::resize (int width, int height)
{
    if (width == viewWidth && height == viewHeight && ! pictureStale)
        return;
    viewWidth = width;
    viewHeight = height;
    pictureStale = false;
    aspect = (float) width / (float) height;
    const auto across = [this] (int rows) { return (int) rounded ((float) rows * aspect); };
    if (std::abs (velocity.width - across (80)) > 1)
    {
        makeField (velocity, across (80), 80);
        makeField (pressure, across (80), 80);
        makeField (scratch, across (80), 80);
        makeField (matter, across (200), 200);
        makeField (origins, across (100), 100);
        makeField (waves, across (110), 110);
        makeField (marks, across (90), 90, 0.0f);
        makeField (halo, across (60), 60, 0.0f);
        makeField (soft, across (60), 60, 0.0f);
        makeField (imprints, across (72) * 4, 144, 0.0f);
        signs.tiles = {};
    }
    const float share = 0.72f * std::array { 1.0f, 0.7f, 0.5f }[(size_t) quality];
    makeField (picture, (int) rounded ((float) width * share), (int) rounded ((float) height * share));
}

void NebulaRenderer::setQuality (int level)
{
    usualQuality = std::clamp (level, 0, 2);
    changeQuality (usualQuality);
}

void NebulaRenderer::changeQuality (int level)
{
    quality = level;
    pictureStale = true;
    framesSeen = 0;
    slowness = 1.0f;
}

void NebulaRenderer::watchSpeed (float seconds, float expected)
{
    if (seconds < 0.25f)
        slowness += (seconds / expected - slowness) * 0.04f;
    if (++framesSeen > 90 && slowness > 1.45f && quality < 2)
    {
        changeQuality (quality + 1);
        if (! nova)
            usualQuality = quality;
    }
}

//==============================================================================
// Asking the driver takes time, so each place is looked up only once.
int NebulaRenderer::uniform (const char* name)
{
    auto& program = programs[current];
    for (const auto& [known, place] : program.uniforms)
        if (known == name)
            return place;
    return program.uniforms.emplace_back (name, gl.GetUniformLocation (program.id, name)).second;
}

void NebulaRenderer::begin (Pass pass, std::initializer_list<Input> inputs)
{
    current = pass;
    gl.UseProgram (programs[pass].id);
    gl.Uniform1f (uniform ("A"), aspect);
    gl.Uniform1f (uniform ("dt"), step);
    gl.Uniform1f (uniform ("T"), time);
    gl.Uniform2f (uniform ("px"), 1.0f / (float) velocity.width, 1.0f / (float) velocity.height);
    int unit = 0;
    for (const auto& input : inputs)
    {
        gl.ActiveTexture (NEBULA_GL_TEXTURE0 + (unsigned) unit);
        gl.BindTexture (input.volume ? NEBULA_GL_TEXTURE_3D : NEBULA_GL_TEXTURE_2D, input.texture);
        gl.Uniform1i (uniform (input.name), unit++);
    }
}

// Draws into the field's spare half, which then becomes the current one.
void NebulaRenderer::end (Field& target)
{
    gl.BindFramebuffer (NEBULA_GL_FRAMEBUFFER, target.framebuffer[1]);
    gl.Viewport (0, 0, target.width, target.height);
    gl.DrawArrays (NEBULA_GL_TRIANGLES, 0, 3);
    std::swap (target.texture[0], target.texture[1]);
    std::swap (target.framebuffer[0], target.framebuffer[1]);
}

//==============================================================================
float NebulaRenderer::random()
{
    randomState ^= randomState << 13;
    randomState ^= randomState >> 17;
    randomState ^= randomState << 5;
    return (float) (randomState >> 8) / 16777216.0f;
}

int NebulaRenderer::pickBand (const Hearing& sound, float total)
{
    float left = random() * total;
    int band = 0;
    while (band < Hearing::bands - 1 && (left -= sound.energy[(size_t) band]) > 0.0f)
        ++band;
    return band;
}

int NebulaRenderer::pickFormation()
{
    float left = random();
    int formation = 0;
    while (formation < 5 && (left -= formations[(size_t) formation]) > 0.0f)
        ++formation;
    return formation;
}

// Where a formation places matter, after SIZE. With read from 0 (now) to 1 (the past), it gathers
// where the grains read; below 0 it does not. along runs along the structure and part picks a piece of it, both 0 to 1.
NebulaRenderer::Place NebulaRenderer::place (int formation, float along, float part, const std::array<float, 4>& s, float read, float size) const
{
    // SIZE breaks every structure into many short pieces or joins it into a few long ones.
    const float pieces = rounded (26.0f - 23.0f * size), filled = 0.30f + 0.70f * size, piece = std::floor (along * pieces);
    along = (piece + 0.5f + (fraction (along * pieces) - 0.5f) * filled) / pieces;
    auto spot = structure (formation, along, part, s, size);
    const float loose = (1.0f - size) * (1.0f - size), kind = (float) formation, strand = std::floor (part * 6.0f);
    spot.x += (hash (piece * 7.0f + kind * 31.0f + strand * 13.0f) - 0.5f) * 0.34f * loose;
    spot.y += (hash (piece * 11.0f + kind * 17.0f + strand * 5.0f) - 0.5f) * 0.26f * loose;

    // Each strand has its own length and its own limit, so their ends never line up into a straight edge.
    spot.x *= 0.86f + 0.14f * std::sin (part * 19.0f + s[2] * 5.0f);
    const float limit = 0.33f + 0.05f * std::sin (part * 13.0f + spot.x * 2.7f + s[1] * 4.0f);

    // The ends are squeezed gently into the view, and the form leans and lifts a little.
    constexpr float sway = -0.03f, centre = 0.488f;
    const float half = aspect * 0.45f, edge = spot.x / half;
    const float before = 0.5f + 0.5f * edge / std::pow (1.0f + edge * edge * edge * edge, 0.25f);
    const float after = before / ((1.0f / centre - 2.0f) * (1.0f - before) + 1.0f);
    const float lift = 0.13f * std::sin (after * 4.2f + sway * 5.0f + turn * 0.05f) * std::abs (sway) * 2.2f;
    spot.x = (2.0f * after - 1.0f) * half;
    spot.y = spot.y * (1.0f + 0.35f * sway * (after - 0.5f) * 2.0f) + lift;

    // One main mass, placed by the timbre, with thin irregular arms: never an even band.
    const auto form = shape (s);
    const float offset = spot.x / half - form.x, distance = std::abs (offset);
    const float x = form.x + std::copysign (std::pow (distance, 1.2f) * 1.02f, offset);
    const float tall = 0.34f + 0.80f * std::exp (-(distance * 1.45f) * (distance * 1.45f)) + 0.36f * std::sin (x * 5.1f + s[3] * 6.0f + 1.0f);
    // The place keeps the height that the form has there.
    const float to = (0.5f - read) * 1.8f, placed = read < 0.0f ? x : to + (x - to) * 0.24f;
    spot.x = placed * half;
    spot.y = limit * std::tanh ((spot.y * tall + form.y + form.slope * (placed - form.x) + 0.10f * std::sin ((x - form.x) * 4.3f + s[0] * 5.0f)) / limit);
    return spot;
}

// The centre of the main mass, x in half widths, and the lean of the whole form.
NebulaRenderer::Shape NebulaRenderer::shape (const std::array<float, 4>& s) const
{
    const float own = 0.52f * std::sin (s[0] * 1.6f + s[3] * 2.2f - 0.5f) + 0.16f * std::sin (turn * 0.06f + s[1] * 3.0f);
    return { std::clamp (own * 0.982f - 0.0186f, -0.62f, 0.72f), 0.10f * std::sin (s[0] * 3.0f + 1.1f),
             0.30f * std::sin (s[3] * 3.1f + s[0] * 2.0f + 0.9f) };
}

// The six structures at rest.
NebulaRenderer::Place NebulaRenderer::structure (int formation, float along, float part, const std::array<float, 4>& s, float size) const
{
    using std::cos, std::sin, std::floor, std::sqrt;
    const float t = turn, half = aspect * 0.36f, few = 2.1f - 1.55f * size, wide = 0.45f + size;

    switch (formation)
    {
        case 0:   // filaments: long strands at their own angles
        {
            const float count = std::max (3.0f, rounded ((5.5f + 1.5f * s[2]) * few)), i = floor (part * count);
            const float slope = 0.34f * sin (i * 2.4f + s[0] * 3.0f + t * 0.13f);
            const float x = (along - 0.5f) * half * (1.5f + 0.45f * hash (i)) + (hash (i + 5.0f) - 0.5f) * half * 0.7f;
            return { x, (i / (count - 1.0f) - 0.5f) * 0.42f + x * slope + 0.10f * sin (x * 2.6f + i * 1.7f + t * 0.31f + s[1] * 4.0f), 1.0f, slope };
        }
        case 1:   // cloud: overlapping masses
        {
            const float count = std::max (2.0f, rounded ((5.4f + 1.6f * s[1] + 1.4f * s[3] + 1.2f * s[0]) * few)), i = floor (part * count), angle = along * twoPi;
            const float r = wide * sqrt (fraction (part * count)) * (0.55f + 0.75f * hash (i + rounded (s[0] * 3.0f)));
            return { ((i + 0.5f) / count - 0.5f) * half * 1.75f + 0.25f * sin (i * 2.1f + s[1] * 5.0f + t * 0.17f) + r * cos (angle) * 0.38f,
                     0.15f * sin (i * 1.7f + s[0] * 4.0f + t * 0.23f) + r * sin (angle) * 0.20f, -sin (angle), cos (angle) * 0.6f };
        }
        case 2:   // vortex: two or three spiral arms
        {
            const float arms = s[1] > -0.55f ? 3.0f : 2.0f, r = 0.05f + 0.80f * along;
            const float angle = floor (part * arms) / arms * twoPi + r * (6.2f + 2.0f * s[0]) - t * 0.35f;
            return { eyeX + r * cos (angle) * 1.25f, eyeY + r * sin (angle) * 0.42f, -sin (angle) * 1.25f, cos (angle) * 0.42f };
        }
        case 3:   // clusters: separate knots of uneven size
        {
            const float count = std::max (3.0f, rounded ((7.0f + 3.0f * s[0]) * few)), i = floor (part * count), angle = along * twoPi;
            const float r = wide * (0.03f + 0.10f * hash (i + 3.0f)) * sqrt (hash (floor (along * 97.0f)));
            return { ((i + 0.5f) / count - 0.5f) * half * 1.9f + 0.16f * sin (i * 2.9f + s[2] * 5.0f + t * 0.2f) + r * cos (angle),
                     0.24f * sin (i * 2.3f + s[1] * 5.0f + t * 0.15f) + r * sin (angle), cos (angle), sin (angle) };
        }
        case 4:   // branches: two trunks that fork
        {
            const bool left = part < 0.5f;
            const float side = left ? -1.0f : 1.0f;
            float choice = fraction (part * 2.0f), x = eyeX * 0.8f - side * 0.05f, y = 0.06f * sin (t * 0.2f) + 0.1f * s[2];
            float angle = left ? 3.1416f + 0.5f * s[1] : 0.45f * s[0];
            float length = half * (left ? 0.34f + 0.1f * s[3] : 0.42f + 0.1f * s[2]), remaining = along * 4.0f;
            for (int fork = 0; fork < 4; ++fork)
            {
                const float reach = std::min (1.0f, remaining);
                x += cos (angle) * length * reach;
                y += sin (angle) * length * reach * 0.62f;
                remaining -= 1.0f;
                if (remaining <= 0.0f)
                    break;
                choice = fraction (choice * 2.0f + 0.001f);
                const float bend = 0.46f + 0.22f * hash ((float) fork * 3.0f + floor (choice * 2.0f) + (left ? 0.0f : 40.0f)) + 0.06f * sin (t * 0.3f + (float) fork);
                angle += (choice < 0.5f ? -1.0f : 1.0f) * bend * (fork % 2 ? 0.8f : 1.0f);
                length *= 0.80f;
            }
            return { x, y, cos (angle), sin (angle) * 0.62f };
        }
        default:  // waves: three layered sheets
        {
            const float x = (along - 0.5f) * half * 2.1f, sheet = 1.0f + floor (part * 3.0f), f = 2.0f + s[1], phase = x * f + t * 0.33f + sheet * 0.5f;
            return { x, (0.13f + 0.05f * s[0]) * sin (phase) + 0.05f * sin (x * 4.3f - t * 0.21f + s[2] * 5.0f) + (sheet - 2.0f) * 0.075f * sin (x * 1.3f + t * 0.1f),
                     1.0f, 0.13f * f * cos (phase) };
        }
    }
}

// Adds one drop of matter for a band. grow: its size, 0 to 1.
void NebulaRenderer::drop (const Hearing& sound, int band, float amount, float scatter, float pan, float grow, float read)
{
    if (drops >= maxDrops)
        return;
    const float b = (float) band, height = b / 47.0f;
    const float along = fraction (b * 0.61803f + 0.06f * std::sin (turn * 0.21f + b) + (random() - 0.5f) * (0.10f + 0.5f * scatter));
    const float part = fraction (hash (b) + turn * 0.013f + (random() - 0.5f) * (0.06f + 0.5f * scatter));
    const int formation = pickFormation();
    const auto spot = place (formation, along, part, sound.timbre, read, scale);
    const float length = std::max (1.0e-6f, std::hypot (spot.alongX, spot.alongY));
    const float low = std::max (0.0f, 1.0f - height * 2.6f), high = std::max (0.0f, (height - 0.52f) * 2.4f),
                mid = std::max (0.0f, 1.0f - std::abs (height - 0.42f) * 2.4f);
    const float spread = scatter * scatter;

    const float x = spot.x + pan * 0.30f + bell() * 0.24f * spread, y = spot.y + bell() * 0.20f * spread;
    const float thick = amount * (1.0f + 2.4f * (1.0f - scale) * (1.0f - scale));   // small drops cover less, so they are thicker
    addDrop ({ x, y, (0.020f + 0.060f * low + 0.020f * mid) * (0.36f + 2.2f * grow) * (formation == 3 ? 0.6f : 1.0f), 0.0f },
             { thick * (low + 0.15f), thick * (mid + 0.12f), thick * high * 1.2f, amount * heat * 0.9f },
             { spot.alongX / length, spot.alongY / length, 1.5f + 0.7f * (1.0f - low) * (1.0f - scatter), 0.030f * amount * (0.4f + 1.4f * sound.level) });
}

// colour: low, mid, high, heat. direction: along x and y, how long, how hard it pushes the gas.
void NebulaRenderer::addDrop (std::array<float, 4> spot, std::array<float, 4> colour, std::array<float, 4> direction)
{
    if (drops >= maxDrops)
        return;
    const auto at = (std::ptrdiff_t) drops++ * 4;
    std::copy (spot.begin(), spot.end(), places.begin() + at);
    std::copy (colour.begin(), colour.end(), colours.begin() + at);
    std::copy (direction.begin(), direction.end(), directions.begin() + at);
}

//==============================================================================
void NebulaRenderer::open (std::uint32_t newForm, bool orbitFirst)
{
    formNumber = newForm;
    withOrbit = orbitFirst;
    opening = true;
}

// Picks where the mass is, which formations shape it and which part of the noise it is cut from.
void NebulaRenderer::startForm()
{
    opening = false;
    randomState = (formNumber * 0x9e3779b9u) | 1u;
    for (int i = 0; i < 8; ++i)
        random();
    rest = {};
    nova.reset();
    comet.reset();
    hand = {};
    heart.reset();
    guests = {};
    otherPart = {};
    sky = surprises.sky ? 1.0f : 0.0f;
    learned = 12.0f;
    waiting = 0.0f;
    // Some places in the noise are nearly empty: look again until the form lies in a rich one.
    for (int attempt = 0; attempt < 24; ++attempt)
    {
        constexpr std::array usual { 0.5f, 1.6f, 0.3f, 0.1f, 0.6f, 0.7f };
        float sum = 0.0f;
        for (size_t i = 0; i < 6; ++i)
            sum += rest.formations[i] = usual[i] * (0.3f + random());
        for (float& f : rest.formations)
            f /= sum;
        for (float& t : rest.timbre)
            t = (random() * 2.0f - 1.0f) * 0.8f;
        turn = random() * 60.0f;
        for (size_t i = 0; i < 3; ++i)
            seed[i] = rest.timbre[i] * 1.3f;
        const auto centre = shape (rest.timbre);
        eyeX = centre.x * aspect * 0.45f;
        eyeY = centre.y;
        rest.rich = richness (rest.timbre, rest.formations, 0.5f, 0.55f);
        if (std::abs (std::log (rest.rich / 4.5f)) < 0.45f)
            break;
    }
    orbit.reset();
    if (withOrbit)
    {
        const float width = std::min (0.92f, aspect * 0.36f), side = std::max (0.0f, aspect * 0.5f - width - 0.12f);
        orbit = Orbit { std::clamp (shape (rest.timbre).x * aspect * 0.27f, -side, side), 0.0f, width, 0.25f, 0.20f, 1.0f, 0.0f, 0.0f };
        return;
    }
    // Already there: the gas is made at once, before the first picture.
    rest.age = 1.2f;
    Hearing silence;
    silence.timbre = rest.timbre;
    silence.formations = rest.formations;
    for (int i = 0; i < 70; ++i)
        live (silence, {}, settings, 0.034f);
}

// Without sound the nebula rests: a little gas keeps coming by itself, where the last sound left it.
// While sound plays, hearing is the sound itself, untouched.
void NebulaRenderer::settle (const Hearing& sound, float seconds)
{
    if (sound.level > 0.04f)
    {
        rest.quiet = 0.0f;
        lastFormations = sound.formations;
    }
    else if (const float before = std::exchange (rest.quiet, rest.quiet + seconds); before <= 1.0f && rest.quiet > 1.0f)
    {
        constexpr std::array calm { 0.12f, 0.46f, 0.06f, 0.04f, 0.14f, 0.18f };
        rest.timbre = sound.timbre;
        for (size_t i = 0; i < 6; ++i)
            rest.formations[i] = 0.45f * lastFormations[i] + 0.55f * calm[i];
    }
    const float to = rest.quiet > 1.0f ? 1.0f : 0.0f, share = 1.0f - std::exp (-seconds / (to > 0.0f ? 0.9f : 0.35f));
    rest.halfway += (to - rest.halfway) * share;
    rest.amount += (rest.halfway - rest.amount) * share;
    if (to <= 0.0f && rest.amount < 0.004f)
        rest.amount = rest.halfway = 0.0f;
    rest.age += seconds;
    rest.gasBefore = std::exchange (rest.gas, rest.amount * smooth ((rest.age - 0.5f) / 3.2f));

    hearing = sound;
    if (rest.amount <= 0.0f)
        return;
    const auto mix = [this] (float& value, float still) { value += (still - value) * rest.amount; };
    mix (hearing.centre, 0.42f);
    mix (hearing.sustain, 0.6f);
    for (size_t i = 0; i < 4; ++i)
    {
        const float n = (float) i;
        mix (hearing.timbre[i], rest.timbre[i] + 0.22f * std::sin (time * (0.031f + 0.011f * n) + n * 2.0f) - 0.22f * std::sin (n * 2.0f));
    }
    for (size_t i = 0; i < 6; ++i)
        mix (hearing.formations[i], rest.formations[i]);
}

void NebulaRenderer::live (const Hearing& sound, std::span<const GrainStart> grains, const Controls& controls, float seconds)
{
    settle (sound, seconds);
    fly (seconds);
    followHand (sound, seconds);
    welcome (seconds);
    collapse (hearing, controls, seconds);
    sky += ((surprises.sky ? 1.0f : 0.0f) - sky) * (1.0f - std::exp (-seconds / 0.4f));
    settings = controls;
    // Very short grains and a high TEXTURE draw many fine threads. Without sound they would be only strokes, so the resting gas stays softer.
    if (rest.amount > 0.0f)
    {
        settings.texture += rest.amount * (std::min (settings.texture, 0.35f) - settings.texture);
        settings.sizeMs *= std::pow (std::max (1.0f, 70.0f / settings.sizeMs), rest.amount);
    }
    advance (hearing, grains, settings, seconds);
}

// The noise as the light shader reads it for its large forms, in the middle slice: two times four channels.
std::array<float, 8> NebulaRenderer::largeNoise (float x, float y) const
{
    const auto& pixels = noisePixels();
    const auto read = [&] (const std::array<float, 9>& turned, float across, float up, float deep, float part)
    {
        std::array<float, 3> position {}, whole {};
        for (size_t i = 0; i < 3; ++i)
        {
            position[i] = (turned[i] * across + turned[i + 3] * up + turned[i + 6] * deep + seed[i] * part + part) * (float) noiseSize - 0.5f;
            whole[i] = std::floor (position[i]);
        }
        std::array<float, 4> out {};
        for (int corner = 0; corner < 8; ++corner)
        {
            float weight = 1.0f;
            size_t index = 0;
            for (int i = 2; i >= 0; --i)
            {
                const int next = (corner >> i) & 1;
                const float between = position[(size_t) i] - whole[(size_t) i];
                weight *= next ? between : 1.0f - between;
                index = index * (size_t) noiseSize + (size_t) (((int) whole[(size_t) i] + next) & (noiseSize - 1));
            }
            for (size_t channel = 0; channel < 4; ++channel)
                out[channel] += weight * (float) pixels[index * 4 + channel] / 255.0f;
        }
        return out;
    };
    // R4 and R3 in the shader.
    const auto a = read ({ -0.3741f, -0.2719f, -0.8866f, 0.1079f, -0.9623f, 0.2496f, -0.9211f, -0.0023f, 0.3894f }, x * 0.23f, y * 0.23f, time * 0.0030f, 0.31f);
    const auto b = read ({ 0.1740f, 0.6521f, -0.7379f, 0.6143f, 0.5138f, 0.5989f, 0.7696f, -0.5575f, -0.3112f }, x * 0.85f * 0.17f, y * 1.1f * 0.17f, time * 0.0022f, 0.43f);
    return { a[0], a[1], a[2], a[3], b[0], b[1], b[2], b[3] };
}

// How far from a place the light shader looks for its gas.
std::array<float, 2> NebulaRenderer::bend (float x, float y) const
{
    const auto n = largeNoise (x, y);
    const float reach = 0.30f + 0.20f * scale;
    return { (n[4] - 0.5f) * 0.95f + (n[0] - 0.5f) * reach + (n[1] - 0.5f) * 0.16f,
             (n[7] - 0.5f) * 0.50f + (n[3] - 0.5f) * reach + (n[2] - 0.5f) * 0.16f };
}

// How much light the noise lets through where a form would lie.
float NebulaRenderer::richness (const std::array<float, 4>& timbre, const std::array<float, 6>& weights, float size, float density) const
{
    constexpr int spots = 48;
    float sum = 0.0f;
    for (int i = 0; i < spots; ++i)
    {
        const float n = (float) i;
        float left = hash (n * 5.3f + 1.0f);
        int formation = 0;
        while (formation < 5 && (left -= weights[(size_t) formation]) > 0.0f)
            ++formation;
        const auto spot = place (formation, hash (n * 1.9f), hash (n * 3.7f + 2.0f), timbre, -1.0f, size);
        const auto noiseThere = largeNoise (spot.x, spot.y);
        sum += std::exp (6.0f * std::min (0.35f, (noiseThere[4] - 0.5f) * 1.5f + (noiseThere[2] - 0.5f) * 0.9f - 0.14f + 0.30f * density));
    }
    return sum / (float) spots;
}

// Just enough new gas to replace what fades, more while it is being born.
void NebulaRenderer::restingGas (float life, float seconds)
{
    const float density = std::log2 (std::clamp (settings.density, 0.5f, 64.0f) * 2.0f) / 7.0f;
    rest.rich += (richness (hearing.timbre, formations, scale, density) - rest.rich) * (1.0f - std::exp (-seconds / 1.5f));
    const float grow = 0.60f + 0.40f * std::min (1.0f, rest.age / 4.0f);
    const auto centre = shape (hearing.timbre);
    const float heartX = centre.x * aspect * 0.45f;
    const float amount = (nova ? nova->newGas : 1.0f) * restingLight * 1.85f * std::clamp (std::pow (4.5f / rest.rich, 0.7f), 0.6f, 2.4f)
                       * (std::max (0.0f, rest.gas - rest.gasBefore) + rest.gas * seconds / (life * 0.62f));
    for (int i = 0; i < 12 && drops < maxDrops; ++i)
    {
        drop (hearing, (int) (47.0f * std::pow (random(), 1.5f)), amount, 0.16f, 0.0f, 0.45f + 0.45f * scale);
        const auto at = (size_t) (drops - 1) * 4;
        places[at] = heartX + (places[at] - heartX) * grow;
        places[at + 1] = centre.y + (places[at + 1] - centre.y) * grow;
    }
}

// Sound ends the orbit at once: the line goes, the gas already there stays.
void NebulaRenderer::runOrbit (float seconds)
{
    constexpr float lap = 6.05f, duration = 1.75f;
    const auto headAt = [] (float age) { return smooth (age / duration) * lap; };
    const float from = headAt (rest.age - seconds), to = headAt (rest.age), c = std::cos (orbit->tilt), s = std::sin (orbit->tilt);
    const auto point = [&] (float angle)
    {
        const float x = -std::sin (angle) * orbit->width, y = -std::cos (angle) * orbit->height;
        return std::array { orbit->x + x * c - y * s, orbit->y + x * s + y * c };
    };
    orbit->on += ((rest.amount > 0.9f ? 1.0f : 0.0f) - orbit->on) * (1.0f - std::exp (-seconds / 0.08f));
    for (int i = 0; i < 10 && orbit->on > 0.5f && to > from; ++i)
    {
        const float angle = from + (to - from) * random(), amount = 0.17f * (to - from);
        const auto here = point (angle), next = point (angle + 0.05f);
        const auto moved = bend (here[0], here[1]);   // so that the picture finds the gas under the line
        const float dx = next[0] - here[0], dy = next[1] - here[1], length = std::hypot (dx, dy);
        const float x = here[0] + moved[0] + bell() * 0.060f, y = here[1] + moved[1] + bell() * 0.050f;
        addDrop ({ x, y, 0.030f + 0.045f * random(), 0.0f }, { amount * 0.55f, amount * 0.8f, amount * 0.2f, amount * 0.7f }, { dx / length, dy / length, 1.25f, 0.022f });
    }
    orbit->head = to;
    orbit->light = orbit->on * smooth (rest.age / 0.25f) * (1.0f - smooth ((rest.age - 1.55f) / 1.1f));
    if (rest.age > 3.0f || orbit->on < 0.02f)
        orbit.reset();
}

//==============================================================================
// The controls glide to where the knobs point, with a soft start and a soft landing. The sound itself is never slowed.
Controls NebulaRenderer::glide (const Controls& controls, float seconds)
{
    const std::array target { std::log (std::max (0.1f, controls.sizeMs)), std::log (std::clamp (controls.density, 0.5f, 64.0f)),
                              controls.texture, controls.mix, controls.pitchSemitones };
    if (! gliding)
        halfway = settled = target;
    gliding = true;
    const float share = 1.0f - std::exp (-seconds / 0.15f);
    for (size_t i = 0; i < target.size(); ++i)
    {
        halfway[i] += (target[i] - halfway[i]) * share;
        settled[i] += (halfway[i] - settled[i]) * share;
    }
    return { std::exp (settled[0]), std::exp (settled[1]), settled[2], settled[3], settled[4], controls.freeze, controls.stretch };
}

// How far back a grain starts, spaced like the POSITION knob: 0 = now, 1 = 4 s or more.
float NebulaRenderer::distance (const GrainStart& grain)
{
    return std::cbrt (std::clamp (grain.delaySeconds / 4.0f, 0.0f, 1.0f));
}

// POSITION is read from the grains themselves. Across the picture, the oldest sound is on the left and now is on the right.
void NebulaRenderer::follow (std::span<const GrainStart> grains, const Controls& controls, float seconds)
{
    const auto share = [&] (float duration) { return 1.0f - std::exp (-seconds / duration); };
    const float keepReading = std::exp (-seconds / std::clamp (controls.sizeMs / 1000.0f, 0.45f, 1.5f));
    for (float& r : reading)
        r *= keepReading;
    if (! grains.empty())
    {
        float sum = 0.0f;
        const float amount = (1.0f - keepReading) / (float) grains.size();
        for (const auto& grain : grains)
        {
            const float age = distance (grain), at = (0.95f - 0.90f * age) * (float) (columns - 1);
            sum += age;
            for (size_t i = 0; i < columns; ++i)
            {
                const float away = ((float) i - at) / 3.1f;
                reading[i] += std::exp (-away * away) * amount;
            }
        }
        wanted += (sum / (float) grains.size() - wanted) * share (0.12f);
    }

    // The noise changes in place as POSITION moves, and the form from before the move is remembered for a few seconds.
    halfwayBack += (wanted - halfwayBack) * share (0.28f);
    back += (halfwayBack - back) * share (0.28f);
    backBefore += (back - backBefore) * share (2.6f);

    const float most = std::max (0.02f, *std::max_element (reading.begin(), reading.end()));
    for (size_t i = 0; i < columns; ++i)
    {
        const float now = reading[i] / most;
        trace[i] += (now - trace[i]) * share (now > trace[i] ? 0.8f : 3.2f);
        zones[i * 2] = now;
        zones[i * 2 + 1] = std::max (0.0f, trace[i] - now);
    }
}

// Measures how hard the granulator works and lets the gas follow. Returns how much faster it flows, 0 to 1.
float NebulaRenderer::agitate (const Hearing& sound, std::span<const GrainStart> grains, const Controls& controls, float seconds)
{
    const auto share = [&] (float duration) { return 1.0f - std::exp (-seconds / duration); };
    const auto unit = [] (float v) { return std::clamp (v, 0.0f, 1.0f); };
    clock += seconds;
    grainRate += ((float) grains.size() / seconds - grainRate) * share (0.5f);
    for (auto grain : grains)
    {
        if (grain.seconds <= 0.0f)
            grain.seconds = controls.sizeMs / 1000.0f;
        const auto& before = anyGrain ? lastGrain : grain;
        const float part = std::min (0.2f, 1.0f / std::max (8.0f, grainRate * 0.4f));
        delayJumps += (std::min (1.2f, std::abs (grain.delaySeconds - before.delaySeconds)) - delayJumps) * part;
        panJumps += (std::abs (grain.pan - before.pan) - panJumps) * part;
        levelJumps += (std::abs (grain.level - before.level) - levelJumps) * part;
        lengthJumps += (std::abs (std::log2 (grain.seconds / before.seconds)) - lengthJumps) * part;
        lastGrain = grain;
        anyGrain = true;
    }

    // Each sign of effort takes a share of the calm that the others leave, so together they never exceed 1.
    const std::array efforts { 0.60f * std::pow (unit (delayJumps / 0.67f), 0.8f), 0.55f * unit (panJumps / 0.67f),
                               0.50f * unit ((levelJumps / 0.24f + lengthJumps / 0.67f) / 2.0f),
                               0.45f * unit (std::log2 (std::max (1.0f, grainRate) / 60.0f) / 4.0f), 0.65f * unit (controls.stretch / 0.9f) };
    float calm = 1.0f;
    for (const float effort : efforts)
        calm *= 1.0f - effort;
    drive += (1.0f - calm - drive) * share (0.25f);

    const float pushed = unit ((drive - 0.34f) / 0.46f);
    broken = pushed * pushed * (3.0f - 2.0f * pushed) * std::min (1.0f, dose * 2.0f);
    const float flowing = dose * drive * (0.35f + 0.65f * std::min (1.0f, sound.level * 1.4f)) * std::min (1.0f, controls.mix * 2.0f) * motion;
    constexpr std::array speeds { 0.006f, 0.034f, 0.090f, 0.15f };   // large forms hardly change, fine gas renews itself
    for (size_t i = 0; i < inner.size(); ++i)
        inner[i] += seconds * speeds[i] * flowing * 1.6f;
    makeWaves (sound, grains, controls, seconds);
    return flowing;
}

// A grain always presses the gas where its moment of sound lives, so a moment read again (STRETCH) beats at the same place.
// It presses with a soft rise and fall, like the window of the grain, so nothing pops.
void NebulaRenderer::makeWaves (const Hearing& sound, std::span<const GrainStart> grains, const Controls& controls, float seconds)
{
    const auto place01 = [] (double cell, double a, double b) { const double v = std::sin ((cell * a + b) * 91.17 + 4.1) * 43758.5453; return (float) (v - std::floor (v)); };
    const float wet = std::min (1.0f, controls.mix * 2.0f), most = std::max (2.0f, rounded (420.0f * seconds)), stride = std::max (1.0f, (float) grains.size() / most);
    const float wild = std::pow (std::max (0.0f, (drive - 0.12f) / 0.88f), 1.7f), alone = std::clamp ((2.5f - controls.density) / 2.0f, 0.0f, 1.0f);
    const float strength = (0.10f + 1.7f * wild + 1.6f * alone * (1.0f - wild)) * wet * std::pow (std::max (12.0f, grainRate) / 60.0f, -0.32f) * std::sqrt (stride);
    for (float i = 0.0f; i < (float) grains.size(); i += stride)
    {
        const auto& grain = grains[(size_t) i];
        const float length = grain.seconds > 0.0f ? grain.seconds : controls.sizeMs / 1000.0f;
        const float size = std::clamp (std::log (length / 0.005f) / std::log (400.0f), 0.0f, 1.0f);
        const double cell = std::floor ((clock - grain.delaySeconds) / 0.11);
        float left = place01 (cell, 5.3, 1.0);
        int formation = 0;
        while (formation < 5 && (left -= formations[(size_t) formation]) > 0.0f)
            ++formation;
        const auto spot = place (formation, place01 (cell, 1.9, 0.0), place01 (cell, 3.7, 2.0), sound.timbre, 0.05f + 0.90f * distance (grain), size);
        const float radius = 0.042f + 0.075f * size + 0.05f * alone;
        shocks.push_back ({ spot.x + grain.pan * 0.38f, spot.y + grain.pan * 0.06f, radius, strength * grain.level * std::pow (radius / 0.085f, 0.9f), 0.0f,
                            std::clamp (length * 0.6f, 0.07f, 0.18f) });
    }

    // A grain can start in silence, so its strength follows the sound heard over the last second.
    heard = std::max (sound.level, heard * std::exp (-seconds / 1.2f));
    const float loud = std::min (1.0f, heard * 1.5f) * motion;
    std::array<float, maxShocks * 4> pressed {};
    int count = 0;
    for (auto& shock : shocks)
    {
        const auto risen = [&] { const float t = std::min (1.0f, shock.age / shock.length); return t - std::sin (6.2832f * t) / 6.2832f; };
        const float before = risen();
        shock.age += seconds * motion;
        if (count >= maxShocks)
            continue;
        const auto at = (size_t) count++ * 4;
        pressed[at] = shock.x; pressed[at + 1] = shock.y; pressed[at + 2] = shock.radius;
        pressed[at + 3] = shock.strength * loud * (risen() - before);
    }
    std::erase_if (shocks, [] (const Shock& shock) { return shock.age >= shock.length; });
    if ((int) shocks.size() > maxShocks)
        shocks.erase (shocks.begin(), shocks.end() - maxShocks);

    // Short steps, so the wave never outruns the grid.
    constexpr float speed = 0.5f;
    const float rows = (float) waves.height;
    const int steps = std::max (1, (int) std::ceil (speed * seconds * rows / 0.68f));
    const float slice = seconds / (float) steps, fit = waveStep > 0.0f ? slice / waveStep : 1.0f;
    waveStep = slice;
    for (int i = 0; i < steps; ++i)
    {
        begin (wave, { { "F", waves.texture[0] }, { "N", noise, true } });
        gl.Uniform4fv (uniform ("S"), maxShocks, pressed.data());
        gl.Uniform1i (uniform ("n"), i == 0 ? count : 0);
        gl.Uniform2f (uniform ("px"), 1.0f / (float) waves.width, 1.0f / rows);
        gl.Uniform1f (uniform ("k"), speed * slice * rows * speed * slice * rows);
        gl.Uniform1f (uniform ("hold"), std::exp (-slice / 0.75f));
        gl.Uniform1f (uniform ("fit"), i == 0 ? fit : 1.0f);
        end (waves);
    }
}

void NebulaRenderer::advance (const Hearing& sound, std::span<const GrainStart> grains, const Controls& controls, float seconds)
{
    // FREEZE nearly stops the matter's clock, so the form holds but never becomes a still picture.
    // At rest there is no sound to hold, so it moves as usual.
    unfrozen += ((controls.freeze ? 0.12f : 1.0f) - unfrozen) * (1.0f - std::exp (-seconds * 3.0f));
    motion = unfrozen + (1.0f - unfrozen) * rest.amount;
    step = seconds;
    time += seconds * motion;
    turn += seconds * motion * (0.3f + 1.6f * sound.level);
    const auto form = shape (sound.timbre);
    eyeX = form.x * aspect * 0.45f + 0.06f * std::sin (turn * 0.1f);
    eyeY = form.y + 0.04f * std::sin (turn * 0.14f);

    // The strongest formation leads clearly.
    float sum = 0.0f;
    for (size_t i = 0; i < 6; ++i)
        sum += formations[i] = std::pow (sound.formations[i], 2.6f);
    for (float& f : formations)
        f /= sum;

    // The noise is placed by timbre: quickly for a new sound, then very slowly.
    learned = std::min (20.0f, learned + seconds * sound.level);
    for (size_t i = 0; i < 3; ++i)
        seed[i] += (sound.timbre[i] * 1.3f + otherPart[i] - seed[i]) * (1.0f - std::exp (-seconds / (1.0f + learned)));

    // SIZE as a scale of formations, 5 ms to 2 s. It never moves the view.
    scale = std::clamp (std::log (std::max (5.0f, controls.sizeMs) / 5.0f) / std::log (400.0f), 0.0f, 1.0f);
    follow (grains, controls, seconds);
    // The images of AFTERIMAGE keep what was there: their grains bring no new gas.
    fresh.clear();
    std::copy_if (grains.begin(), grains.end(), std::back_inserter (fresh), [] (const GrainStart& grain) { return ! grain.isImage; });
    grains = fresh;
    const float flowing = agitate (sound, grains, controls, seconds) * (1.0f - rest.amount);
    broken *= 1.0f - 0.7f * rest.amount;
    showSignature (sound, controls, seconds);
    const float newGas = nova ? nova->newGas : 1.0f;
    const float total = std::accumulate (sound.energy.begin(), sound.energy.end(), 0.0f);
    drops = 0;

    heat *= std::exp (-seconds * 5.0f);
    for (const auto& attack : sound.attacks)
    {
        constexpr std::array radius { 0.15f, 0.10f, 0.065f }, speed { 5.5f, 6.5f, 8.0f };
        heat = std::min (1.0f, heat + attack.power * 0.8f);
        const auto spot = place (pickFormation(), fraction (attack.band * 0.61803f + bell() * 0.16f), fraction (hash (rounded (attack.band)) + bell() * 0.22f), sound.timbre,
                                 random() < 0.4f * std::min (1.0f, controls.mix * 2.0f) ? back : -1.0f, scale);
        bursts.push_back ({ spot.x, spot.y, radius[(size_t) attack.third], attack.power * speed[(size_t) attack.third], 0.0f });
        if ((int) bursts.size() > maxBursts)
            bursts.erase (bursts.begin());
        for (int i = 0; i < 8 && motion > 0.5f && newGas > 0.4f && drops < maxDrops; ++i)
        {
            drop (sound, std::clamp ((int) rounded (attack.band + bell() * 5.0f), 0, 47), 0.55f * attack.power, 0.25f, 0.0f, scale);
            const auto at = (size_t) (drops - 1) * 4;
            places[at] = spot.x + bell() * 0.11f;
            places[at + 1] = spot.y + bell() * 0.08f;
            places[at + 2] *= 0.5f + 0.5f * random();
        }
    }

    const float life = (2.6f + 2.6f * scale + 1.6f * sound.sustain) * (1.0f + 0.8f * rest.amount * std::min (1.0f, rest.age / 9.0f));
    if (rest.gas > 0.002f)
        restingGas (life, seconds);
    if (orbit)
        runOrbit (seconds);
    stir (seconds);

    // The amount follows the sound, so many short grains give fine structure rather than more light.
    if (total > 0.02f)
    {
        const float flow = newGas * 1.05f * std::min (1.1f, std::sqrt (total / 14.0f)) * seconds * 60.0f * motion * sound.loudness;
        if (const int count = (int) grains.size(); count > 0)
        {
            const int many = std::min (26, count < 3 ? count * 3 : count);
            const float amount = 0.15f * flow * controls.mix * std::clamp (14.0f / (float) many, 1.0f, 2.6f) * (count < 3 ? 0.5f : 1.0f);
            for (int i = 0; i < many; ++i)
            {
                const auto& grain = grains[(size_t) (i * count / many)];
                drop (sound, pickBand (sound, total), amount, controls.texture, grain.pan, scale, random() < 0.36f ? 0.05f + 0.90f * distance (grain) : -1.0f);
                leaveAtLamp();
            }
        }
        for (int i = 0; i < 10; ++i)
            drop (sound, pickBand (sound, total), 0.18f * flow * (1.0f - controls.mix), 0.06f, 0.0f, scale * 0.6f);
    }

    std::erase_if (bursts, [&] (Burst& burst) { return (burst.age += seconds * std::max (0.3f, motion)) >= 0.5f; });
    std::array<float, maxBursts * 4> pushes {};
    for (size_t i = 0; i < maxBursts; ++i)
        pushes[i * 4 + 2] = 1.0f;
    for (size_t i = 0; i < bursts.size(); ++i)
    {
        const auto& burst = bursts[i];
        pushes[i * 4] = burst.x; pushes[i * 4 + 1] = burst.y; pushes[i * 4 + 2] = burst.radius;
        pushes[i * 4 + 3] = burst.speed * newGas * motion * std::exp (-burst.age * 13.0f);
    }
    breath += (std::clamp (sound.lowChange * 7.0f, -0.5f, 0.9f) - breath) * (1.0f - std::exp (-seconds * 9.0f));

    const auto keep = [&] (float lasting) { return std::exp (-seconds * motion / lasting); };
    const auto setDrops = [&]
    {
        gl.Uniform4fv (uniform ("S"), maxDrops, places.data());
        gl.Uniform4fv (uniform ("D"), maxDrops, directions.data());
        gl.Uniform1i (uniform ("n"), drops);
    };
    const auto setPushes = [&]
    {
        gl.Uniform4fv (uniform ("B"), maxBursts, pushes.data());
        gl.Uniform1f (uniform ("breathe"), breath * motion);
    };
    std::array<float, 4> fall = nova ? nova->fall : std::array<float, 4> {};
    if (heart && ! nova)
        fall = { heart->x, heart->y, heart->on * heartPull * heart->pull, 0.0f };
    else if (surprises.storm > 0.0f && (! nova || nova->burst > 3.0f))
        fall = { 0.3f * std::sin (0.9f * stormTime), 0.08f * std::sin (1.7f * stormTime), 0.35f * surprises.storm * std::sin (2.4f * stormTime), 1.1f * surprises.storm * std::sin (0.8f * stormTime) };
    const Input volume { "N", noise, true };

    begin (advect, { { "F", velocity.texture[0] }, { "V", velocity.texture[0] } });
    gl.Uniform4f (uniform ("keep"), 1.0f, 1.0f, 1.0f, 1.0f);
    end (velocity);

    begin (force, { { "V", velocity.texture[0] }, { "M", matter.texture[0] }, volume });
    setDrops();
    gl.Uniform4f (uniform ("K"), (0.25f + 0.75f * sound.level) * motion * (1.0f + 0.35f * flowing), 1.0f + 5.0f * sound.mid + 3.0f * controls.texture,
                 1.5f - 0.5f * formations[2] + (1.0f - motion) * 5.0f, 0.0f);
    gl.Uniform4f (uniform ("W"), 2.6f * formations[2] * (0.3f + sound.level) * motion, 0.0f, 0.0f, 0.0f);
    gl.Uniform2f (uniform ("eye"), eyeX, eyeY);
    gl.Uniform2f (uniform ("at"), sound.timbre[0] * 0.9f + turn * 0.02f, sound.timbre[1] * 0.9f);
    end (velocity);

    begin (curl, { { "V", velocity.texture[0] } });
    end (scratch);
    begin (swirl, { { "V", velocity.texture[0] }, { "Q", scratch.texture[0] } });
    gl.Uniform1f (uniform ("k"), (0.10f + 0.35f * sound.high + 0.25f * sound.mid) * motion * (1.0f - 0.55f * sound.sustain) * 0.12f);
    end (velocity);

    begin (divergence, { { "V", velocity.texture[0] }, { "M", matter.texture[0] }, volume });
    setPushes();
    end (scratch);
    // Sixteen are enough because each picture starts from the last pressure.
    for (int i = 0; i < 16; ++i)
    {
        begin (solve, { { "P", pressure.texture[0] }, { "Q", scratch.texture[0] } });
        end (pressure);
    }
    begin (project, { { "V", velocity.texture[0] }, { "P", pressure.texture[0] } });
    end (velocity);

    begin (carry, { { "F", matter.texture[0] }, { "V", velocity.texture[0] }, volume });
    setPushes();
    gl.Uniform4fv (uniform ("fall"), 1, fall.data());
    gl.Uniform4f (uniform ("keep"), keep (life * 1.15f), keep (life * 0.9f), keep (life * 0.62f), keep (0.55f));
    end (matter);
    if (drops > 0)
    {
        begin (emit, { { "F", matter.texture[0] } });
        setDrops();
        gl.Uniform4fv (uniform ("C"), maxDrops, colours.data());
        end (matter);
    }
    begin (origin, { { "F", origins.texture[0] }, { "V", velocity.texture[0] } });
    gl.Uniform4fv (uniform ("fall"), 1, fall.data());
    gl.Uniform1f (uniform ("relax"), keep (nova && nova->look[2] > 0.0f ? 0.5f : 1.7f));
    end (origins);
}

void NebulaRenderer::draw (const Hearing& sound, std::span<const GrainStart> grains, const Controls& knobs, const Signature& now,
                           const Surprises& asked, float seconds, float expectedSeconds, unsigned framebuffer, int width, int height)
{
    if (programs[show].id == 0 || width < 8 || height < 8)
        return;
    watchSpeed (seconds, expectedSeconds);
    gl.BindVertexArray (vertexArray);
    for (const auto feature : { NEBULA_GL_BLEND, NEBULA_GL_DEPTH_TEST, NEBULA_GL_SCISSOR_TEST, NEBULA_GL_CULL_FACE, NEBULA_GL_STENCIL_TEST })
        gl.Disable (feature);
    gl.ColorMask (NEBULA_GL_TRUE, NEBULA_GL_TRUE, NEBULA_GL_TRUE, NEBULA_GL_TRUE);
    const bool redraw = pictureStale || width != viewWidth || height != viewHeight;
    resize (width, height);
    surprises = asked;
    if (opening)
    {
        surprises.hold = false;
        settings = knobs;
        gliding = false;
        startForm();
    }
    // At rest everything moves slowly, so on a 60 per second screen every other picture shows the last one again.
    seconds += std::exchange (waiting, 0.0f);
    if (rest.amount > 0.98f && ! orbit && ! nova && ! comet && ! surprises.hold && ! isTouched() && sound.level <= 0.04f && seconds < 0.028f && ! redraw)
    {
        waiting = seconds;
        showPicture (framebuffer, width, height);
        return;
    }
    signature = now;
    live (sound, grains, glide (knobs, std::clamp (seconds, 0.001f, 0.25f)), std::clamp (seconds, 0.001f, 0.034f));

    begin (light, { { "M", matter.texture[0] }, { "O", origins.texture[0] }, { "U", waves.texture[0] },
                    { "SG", marks.texture[0] }, { "HA", halo.texture[0] }, { "N", noise, true } });
    gl.Uniform4f (uniform ("G"), signs.haloGain, signs.core, signs.tint, signs.trace > 0.01f ? 1.0f : 0.0f);
    const auto look = nova ? nova->look : std::array<float, 4> {};
    const auto shell = nova ? nova->shell : std::array<float, 3> {};
    gl.Uniform4fv (uniform ("nova"), 1, look.data());
    gl.Uniform3fv (uniform ("shell"), 1, shell.data());
    const float front = heart ? heart->sinceBeat : 0.0f;
    gl.Uniform4f (uniform ("pulse"), heart ? heart->x : hand.x, heart ? heart->y : hand.y,
                  heart ? heart->on * heart->pulse + hand.glow : hand.glow, heart ? 0.13f + 0.10f * heart->charge : 0.15f);
    gl.Uniform2f (uniform ("front"), 0.05f + 0.75f * front, heart ? heart->on * heart->power * smooth (front / 0.10f) * std::exp (-front / 0.32f) : 0.0f);
    gl.Uniform1f (uniform ("sky"), sky);
    gl.Uniform1f (uniform ("I2"), signs.dim);
    gl.Uniform1f (uniform ("old"), signs.showsImages ? 1.0f : 0.0f);
    gl.Uniform4f (uniform ("E"), waveDose * signs.waves, glowDose * signs.glow, broken, 0.0f);
    gl.Uniform4fv (uniform ("I"), 1, inner.data());
    gl.Uniform4f (uniform ("X"), std::log2 (std::clamp (settings.density, 0.5f, 64.0f) * 2.0f) / 7.0f, scale, std::min (1.0f, hearing.mid * 1.6f), settings.texture);
    gl.Uniform1f (uniform ("hue"), (hearing.centre - 0.42f) * 0.55f + settings.pitchSemitones / 12.0f * 0.3f);
    gl.Uniform4fv (uniform ("W"), 1, formations.data());
    const float moved = std::clamp ((std::abs (back - backBefore) - 0.02f) * 3.2f, 0.0f, 1.0f);
    gl.Uniform4f (uniform ("Z"), back - usualBack, backBefore - usualBack, moved, std::min (1.0f, settings.mix * 2.0f));
    gl.Uniform2fv (uniform ("R"), (int) columns, zones.data());
    gl.Uniform2fv (uniform ("Y"), 1, formations.data() + 4);
    gl.Uniform2f (uniform ("eye"), eyeX + leaning[0] * guests.leanX, eyeY + leaning[1] * guests.leanY);
    gl.Uniform4f (uniform ("heart"), guests.x, guests.y, heartNow(), 0.0f);
    gl.Uniform2f (uniform ("ring"), ringNow()[0], ringNow()[1]);
    gl.Uniform3fv (uniform ("seed"), 1, seed.data());
    end (picture);

    showPicture (framebuffer, width, height);
}

void NebulaRenderer::showPicture (unsigned framebuffer, int width, int height)
{
    const bool bends = nova && nova->hole;
    if (bends && (unbent.width != width || unbent.height != height))
        makeField (unbent, width, height);
    begin (show, { { "F", picture.texture[0] } });
    gl.Uniform1f (uniform ("gain"), 1.5f - 0.3f * rest.amount);
    gl.Uniform1f (uniform ("soft"), std::max (0.4f * broken, 0.8f * rest.amount));
    const auto line = orbit ? *orbit : nova ? nova->star : Orbit {};
    gl.Uniform4f (uniform ("G"), line.x, line.y, line.width, line.height);
    gl.Uniform4f (uniform ("H"), std::cos (line.tilt), std::sin (line.tilt), line.head, line.light);
    gl.Uniform4f (uniform ("star"), nova && ! orbit ? 1.0f : 0.0f, nova ? nova->starSize : 0.0f, 0.0f, 0.0f);
    const auto passing = comet.value_or (Comet {});
    gl.Uniform4fv (uniform ("way"), 1, passing.way.data());
    gl.Uniform4f (uniform ("go"), passing.age, passing.cross, passing.bend, comet ? passing.light : 0.0f);
    const auto far = cometNow();
    gl.Uniform4fv (uniform ("traveller"), 1, far.data());
    gl.Uniform1f (uniform ("sky"), sky);
    if (bends)
    {
        end (unbent);
        showHole (framebuffer, width, height);
    }
    else
    {
        gl.BindFramebuffer (NEBULA_GL_FRAMEBUFFER, framebuffer);
        gl.Viewport (0, 0, width, height);
        gl.DrawArrays (NEBULA_GL_TRIANGLES, 0, 3);
    }

    gl.UseProgram (0);
    gl.BindVertexArray (0);
    gl.ActiveTexture (NEBULA_GL_TEXTURE0);
}

} // namespace nebula::visual
