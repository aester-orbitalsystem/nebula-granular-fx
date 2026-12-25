// Renders raw stereo 32-bit float audio at 44.1 kHz with evenly spaced grains through the nebula, offscreen, 30 pictures a second or RATE.
// usage: render sound.f32 seconds out.ppm [sizeMs density texture freezeAtSecond reopen(0 or 1) delaySeconds turnAtSecond]
// Environment: SPREAD, JITTER and RANGE (0 to 1, 0 to 1, seconds), STRETCH (0 to 0.9), MIX (0 to 1), WIDTH and HEIGHT in pixels.
// FORM (any number) and ORBIT=1 for the opening, SOUND=from,to: sound only between these seconds, SERIES=a,b,..: also writes out.ppm-a.ppm at these seconds.
// RECORD=file: sound, grains, controls and signature recorded by ../prototype/record.js instead of all of these, 30 pictures a second.
// HOLD=from,to: the logo is held between these seconds, SKY=1: the other colours, STAR=second: a shooting star, CALM=1: less motion, LIGHT=1: the light quality.
// HAND=second,x,y,down;..: the mouse goes from place to place in straight lines, in heights of the view from its middle.
// STORM=second: winds from then on.
// HEART, RING, COMET (0 to 1), LEANX, LEANY (-1 to 1): the visitors of the calendar.
// FILM=file: every picture as raw 24-bit colour, from FILMFROM seconds on, one in FILMSTEP.
// STAGE=1 also draws what fills the window and prints what the window has to do.
// With turnAtSecond the knobs start at SIZE 20 ms, DENSITY 2, TEXTURE 0, the grains read 0.1 s back, and all jump to the given values then; prints how much the pictures change.
#include "../Nebula.h"
#include "TestGl.h"
#ifdef __APPLE__
 #define GL_SILENCE_DEPRECATION
 #include <OpenGL/OpenGL.h>
 #include <dlfcn.h>
#else
 #include <X11/Xlib.h>
#endif
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>

#ifndef __APPLE__
extern "C"
{
typedef struct Config* GLXFBConfig;
typedef struct Context* GLXContext;
GLXFBConfig* glXChooseFBConfig (Display*, int, const int*, int*);
GLXContext glXCreateContextAttribsARB (Display*, GLXFBConfig, GLXContext, int, const int*);
XID glXCreatePbuffer (Display*, GLXFBConfig, const int*);
int glXMakeContextCurrent (Display*, XID, XID, GLXContext);
void (*glXGetProcAddressARB (const unsigned char*)) ();
}
#endif

using namespace nebula::visual;

