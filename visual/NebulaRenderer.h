#pragma once

#include "Gl.h"
#include "Listener.h"

#include <array>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace nebula::visual
{

// One grain that the engine has started.
struct GrainStart
{
    float delaySeconds = 0.0f;   // how far back it reads
    float pan = 0.0f;            // -1 = left, 1 = right
    float seconds = 0.0f;        // how long it lasts, 0 = as long as SIZE
    float level = 1.0f;          // 1, or less for a quieter grain
};

// MAIN's values after modulation. With SYNC, give the lengths the notes have at the current tempo.
struct Controls
{
    float sizeMs = 120.0f;
    float density = 8.0f;          // overlapping grains
    float texture = 0.25f;         // 0 to 1
    float mix = 0.5f;              // 0 to 1
    float pitchSemitones = 0.0f;
    bool freeze = false;
    float stretch = 0.0f;          // 0 to 0.9
};

// Draws the matter. Used by Nebula; every call needs the same current OpenGL context.
class NebulaRenderer
{
public:
    // False if a shader does not compile or the needed texture format is missing. See error().
    bool create (GetFunction getFunction);
    void destroy();
    const char* error() const { return problem.c_str(); }

    // How the next picture begins. The same form number gives the same nebula again.
    // With orbit, a point of light runs along the ellipse of the ORBITAL SYSTEM mark and leaves the gas in its wake; without, the nebula is already there.
    void open (std::uint32_t form, bool orbit);
    bool orbitSeen() const { return ! opening && (! orbit.has_value() || rest.age > 1.0f); }

    // Advances the matter by the given time and draws it into the framebuffer, filling width x height pixels.
    // expectedSeconds is the time between pictures that the window asks for; quality drops if they come much slower.
    void draw (const Hearing& sound, std::span<const GrainStart> grains, const Controls& knobs,
               float seconds, float expectedSeconds, unsigned framebuffer, int width, int height);

    // 0 = full, 1 = reduced, 2 = lowest. draw() lowers it by itself when pictures come too slowly.
    void setQuality (int level);

private:
    struct Field { int width = 0, height = 0; unsigned texture[2] {}, framebuffer[2] {}; };
    struct Program
    {
        unsigned id = 0;
        std::vector<std::pair<std::string_view, int>> uniforms;   // the ones asked for so far
    };
    struct Burst { float x, y, radius, speed, age; };
    struct Shock { float x, y, radius, strength, age, length; };
    struct Place { float x, y, alongX, alongY; };
    struct Shape { float x, y, slope; };
    // Without sound: amount 1 = asleep, 0 = awake. gas = how much of the resting gas is there. rich = how much light the noise lets through.
    struct Rest
    {
        float amount = 1.0f, halfway = 1.0f, gas = 0.0f, gasBefore = 0.0f, age = 0.0f, quiet = 9.0f, rich = 4.5f;
        std::array<float, 4> timbre {};
        std::array<float, 6> formations {};
    };
    struct Orbit { float x, y, width, height, tilt, on, head, light; };
    struct Input { const char* name; unsigned texture; bool volume = false; };
    enum Pass { advect, carry, origin, emit, wave, force, curl, swirl, divergence, solve, project, light, show, passCount };

    bool build (Pass pass, const char* source);
    void createNoise();
    bool makeField (Field& field, int width, int height);
    void dropField (Field& field);
    void resize (int width, int height);
    void watchSpeed (float seconds, float expected);

    int uniform (const char* name);   // name is a literal
    void begin (Pass pass, std::initializer_list<Input> inputs);
    void end (Field& target);

    static float distance (const GrainStart& grain);
    void follow (std::span<const GrainStart> grains, const Controls& controls, float seconds);
    Controls glide (const Controls& knobs, float seconds);
    void startForm();
    void live (const Hearing& sound, std::span<const GrainStart> grains, const Controls& controls, float seconds);
    void settle (const Hearing& sound, float seconds);
    void restingGas (float life, float seconds);
    void runOrbit (float seconds);
    std::array<float, 8> largeNoise (float x, float y) const;
    std::array<float, 2> bend (float x, float y) const;
    float richness (const std::array<float, 4>& timbre, const std::array<float, 6>& weights, float size, float density) const;
    void showPicture (unsigned framebuffer, int width, int height);
    void advance (const Hearing& sound, std::span<const GrainStart> grains, const Controls& controls, float seconds);
    Place place (int formation, float along, float part, const std::array<float, 4>& timbre, float read, float size) const;
    Shape shape (const std::array<float, 4>& timbre) const;
    Place structure (int formation, float along, float part, const std::array<float, 4>& timbre, float size) const;
    float agitate (const Hearing& sound, std::span<const GrainStart> grains, const Controls& controls, float seconds);
    void makeWaves (const Hearing& sound, std::span<const GrainStart> grains, const Controls& controls, float seconds);
    void addDrop (std::array<float, 4> spot, std::array<float, 4> colour, std::array<float, 4> direction);
    void drop (const Hearing& sound, int band, float amount, float scatter, float pan, float grow, float read = -1.0f);
    int pickBand (const Hearing& sound, float total);
    int pickFormation();
    float random();
    float bell() { return random() + random() + random() - 1.5f; }

    static constexpr int maxDrops = 48, maxBursts = 6, maxShocks = 48;
    static constexpr size_t columns = 32;
    static constexpr float usualBack = 0.368f;   // POSITION at 200 ms

    Gl gl;
    std::string problem;
    std::array<Program, passCount> programs {};
    unsigned vertexArray = 0, noise = 0;
    Pass current = advect;
    Field velocity, pressure, scratch, matter, origins, waves, picture;
    int viewWidth = 0, viewHeight = 0, quality = 0;
    bool pictureStale = true;

    float aspect = 4.0f, step = 0.016f, time = 20.0f, turn = 0.0f, motion = 1.0f, unfrozen = 1.0f;
    float eyeX = 0.0f, eyeY = 0.0f, heat = 0.0f, breath = 0.0f, learned = 0.0f;
    float scale = 0.5f;   // SIZE as the matter sees it, 0 to 1
    float wanted = usualBack, halfwayBack = usualBack, back = usualBack, backBefore = usualBack;   // POSITION, and a few seconds ago
    std::array<float, columns> reading {}, trace {};   // where the grains read, and where they did
    std::array<float, columns * 2> zones {};
    std::array<float, 5> halfway {}, settled {};   // SIZE, DENSITY, TEXTURE, MIX and PITCH on their way to the knobs
    bool gliding = false;
    // How hard the granulator works, read from the grains: how many a second, and how much each one differs from the one before.
    float grainRate = 60.0f, delayJumps = 0.0f, panJumps = 0.0f, levelJumps = 0.0f, lengthJumps = 0.0f, drive = 0.0f;
    GrainStart lastGrain;
    bool anyGrain = false;
    double clock = 0.0;
    float heard = 0.0f, waveStep = 0.0f, broken = 0.0f;   // broken: how far the gas is broken up into finer gas, 0 to 1
    std::array<float, 4> inner {};   // extra change of the four noise scales
    std::vector<Shock> shocks;
    float slowness = 1.0f;
    int framesSeen = 0;
    std::array<float, 3> seed {};
    std::array<float, 6> formations {};
    std::vector<Burst> bursts;
    int drops = 0;
    Rest rest;
    std::optional<Orbit> orbit;
    bool opening = true, withOrbit = false;
    std::uint32_t formNumber = 1;
    float waiting = 0.0f;                    // time of the pictures not drawn at rest
    Hearing hearing;                         // the sound, or at rest what stands in for it
    Controls settings;
    std::array<float, 6> lastFormations { 0.17f, 0.17f, 0.17f, 0.17f, 0.16f, 0.16f };
    std::array<float, maxDrops * 4> places {}, colours {}, directions {};
    std::uint32_t randomState = 0x9e3779b9u;
};

} // namespace nebula::visual
