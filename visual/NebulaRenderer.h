#pragma once

#include "Gl.h"
#include "Listener.h"
#include "Signature.h"
#include "Surprises.h"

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
    bool isImage = false;        // plays an image of AFTERIMAGE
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
    void draw (const Hearing& sound, std::span<const GrainStart> grains, const Controls& knobs, const Signature& signature,
               const Surprises& surprises, float seconds, float expectedSeconds, unsigned framebuffer, int width, int height);

    // The hidden moments, NebulaSurprises.cpp.
    bool shootingStar();   // sends one across the picture. False when it cannot pass now.
    Stage stage() const;
    void drawOverWindow (unsigned framebuffer, int width, int height, const View& view);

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
    // The black hole: its mass, 0 to 1, the light of the star in its middle, how far in the gas has come, how much of it there is.
    struct Hole { float mass = 0.0f, star = 0.0f, inner = 9.1f, gas = 0.0f, turn = 0.0f, flare = 0.0f; };
    struct Nova
    {
        float x = 0.0f, y = 0.0f;            // the star that everything falls into
        float held = 0.0f, on = 0.0f;        // how far the collapse is, 0 to 1, and how present it is
        float turn = 0.0f, threads = 0.0f;   // of the star, and of the gas drawn in from the window
        float burst = -1.0f;                 // seconds since the dark began, below 0 before that
        float newGas = 1.0f;                 // how much new gas may come, 0 to 1
        std::array<float, 4> fall {}, look {};   // for the shaders: place, then speed in and around, or how far the collapse is and how dark
        std::array<float, 3> shell {};       // how far the blast is, how strong, how bright its flash still is
        Orbit star {};
        float starSize = 0.0f;
        std::optional<Hole> hole;
        bool isFromHeart = false;            // began under the mouse, not at the logo
    };
    // The mouse as the sleeping gas feels it.
    struct Hand
    {
        float x = 0.0f, y = 0.0f, speedX = 0.0f, speedY = 0.0f;
        float restX = 0.0f, restY = 0.0f;    // where it stopped
        float still = 0.0f;                  // for how long, in seconds
        float glow = 0.0f, idle = 9.0f;      // glow: what the last beat leaves
        bool isOver = false, isUsed = false; // isUsed: this press has already ended in a blast or was let go by a move
    };
    // It beats where the mouse is held still, faster and faster.
    struct Heart
    {
        float x = 0.0f, y = 0.0f, on = 0.0f, age = 0.0f, next = 0.0f, sinceBeat = 9.0f, gap = 1.0f, power = 0.0f, charge = 0.0f, pulse = 0.0f, pull = 0.0f;
        int beats = 0;
        bool isHeld = true;
    };
    struct Comet { std::array<float, 4> way {}; float age = 0.0f, cross = 2.5f, bend = 0.0f, light = 1.0f; };
    struct Input { const char* name; unsigned texture; bool volume = false; };
    // How the algorithm in use shows, eased from one picture to the next.
    struct Signs
    {
        std::array<float, 6> on {};              // for each algorithm: 0 = off, 1 = fully there
        std::array<Signature, 6> last {};        // what each one did last, for while it fades
        float trace = 0.0f;                      // what is left in marks after the last algorithm, 0 to 1
        float dose = 0.0f;                       // 0 at rest
        float haloGain = 0.0f, core = 1.0f, tint = 0.0f, dim = 0.0f;   // for the light shader
        bool showsImages = false;
        float waves = 1.0f, glow = 1.0f;         // what HALO leaves of the grain waves
        std::array<std::array<float, 2>, 4> lamps {};   // where the satellites or the currents are
        int numLamps = 0;
        std::optional<float> cycle;              // ORBIT
        float turnRate = 0.2f, loudest = 0.05f;
        std::array<float, 3> satellites {};
        std::optional<std::array<float, 4>> currents;
        std::array<float, 16> regions {};        // TIDE
        std::array<std::optional<float>, 8> tiles {};   // AFTERIMAGE: the pan of the image kept in each tile
        float playing = 0.0f;
    };
    enum Pass { advect, carry, origin, lights, tide, widen, hold, images, emit, wave, force, curl, swirl, divergence, solve, project,
                light, show, warp, blast, passCount };

    bool build (Pass pass, const char* source);
    void createNoise();
    bool makeField (Field& field, int width, int height, float alpha = 1.0f);
    void dropField (Field& field);
    void resize (int width, int height);
    void changeQuality (int level);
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
    // NebulaSignatures.cpp
    void showSignature (const Hearing& sound, const Controls& controls, float seconds);
    void showOrbit (const Signature::Orbit& now, float wet, float seconds);
    void showDrift (const Signature::Drift& now, float wet, float loud, float seconds);
    void showTide (const Signature::Tide& now, const Hearing& sound, float wet, float loud, float seconds);
    void showHalo (const Signature::Halo& now, float wet, float loud, float seconds);
    void showImages (const Signature::Afterimage& now, float wet, float seconds);
    void drawLamps (const std::array<float, 48>& spots, const std::array<float, 48>& effects, float across, float lasting, float on);
    void holdHalo (float up, float down, float on);
    void keepImage (int tile);
    void leaveAtLamp();
    // NebulaSurprises.cpp
    static float holeChance (float density);
    void followHand (const Hearing& sound, float seconds);
    void stir (float seconds);
    bool isTouched() const { return heart || hand.idle < 2.5f || surprises.storm > 0.0f; }
    void collapse (const Hearing& sound, const Controls& controls, float seconds);
    void feedHole (const Hearing& sound, float sinceBlast, float seconds);
    void reform (const Controls& controls);
    void endNova();
    void fly (float seconds);
    void welcome (float seconds);
    float heartNow() const;
    std::array<float, 2> ringNow() const;    // its radius, its light
    std::array<float, 4> cometNow() const;   // its place, how long its tail is, its light
    static constexpr std::array<float, 2> leaning { 0.60f, 0.36f };   // how far the light leans, in heights of the picture
    void wipe (const Field& field);
    void showHole (unsigned framebuffer, int width, int height);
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
    Field marks, halo, soft, imprints;   // of the algorithm in use: light and cold, HALO or the images, room to work, the images taken
    Field unbent, bent;                  // only while there is a black hole: the picture that it bends, and room for a smaller one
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
    Surprises surprises;
    std::optional<Nova> nova;
    std::optional<Comet> comet;
    Hand hand;
    std::optional<Heart> heart;
    float stormTime = 0.0f;
    // The visitors as shown: how much of each, how long the ring and the comet have been coming, and where the light leans.
    struct Guests { float heart = 0.0f, ring = 0.0f, comet = 0.0f, leanX = 0.0f, leanY = 0.0f, ringAge = 0.0f, cometAge = 0.0f, x = 0.0f, y = 0.0f; bool placed = false; };
    Guests guests;
    float sky = 0.0f;                        // how much of the other colours, 0 to 1
    std::array<float, 3> otherPart {};       // of the noise, after a supernova while sound plays
    int usualQuality = 0;                    // without a black hole
    float waiting = 0.0f;                    // time of the pictures not drawn at rest
    Hearing hearing;                         // the sound, or at rest what stands in for it
    Controls settings;
    Signature signature;
    Signs signs;
    std::vector<GrainStart> fresh;           // the grains that bring gas
    std::array<float, 6> lastFormations { 0.17f, 0.17f, 0.17f, 0.17f, 0.16f, 0.16f };
    std::array<float, maxDrops * 4> places {}, colours {}, directions {};
    std::uint32_t randomState = 0x9e3779b9u;
};

} // namespace nebula::visual
