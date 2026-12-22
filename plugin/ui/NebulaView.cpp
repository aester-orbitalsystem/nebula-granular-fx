#include "NebulaView.h"

#if JUCE_WINDOWS
 #define NOMINMAX
 #define WIN32_LEAN_AND_MEAN
 #include <windows.h>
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

double secondsNow() { return juce::Time::getMillisecondCounterHiRes() / 1000.0; }
}

NebulaView::NebulaView (VisualFeed& f)
    : feed (f), audio (VisualFeed::audioCapacity), events (VisualFeed::grainCapacity), grains (VisualFeed::grainCapacity)
{
    setInterceptsMouseClicks (false, true);
    setTitle ("Nebula");
    context.setPreferredVersion ({ 3, 2 });
    context.setPreferredProfile (juce::OpenGLContext::Profile::core);
    context.setComponentPaintingEnabled (true);   // the panels of ADV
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
    else if (! context.isAttached())
        context.attachTo (*this);
    repaint();
}

int NebulaView::framesPerSecond() const
{
    const float average = averageSeconds;
    return average > 0.0f ? juce::roundToInt (1.0f / average) : 0;
}

void NebulaView::setPlaces (juce::Rectangle<int> newStrip, juce::Rectangle<int> newWhole, const std::vector<juce::Rectangle<float>>& panels, float corner)
{
    strip = newStrip;
    whole = newWhole;
    {
        const juce::SpinLock::ScopedLockType lock (layoutLock);
        layout.strip = strip.withZeroOrigin().toFloat();
        layout.numPanels = juce::jmin (Glass::mostPanels, static_cast<int> (panels.size()));
        for (int i = 0; i < layout.numPanels; ++i)
            layout.panels[static_cast<std::size_t> (i)] = panels[static_cast<std::size_t> (i)] - whole.getPosition().toFloat();
        layout.corner = corner;
    }
    applyBounds();
}

void NebulaView::setBehindPanels (bool shouldBe)
{
    behindPanels = shouldBe;
    if (! isDrawing())
        openness = shouldBe ? 1.0f : 0.0f;
    applyBounds();
}

void NebulaView::update()
{
    if (! isDrawing())
        openness = behindPanels ? 1.0f : 0.0f;
    applyBounds();
}

void NebulaView::applyBounds()
{
    const auto wanted = behindPanels || openness > 0.0f ? whole : strip;
    if (wanted != getBounds())
        setBounds (wanted);
}

void NebulaView::paint (juce::Graphics& g)
{
    // What OpenGL draws lies under this.
    if (context.isAttached() && problem.isEmpty())
        return;
    g.fillAll (colour::background);
    if (problem.isNotEmpty() && mode != NebulaMode::off)
        drawText (g, "The nebula needs OpenGL 3.2, which this computer's graphics driver does not offer.", textFont (14.0f), colour::muted,
                  strip.withZeroOrigin().toFloat());
}

void NebulaView::parentHierarchyChanged()
{
    if (const auto* display = juce::Desktop::getInstance().getDisplays().getDisplayForRect (getScreenBounds()))
        expectedSeconds = 1.0f / static_cast<float> (juce::jlimit (24.0, 400.0, display->verticalFrequencyHz.value_or (60.0)));
}

void NebulaView::newOpenGLContextCreated()
{
    // 60 pictures a second are enough on faster screens.
    const int interval = juce::jmax (1, juce::roundToInt (1.0f / 60.0f / expectedSeconds.load()));
    context.setSwapInterval (interval);
    ready = glass.create (context) && nebula.create (findGlFunction);
    opened = behindPanels ? 1.0f : 0.0f;
    openness = opened;
    lastTime = secondsNow();
    secondsWithoutSound = 0.0f;
    if (ready)
    {
        nebula.setQuality (usedQuality = quality);
        feed.open();
    }
    else
        triggerAsyncUpdate();
}

void NebulaView::openGLContextClosing()
{
    feed.close();
    averageSeconds = 0.0f;
    if (std::exchange (ready, false))
        nebula.release();
    glass.release();
}

void NebulaView::handleAsyncUpdate()
{
    problem = juce::String (nebula.error()).isNotEmpty() ? nebula.error() : "No shaders";
    context.detach();
    repaint();
}