int main (int argc, char** argv)
{
    if (argc < 4) return 2;
#ifdef __APPLE__
    const CGLPixelFormatAttribute wanted[] { kCGLPFAOpenGLProfile, (CGLPixelFormatAttribute) kCGLOGLPVersion_3_2_Core, kCGLPFAColorSize, (CGLPixelFormatAttribute) 24, (CGLPixelFormatAttribute) 0 };
    CGLPixelFormatObj format = nullptr;
    CGLContextObj context = nullptr;
    GLint count = 0;
    if (CGLChoosePixelFormat (wanted, &format, &count) != kCGLNoError || CGLCreateContext (format, nullptr, &context) != kCGLNoError) { std::puts ("no OpenGL"); return 3; }
    CGLSetCurrentContext (context);
    const auto find = [] (const char* name) { return dlsym (RTLD_DEFAULT, name); };
#else
    auto* display = XOpenDisplay (nullptr);
    int count = 0;
    const int wanted[] { 0x8010, 4, 0x8011, 1, 8, 8, 9, 8, 10, 8, 0 };
    auto* configs = display ? glXChooseFBConfig (display, 0, wanted, &count) : nullptr;
    if (count == 0) { std::puts ("no display"); return 3; }
    const int version[] { 0x2091, 3, 0x2092, 2, 0x9126, 1, 0 }, size[] { 0x8041, 16, 0x8040, 16, 0 };
    auto make = (GLXContext (*) (Display*, GLXFBConfig, GLXContext, int, const int*)) glXGetProcAddressARB ((const unsigned char*) "glXCreateContextAttribsARB");
    auto context = make (display, configs[0], nullptr, 1, version);
    const auto buffer = glXCreatePbuffer (display, configs[0], size);
    glXMakeContextCurrent (display, buffer, buffer, context);
    const auto find = [] (const char* name) { return (void*) glXGetProcAddressARB ((const unsigned char*) name); };
#endif
    std::printf ("%s | ", (const char*) glGetString (GL_VERSION));

    std::ifstream file (argv[1], std::ios::binary);
    std::vector<char> bytes ((std::istreambuf_iterator<char> (file)), {});
    const auto* audio = (const float*) bytes.data();
    const size_t frames = bytes.size() / 8;

    Nebula nebula;
    if (! nebula.create (find)) { std::printf ("FAILED: %s\n", nebula.error()); return 1; }
    const char* form = std::getenv ("FORM");
    nebula.open (form ? (unsigned) std::atoi (form) : 1u, std::getenv ("ORBIT") != nullptr);
    if (std::getenv ("LIGHT") != nullptr) nebula.setQuality (Quality::light);
    double soundFrom = 0.0, soundTo = 1.0e9;
    if (const char* v = std::getenv ("SOUND")) std::sscanf (v, "%lf,%lf", &soundFrom, &soundTo);
    std::vector<double> series;
    if (const char* v = std::getenv ("SERIES")) for (char* end = nullptr; *v; v = *end ? end + 1 : end) series.push_back (std::strtod (v, &end));
    const char* wide = std::getenv ("WIDTH");
    const char* tall = std::getenv ("HEIGHT");
    const int width = wide ? std::atoi (wide) : 1440, height = tall ? std::atoi (tall) : 348;
    GLuint texture, target;
    glGenTextures (1, &texture); glBindTexture (GL_TEXTURE_2D, texture);
    glTexImage2D (GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glGenFramebuffers (1, &target); glBindFramebuffer (GL_FRAMEBUFFER, target);
    glFramebufferTexture2D (GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);

    const char* asked = std::getenv ("RATE");
    const int rate = asked ? std::atoi (asked) : 30;
    Controls controls;
    if (argc > 4) controls.sizeMs = (float) std::atof (argv[4]);
    if (argc > 5) controls.density = (float) std::atof (argv[5]);
    if (argc > 6) controls.texture = (float) std::atof (argv[6]);
    const double freezeAt = argc > 7 ? std::atof (argv[7]) : 1.0e9;

    const auto option = [] (const char* name, float usual) { const char* v = std::getenv (name); return v ? (float) std::atof (v) : usual; };
    const float spread = option ("SPREAD", 0.0f), jitter = option ("JITTER", 0.0f), range = option ("RANGE", 0.0f);
    controls.stretch = option ("STRETCH", 0.0f);
    controls.mix = option ("MIX", 0.5f);

    const float delay = argc > 9 ? (float) std::atof (argv[9]) : 0.2f;

    const int turnAt = argc > 10 ? (int) (std::atof (argv[10]) * rate) : -1;
    const Controls turned = controls;
    if (turnAt >= 0) { controls.sizeMs = 20.0f; controls.density = 2.0f; controls.texture = 0.0f; }
    std::vector<unsigned char> now ((size_t) (width * height * 4)), earlier;
    double still = 0.0, moving = 0.0;

    const auto write = [&] (const std::string& path)
    {
        std::vector<unsigned char> pixels ((size_t) (width * height * 3));
        glBindFramebuffer (GL_FRAMEBUFFER, target);
        glPixelStorei (GL_PACK_ALIGNMENT, 1);
        glReadPixels (0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
        std::ofstream out (path, std::ios::binary);
        out << "P6\n" << width << ' ' << height << "\n255\n";
        for (int y = height; --y >= 0;) out.write ((const char*) pixels.data() + y * width * 3, width * 3);
        return pixels;
    };

    double holdFrom = 1.0e9, holdTo = 1.0e9;
    if (const char* v = std::getenv ("HOLD")) std::sscanf (v, "%lf,%lf", &holdFrom, &holdTo);
    const double starAt = option ("STAR", 1.0e9f);
    const bool otherColours = std::getenv ("SKY") != nullptr, calm = std::getenv ("CALM") != nullptr, withStage = std::getenv ("STAGE") != nullptr;

    std::vector<std::array<double, 4>> way;
    if (const char* v = std::getenv ("HAND"))
        for (int read = 0; *v; v += read)
        {
            std::array<double, 4> p {};
            if (std::sscanf (v, "%lf,%lf,%lf,%lf%n", &p[0], &p[1], &p[2], &p[3], &read) < 4) return 2;
            way.push_back (p);
            read += v[read] == ';';
        }
    std::ofstream filmed;
    if (const char* path = std::getenv ("FILM")) filmed.open (path, std::ios::binary);
    const double filmFrom = option ("FILMFROM", 0.0f);
    const int filmStep = (int) option ("FILMSTEP", 1.0f);

    std::vector<float> record;
    if (const char* path = std::getenv ("RECORD"))
    {
        std::ifstream in (path, std::ios::binary);
        std::vector<char> raw ((std::istreambuf_iterator<char> (in)), {});
        record.assign ((const float*) raw.data(), (const float*) raw.data() + raw.size() / sizeof (float));
        if (record.empty()) { std::puts ("no recording"); return 2; }
    }
    size_t at = 0;
    const auto next = [&] { return at < record.size() ? record[at++] : 0.0f; };

    std::vector<float> mono;
    std::vector<GrainStart> grains;
    const int pictures = (int) (std::atof (argv[2]) * rate), hop = 44100 / rate;
    double due = 0.0;
    for (int k = 0; k < pictures; ++k)
    {
        if (k == turnAt) controls = turned;
        controls.freeze = (double) k / rate >= freezeAt;
        mono.clear();
        for (int i = 0; i < hop; ++i)
        {
            const auto j = (size_t) (k * hop + i) % frames;
            const double second = (double) k / rate;
            mono.push_back (second >= soundFrom && second < soundTo ? (audio[2 * j] + audio[2 * j + 1]) * 0.5f : 0.0f);
        }
        grains.clear();
        for (due += controls.density / controls.sizeMs * 1000.0 / rate; due >= 1.0; due -= 1.0)
{
            const auto random = [] { return (float) std::rand() / (float) RAND_MAX; };
            const float t = controls.texture, uneven = std::min (1.0f, t + jitter), behind = controls.stretch * (float) (k % (2 * rate)) / (float) rate;
            grains.push_back ({ (k < turnAt ? 0.1f : delay) + behind + (t * (0.3f + 1.2f * t) + range) * random(), std::min (1.0f, t + spread) * (2.0f * random() - 1.0f),
                                controls.sizeMs / 1000.0f * std::exp2 (uneven * (2.0f * random() - 1.0f)), 1.0f - 0.7f * uneven * random() });
        }
        Input input;
        input.seconds = input.expectedSeconds = 1.0f / (float) rate;
        input.sampleRate = 44100.0;
        input.mono = mono.data();
        input.numSamples = hop;
        input.grains = grains.data();
        input.numGrains = (int) grains.size();
        input.controls = controls;
        if (! record.empty())   // the same order as in record.js
        {
            mono.resize ((size_t) next());
            for (float& sample : mono) sample = next();
            grains.resize ((size_t) next());
            for (auto& g : grains) { g.delaySeconds = next(); g.pan = next(); g.seconds = next(); g.level = next(); g.isImage = next() > 0.5f; }
            auto& c = input.controls;
            c.sizeMs = next(); c.density = next(); c.texture = next(); c.mix = next(); c.freeze = next() > 0.5f; c.stretch = next();
            auto& s = input.signature;
            s.algorithm = (Signature::Algorithm) (int) next();
            for (auto& current : s.drift.currents) { current.delaySeconds = next(); current.speed = next(); }
            s.orbit.radius = next(); s.orbit.resonance = (int) next(); s.orbit.cycle = next();
            for (float& h : s.orbit.heard) h = next();
            s.halo = { next(), next(), next(), next() };
            s.tide = { next(), next(), next(), next() };
            s.afterimage.expose = next(); s.afterimage.heard = next();
            for (auto& image : s.afterimage.images) { image.pan = next(); image.level = next(); image.blur = next(); }
            input.mono = mono.data(); input.numSamples = (int) mono.size();
            input.grains = grains.data(); input.numGrains = (int) grains.size();
        }
        const char* const windy = std::getenv ("STORM");   // from this second on
        input.surprises = { (double) k / rate >= holdFrom && (double) k / rate < holdTo, otherColours, calm };
        input.surprises.visitors = { option ("HEART", 0.0f), option ("RING", 0.0f), option ("COMET", 0.0f), option ("LEANX", 0.0f), option ("LEANY", 0.0f) };
        input.surprises.storm = windy != nullptr && (double) k / rate >= std::atof (windy) ? 1.0f : 0.0f;
        for (size_t i = 0; i + 1 < way.size(); ++i)
            if (const double second = (double) k / rate; second >= way[i][0] && second < way[i + 1][0])
            {
                const double part = (second - way[i][0]) / (way[i + 1][0] - way[i][0]);
                input.surprises.hand = { true, way[i][3] > 0.5, (float) (way[i][1] + (way[i + 1][1] - way[i][1]) * part), (float) (way[i][2] + (way[i + 1][2] - way[i][2]) * part) };
            }
        nebula.render (input, target, width, height);
        if (k == (int) std::lround (starAt * rate) && ! nebula.shootingStar()) std::puts ("no shooting star now");
        if (withStage)
        {
            nebula.drawOverWindow (target, width, height, { 0.0f, 0.0f, (float) width, (float) height });
            const auto s = nebula.stage();
            if (s.running) std::printf ("STAGE %d %d %g %g %d %g %g %g %g\n", k, s.exploded, s.controls, s.logo, s.reachable, s.shakeX, s.shakeY, s.starTurn, s.starAway);
        }
        if (turnAt >= 0 && k >= turnAt - 16 && k < turnAt + 30)
        {
            glBindFramebuffer (GL_FRAMEBUFFER, target);
            glReadPixels (0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, now.data());
            double change = 0.0;
            for (size_t i = 0; i < earlier.size(); ++i) change += std::abs ((int) now[i] - (int) earlier[i]);
            change /= (double) now.size();
            (k < turnAt ? still : moving) = std::max (k < turnAt ? still : moving, change);
            earlier = now;
        }
        if (filmed.is_open() && k >= filmFrom * rate && k % filmStep == 0)
        {
            std::vector<unsigned char> pixels ((size_t) (width * height * 3));
            glBindFramebuffer (GL_FRAMEBUFFER, target);
            glPixelStorei (GL_PACK_ALIGNMENT, 1);
            glReadPixels (0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
            for (int y = height; --y >= 0;) filmed.write ((const char*) pixels.data() + y * width * 3, width * 3);
        }
        for (const double at : series)
            if (k == (int) std::lround (at * rate)) { char name[40]; std::snprintf (name, sizeof name, "-%g.ppm", at); write (argv[3] + std::string (name)); }
        if (k % 20 == 0) glFinish();
        if (argc > 8 && argv[8][0] == '1' && k == pictures / 2)   // closing and reopening the window
        {
            nebula.release();
            if (! nebula.create (find)) return 1;
        }
    }
    const auto pixels = write (argv[3]);

    long light = 0;
    for (const auto p : pixels) light += p;
    const auto problem = glGetError();
    if (turnAt >= 0) std::printf ("largest change still %.2f, turning %.2f | ", still, moving);
    std::printf ("GL error %u | mean value %.1f\n", problem, (double) light / (double) pixels.size());
    nebula.release();
    return problem == 0 && (double) light / (double) pixels.size() >= 12.6 ? 0 : 1;
}
