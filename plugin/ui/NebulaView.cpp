#include "NebulaView.h"

#include "GrainEngine.h"

#if JUCE_WINDOWS
 #define NOMINMAX
 #define WIN32_LEAN_AND_MEAN
 #include <windows.h>
#elif JUCE_LINUX
 #include <EGL/egl.h>
 #include <EGL/eglext.h>
#endif

namespace nebula::ui
{

namespace
{
void* findGlFunction (const char* name)
{
    if (auto* found = juce::OpenGLHelpers::getExtensionFunction (name))
        return found;
   #if JUCE_WINDOWS
    // Windows gives the functions of OpenGL 1.1 only this way.
    if (const auto library = GetModuleHandleW (L"opengl32.dll"))
        return reinterpret_cast<void*> (GetProcAddress (library, name));
   #endif
    return nullptr;
}

// Whether the system asks programs to move less.
bool wantsLessMotion()
{
   #if JUCE_WINDOWS
    BOOL animates = TRUE;
    return SystemParametersInfoW (SPI_GETCLIENTAREAANIMATION, 0, &animates, 0) != 0 && animates == FALSE;
   #else
    return false;
   #endif
}

#if JUCE_WINDOWS
// Whether a window here gets OpenGL 3.2. JUCE does not ask, and calls functions that are missing when Windows has no
// driver for the graphics card, as in some virtual machines and over a remote desktop. That would take the host down.
bool offersOpenGL()
{
    struct Window
    {
        HWND handle = CreateWindowExW (0, L"STATIC", L"", WS_POPUP | WS_CLIPCHILDREN | WS_CLIPSIBLINGS, 0, 0, 16, 16, nullptr, nullptr, GetModuleHandleW (nullptr), nullptr);
        HDC dc = handle != nullptr ? GetDC (handle) : nullptr;
        ~Window()
        {
            if (dc != nullptr)
                ReleaseDC (handle, dc);
            if (handle != nullptr)
                DestroyWindow (handle);
        }
    };
    const Window window;
    if (window.dc == nullptr)
        return false;
    // What JUCE asks for.
    PIXELFORMATDESCRIPTOR wanted {}, given {};
    wanted.nSize = sizeof (wanted);
    wanted.nVersion = 1;
    wanted.dwFlags = PFD_SUPPORT_OPENGL | PFD_DRAW_TO_WINDOW | PFD_DOUBLEBUFFER;
    wanted.iPixelType = PFD_TYPE_RGBA;
    wanted.cColorBits = 24;
    wanted.cRedBits = wanted.cGreenBits = wanted.cBlueBits = wanted.cAlphaBits = 8;
    wanted.cDepthBits = 16;
    const int format = ChoosePixelFormat (window.dc, &wanted);
    if (format == 0 || DescribePixelFormat (window.dc, format, sizeof (given), &given) == 0)
        return false;
    if ((given.dwFlags & PFD_GENERIC_FORMAT) != 0 && (given.dwFlags & PFD_GENERIC_ACCELERATED) == 0)
        return false;   // Windows' own OpenGL 1.1
    // The rest takes longer and asks the driver itself, so once is enough.
    static bool isProven = false;
    if (isProven)
        return true;
    if (! SetPixelFormat (window.dc, format, &wanted))
        return false;
    const auto contextBefore = wglGetCurrentContext();   // the host may use OpenGL too
    const auto dcBefore = wglGetCurrentDC();
    if (const auto plain = wglCreateContext (window.dc))
    {
        if (wglMakeCurrent (window.dc, plain))
        {
            using GetString = const unsigned char* (__stdcall*) (unsigned);
            using CreateContext = HGLRC (__stdcall*) (HDC, HGLRC, const int*);
            if (const auto getString = reinterpret_cast<GetString> (GetProcAddress (GetModuleHandleW (L"opengl32.dll"), "glGetString")))
                if (const auto* version = reinterpret_cast<const char*> (getString (0x1f02)))   // GL_VERSION, such as "4.6.0 ..."
                {
                    const auto numbers = juce::StringArray::fromTokens (juce::String::fromUTF8 (version).upToFirstOccurrenceOf (" ", false, false), ".", "");
                    isProven = 10 * numbers[0].getIntValue() + numbers[1].getIntValue() >= 32;
                }
            // Some drivers give an older version unless they are asked for this one.
            if (! isProven)
                if (const auto create = reinterpret_cast<CreateContext> (wglGetProcAddress ("wglCreateContextAttribsARB")))
                {
                    const int attributes[] { 0x2091, 3, 0x2092, 2, 0x9126, 1, 0 };   // version 3.2, core
                    if (const auto modern = create (window.dc, nullptr, attributes))
                    {
                        isProven = true;
                        wglDeleteContext (modern);
                    }
                }
        }
        wglMakeCurrent (dcBefore, contextBefore);
        wglDeleteContext (plain);
    }
    return isProven;
}
#elif JUCE_LINUX
// Whether the driver gives OpenGL 3.2. JUCE does not say when it cannot start, and the window would stay empty.
bool offersOpenGL()
{
    static const bool offered = []
    {
        const auto getDisplay = reinterpret_cast<PFNEGLGETPLATFORMDISPLAYEXTPROC> (eglGetProcAddress ("eglGetPlatformDisplayEXT"));
        const auto display = getDisplay != nullptr ? getDisplay (EGL_PLATFORM_X11_KHR, nullptr, nullptr) : EGL_NO_DISPLAY;
        // This connection is the default one, which the host may use too, so it is not ended here.
        if (display == EGL_NO_DISPLAY || ! eglInitialize (display, nullptr, nullptr))
            return false;
        const EGLint wanted[] { EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_BIT, EGL_NONE };
        const EGLint version[] { EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, 2,
                                 EGL_CONTEXT_OPENGL_PROFILE_MASK, EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT, EGL_NONE };
        EGLConfig config {};
        EGLint found = 0;
        if (! eglChooseConfig (display, wanted, &config, 1, &found) || found == 0)
            return false;
        const auto apiBefore = eglQueryAPI();   // the host may use OpenGL ES
        eglBindAPI (EGL_OPENGL_API);
        const auto context = eglCreateContext (display, config, EGL_NO_CONTEXT, version);
        eglBindAPI (apiBefore);
        return context != EGL_NO_CONTEXT && eglDestroyContext (display, context) != EGL_FALSE;
    }();
    return offered;
}
#else
bool offersOpenGL() { return true; }
#endif

double secondsNow() { return juce::Time::getMillisecondCounterHiRes() / 1000.0; }
}

NebulaView::NebulaView (VisualFeed& f, NebulaOpening& o)
    : feed (&f), opening (o), audio (VisualFeed::audioCapacity), events (VisualFeed::grainCapacity), grains (VisualFeed::grainCapacity)
{
    setInterceptsMouseClicks (false, true);
    setTitle ("Nebula");
    context.setPreferredVersion ({ 3, 2 });
    context.setPreferredProfile (juce::OpenGLContext::Profile::core);
    context.setComponentPaintingEnabled (true);   // the controls
    context.setContinuousRepainting (true);
    context.setRenderer (this);
}

NebulaView::~NebulaView()
{
    context.detach();
    cancelPendingUpdate();
}

void NebulaView::setMode (NebulaMode newMode)
{
    quality = newMode == NebulaMode::light ? visual::Quality::light : visual::Quality::full;
    if (std::exchange (mode, newMode) == newMode)
        return;
    problem.clear();
    if (mode == NebulaMode::off)
        context.detach();
    else
        attach();
    repaint();
}

// Once attached, the context starts by itself as soon as there is a window. So it is attached only then, after asking.
void NebulaView::attach()
{
    if (getPeer() == nullptr)
        context.detach();
    else if (! offersOpenGL())
    {
        problem = "No OpenGL 3.2";
        context.detach();
    }
    else if (context.getTargetComponent() == nullptr)
        context.attachTo (*this);
}

int NebulaView::framesPerSecond() const
{
    const float average = averageSeconds;
    return average > 0.0f ? juce::roundToInt (1.0f / average) : 0;
}

void NebulaView::setPlaces (juce::Rectangle<int> newStrip, const std::vector<juce::Rectangle<float>>& panels, juce::Rectangle<float> cover, float corner)
{
    strip = newStrip;
    const juce::SpinLock::ScopedLockType lock (layoutLock);
    layout.strip = strip.toFloat();
    layout.numPanels = juce::jmin (Glass::mostPanels, static_cast<int> (panels.size()));
    std::copy_n (panels.begin(), layout.numPanels, layout.panels.begin());
    layout.cover = cover;
    layout.corner = corner;
}

void NebulaView::setHeld (bool isHeld)
{
    if (isHeld && ! held)
        calm = wantsLessMotion();
    held = isHeld;
}

void NebulaView::setFeed (VisualFeed& other)
{
    const juce::ScopedLock lock (feedLock);
    if (feed == &other)
        return;
    feed->close();
    feed = &other;
    if (ready)
        feed->open();
}

void NebulaView::setHand (const visual::Surprises::Hand& now)
{
    if (now.isDown && ! hand.isDown && ! held)
        calm = wantsLessMotion();
    const juce::SpinLock::ScopedLockType lock (layoutLock);
    hand = now;
}

juce::Point<float> NebulaView::placeOf (juce::Point<float> p) const
{
    const auto area = strip.toFloat();
    return area.isEmpty() ? juce::Point<float> {} : juce::Point { p.x - area.getCentreX(), area.getCentreY() - p.y } / area.getHeight();
}

void NebulaView::setVisitors (const visual::Visitors& now)
{
    const juce::SpinLock::ScopedLockType lock (stageLock);
    visitors = now;
}

visual::Stage NebulaView::stage() const
{
    const juce::SpinLock::ScopedLockType lock (stageLock);
    return secondsNow() - stageTime < 3.0 ? shownStage : visual::Stage {};
}

void NebulaView::setGlass (const std::vector<float>& shown, float dark)
{
    const juce::SpinLock::ScopedLockType lock (layoutLock);
    layout.shown = {};
    std::copy_n (shown.begin(), juce::jmin (Glass::mostPanels, static_cast<int> (shown.size())), layout.shown.begin());
    layout.dark = dark;
}
void NebulaView::setCover (float amount) { coverAmount = amount; }

void NebulaView::setLight (float amount, float greyness)
{
    light = amount;
    grey = greyness;
}

juce::String NebulaView::graphicsCard() const
{
    const juce::ScopedLock lock (cardLock);
    return card;
}

void NebulaView::paint (juce::Graphics& g)
{
    // What OpenGL draws lies under this.
    if (isDrawn())
        return;
    g.fillAll (colour::background);
    if (problem.isNotEmpty() && mode != NebulaMode::off)
        drawText (g, "The nebula needs OpenGL 3.2, which this computer's graphics driver does not offer.", textFont (14.0f), colour::muted,
                  strip.toFloat());
}

void NebulaView::parentHierarchyChanged()
{
    if (const auto* display = juce::Desktop::getInstance().getDisplays().getDisplayForRect (getScreenBounds()))
        expectedSeconds = 1.0f / static_cast<float> (juce::jlimit (24.0, 400.0, display->verticalFrequencyHz.value_or (60.0)));
    if (mode != NebulaMode::off && problem.isEmpty())
        attach();
}

void NebulaView::newOpenGLContextCreated()
{
    // 60 pictures a second are enough on faster screens.
    const int interval = juce::jmax (1, juce::roundToInt (1.0f / 60.0f / expectedSeconds.load()));
    context.setSwapInterval (interval);
    if (const auto* name = juce::gl::glGetString (juce::gl::GL_RENDERER))
    {
        const juce::ScopedLock lock (cardLock);
        card = juce::String::fromUTF8 (reinterpret_cast<const char*> (name));
    }
    ready = juce::gl::glGenVertexArrays != nullptr && glass.create (context) && nebula.create (findGlFunction);
    lastTime = secondsNow();
    secondsWithoutSound = 0.0f;
    if (ready)
    {
        nebula.setQuality (usedQuality = quality);
        nebula.open (opening.form, ! opening.seen);
        const juce::ScopedLock lock (feedLock);
        feed->open();
    }
    else
        triggerAsyncUpdate();
}

void NebulaView::openGLContextClosing()
{
    {
        const juce::ScopedLock lock (feedLock);
        feed->close();
    }
    averageSeconds = 0.0f;
    if (ready.exchange (false))
        nebula.release();
    const juce::SpinLock::ScopedLockType lock (stageLock);
    shownStage = {};
    glass.release();
}

void NebulaView::handleAsyncUpdate()
{
    problem = juce::String (nebula.error()).isNotEmpty() ? nebula.error() : "No shaders";
    context.detach();
    repaint();
}

// What the nebula shows of the algorithm in use.
visual::Signature NebulaView::signatureNow()
{
    const auto now = feed->algorithm();
    visual::Signature s;
    s.algorithm = static_cast<visual::Signature::Algorithm> (juce::roundToInt (now.algorithm));   // both have the same order
    static_assert (static_cast<int> (nebula::Algorithm::afterimage) == static_cast<int> (visual::Signature::Algorithm::afterimage));
    if (s.algorithm == visual::Signature::Algorithm::none)
        return s;
    feed->readPeaks (peaks);
    // The loudest moment of the recording, over 40 ms from there.
    const auto heardAt = [this] (float seconds)
    {
        const int from = juce::jlimit (0, VisualFeed::numPeaks - 4, static_cast<int> (seconds * VisualFeed::peaksPerSecond));
        return *std::max_element (peaks.begin() + from, peaks.begin() + from + 4);
    };
    const float start = feed->zone().start;
    for (std::size_t i = 0; i < s.drift.currents.size(); ++i)
        s.drift.currents[i] = { now.delays[i], now.speeds[i] };
    s.orbit = { now.orbitRadius, juce::roundToInt (now.resonance), now.orbitCycle, {} };
    for (std::size_t i = 0; i < s.orbit.heard.size(); ++i)
        s.orbit.heard[i] = heardAt (start + static_cast<float> (i) * now.orbitGapSeconds);
    s.halo = { now.glow, now.diffuse, now.bloomSeconds, now.tint };
    s.tide = { now.flowSeconds, now.swell, now.waves, now.tideCycle };
    s.afterimage.expose = now.expose;
    s.afterimage.heard = s.orbit.heard[0];
    const auto images = feed->images();
    static_assert (std::tuple_size_v<afterimage::Pictures> == std::tuple_size_v<decltype (s.afterimage.images)>);
    std::transform (images.begin(), images.end(), s.afterimage.images.begin(), [] (const auto& i) { return visual::Signature::Afterimage::Image { i.pan, i.level, i.blur }; });
    return s;
}

void NebulaView::renderOpenGL()
{
    const auto bounds = context.getTargetComponent()->getLocalBounds();
    const int width = juce::roundToInt (context.getRenderingScale() * bounds.getWidth());
    const int height = juce::roundToInt (context.getRenderingScale() * bounds.getHeight());
    Glass::Layout placed;
    visual::Surprises::Hand handNow;
    {
        const juce::SpinLock::ScopedLockType lock (layoutLock);
        placed = layout;
        handNow = hand;
    }
    // Another size would make the nebula start again, so it is the same in both views.
    const auto scale = static_cast<float> (context.getRenderingScale());
    const int stripWidth = juce::roundToInt (scale * placed.strip.getWidth()), stripHeight = juce::roundToInt (scale * placed.strip.getHeight());
    const auto framebuffer = ready && stripWidth > 0 && stripHeight > 0 ? glass.begin (stripWidth, stripHeight) : 0u;
    if (framebuffer == 0 || width <= 0 || height <= 0)
    {
        if (juce::gl::glBindFramebuffer != nullptr)
            juce::gl::glBindFramebuffer (juce::gl::GL_FRAMEBUFFER, context.getFrameBufferID());
        juce::OpenGLHelpers::clear (colour::background);
        return;
    }

    // Some drivers ignore the screen's rate. This keeps them from drawing thousands of pictures.
    const float screen = expectedSeconds;
    const float expected = screen * static_cast<float> (juce::jmax (1, juce::roundToInt (1.0f / 60.0f / screen)));
    // The window must not wait meanwhile. JUCE holds its lock here when it is about to draw the controls.
    const bool windowWaits = juce::MessageManager::existsAndIsLockedByCurrentThread();
    if (const double early = 0.5 * expected - (secondsNow() - lastTime); early > 0.0 && ! windowWaits)
        juce::Thread::sleep (juce::roundToInt (1000.0 * early));
    const double now = secondsNow();
    const auto seconds = static_cast<float> (now - lastTime);
    lastTime = now;
    const float average = averageSeconds;
    averageSeconds = average > 0.0f ? average + juce::jmin (1.0f, seconds) * (seconds - average) : seconds;

    juce::ScopedLock reading (feedLock);
    const auto values = feed->values();
    int samples = feed->readAudio (audio.data(), static_cast<int> (audio.size()));
    secondsWithoutSound = samples > 0 ? 0.0f : secondsWithoutSound + seconds;
    if (secondsWithoutSound > 0.2f)
    {
        // The host has stopped calling the plugin, so the sound has ended.
        samples = juce::jlimit (0, static_cast<int> (audio.size()), juce::roundToInt (seconds * values.sampleRate));
        std::fill_n (audio.begin(), samples, 0.0f);
    }
    const int started = feed->readGrains (events.data(), static_cast<int> (events.size()));
    std::transform (events.begin(), events.begin() + started, grains.begin(),
                    [] (const GrainEvent& e) { return visual::GrainStart { e.delaySeconds, juce::jlimit (-1.0f, 1.0f, e.pan), e.seconds, e.level, e.isImage }; });

    // Setting it again would undo the nebula's own adjustment to a slow graphics card.
    if (const auto wanted = quality.load(); std::exchange (usedQuality, wanted) != wanted)
        nebula.setQuality (wanted);
    visual::Visitors sent;
    {
        const juce::SpinLock::ScopedLockType lock (stageLock);
        sent = visitors;
    }
    nebula.render ({ .seconds = seconds,
                     .expectedSeconds = expected,
                     .sampleRate = values.sampleRate,
                     .mono = audio.data(),
                     .numSamples = samples,
                     .grains = grains.data(),
                     .numGrains = started,
                     .controls = { values.sizeMs, values.overlap, values.texture, values.mix, values.pitchSemitones, values.freeze, values.stretch },
                     .signature = signatureNow(),
                     .surprises = { .hold = held, .sky = sky, .calm = calm, .hand = handNow, .storm = storm, .visitors = sent } },
                   framebuffer, stripWidth, stripHeight);
    if (nebula.orbitSeen())
        opening.seen = true;
    if (starWanted.exchange (false) && opening.stars > 0 && nebula.shootingStar())
        --opening.stars;
    const auto stage = nebula.stage();
    {
        const juce::SpinLock::ScopedLockType lock (stageLock);
        shownStage = stage;
        stageTime = secondsNow();
    }

    placed.coverOpen = coverAmount;
    placed.light = light;
    placed.grey = grey;
    placed.strip *= scale;
    placed.strip.translate (stage.shakeX * placed.strip.getHeight(), stage.shakeY * placed.strip.getHeight());
    placed.cover *= scale;
    placed.corner *= scale;
    for (auto& panel : placed.panels)
        panel *= scale;
    glass.finish (context.getFrameBufferID(), width, height, placed);
    const auto& view = placed.strip;
    nebula.drawOverWindow (context.getFrameBufferID(), width, height,
                           { view.getX(), static_cast<float> (height) - view.getBottom(), view.getWidth(), view.getHeight() });
    ++pictures;
}

} // namespace nebula::ui