void NebulaView::renderOpenGL()
{
    const auto bounds = context.getTargetComponent()->getLocalBounds();
    const int width = juce::roundToInt (context.getRenderingScale() * bounds.getWidth());
    const int height = juce::roundToInt (context.getRenderingScale() * bounds.getHeight());
    Glass::Layout placed;
    {
        const juce::SpinLock::ScopedLockType lock (layoutLock);
        placed = layout;
    }
    // The nebula keeps its size in both views, so it never starts again.
    const auto scale = static_cast<float> (context.getRenderingScale());
    const int stripWidth = juce::roundToInt (scale * placed.strip.getWidth()), stripHeight = juce::roundToInt (scale * placed.strip.getHeight());
    const auto framebuffer = ready && stripWidth > 0 && stripHeight > 0 ? glass.begin (stripWidth, stripHeight) : 0u;
    if (framebuffer == 0 || width <= 0 || height <= 0)
    {
        juce::gl::glBindFramebuffer (juce::gl::GL_FRAMEBUFFER, context.getFrameBufferID());
        juce::OpenGLHelpers::clear (colour::background);
        return;
    }

    // Some drivers ignore the screen's rate. This keeps them from drawing thousands of pictures.
    const float screen = expectedSeconds;
    const float expected = screen * static_cast<float> (juce::jmax (1, juce::roundToInt (1.0f / 60.0f / screen)));
    // The window must not wait meanwhile. JUCE holds its lock here when it is about to draw the panels.
    const bool windowWaits = juce::MessageManager::existsAndIsLockedByCurrentThread();
    if (const double early = 0.5 * expected - (secondsNow() - lastTime); early > 0.0 && ! windowWaits)
        juce::Thread::sleep (juce::roundToInt (1000.0 * early));
    const double now = secondsNow();
    const auto seconds = static_cast<float> (now - lastTime);
    lastTime = now;
    const float average = averageSeconds;
    averageSeconds = average > 0.0f ? average + juce::jmin (1.0f, seconds) * (seconds - average) : seconds;

    const auto values = feed.values();
    int samples = feed.readAudio (audio.data(), static_cast<int> (audio.size()));
    secondsWithoutSound = samples > 0 ? 0.0f : secondsWithoutSound + seconds;
    if (secondsWithoutSound > 0.2f)
    {
        // The host has stopped calling the plugin, so the sound has ended.
        samples = juce::jlimit (0, static_cast<int> (audio.size()), juce::roundToInt (seconds * values.sampleRate));
        std::fill_n (audio.begin(), samples, 0.0f);
    }
    const int started = feed.readGrains (events.data(), static_cast<int> (events.size()));
    std::transform (events.begin(), events.begin() + started, grains.begin(),
                    [] (const GrainEvent& e) { return visual::GrainStart { e.delaySeconds, juce::jlimit (-1.0f, 1.0f, e.pan), e.seconds, e.level }; });

    // Setting it again would undo the nebula's own adjustment to a slow graphics card.
    if (const auto wanted = quality.load(); std::exchange (usedQuality, wanted) != wanted)
        nebula.setQuality (wanted);
    nebula.render ({ .seconds = seconds,
                     .expectedSeconds = expected,
                     .sampleRate = values.sampleRate,
                     .mono = audio.data(),
                     .numSamples = samples,
                     .grains = grains.data(),
                     .numGrains = started,
                     .controls = { values.sizeMs, values.overlap, values.texture, values.mix, values.pitchSemitones, values.freeze, values.stretch } },
                   framebuffer, stripWidth, stripHeight);

    // It opens and closes in about a third of a second, gently at both ends.
    opened = juce::jlimit (0.0f, 1.0f, opened + (behindPanels ? seconds : -seconds) / 0.35f);
    placed.open = opened * opened * (3.0f - 2.0f * opened);
    placed.strip *= scale;
    placed.corner *= scale;
    for (auto& panel : placed.panels)
        panel *= scale;
    glass.finish (context.getFrameBufferID(), width, height, placed);
    openness = opened;
}

} // namespace nebula::ui
