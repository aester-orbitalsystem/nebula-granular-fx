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
    setOpaque (true);
    setInterceptsMouseClicks (false, false);
    setTitle ("Nebula");
    context.setPreferredVersion ({ 3, 2 });
    context.setPreferredProfile (juce::OpenGLContext::Profile::core);
    context.setComponentPaintingEnabled (false);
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

void NebulaView::paint (juce::Graphics& g)
{
    g.fillAll (colour::background);
    if (problem.isNotEmpty() && mode != NebulaMode::off)
        drawText (g, "The nebula needs OpenGL 3.2, which this computer's graphics driver does not offer.", textFont (14.0f), colour::muted,
                  getLocalBounds().toFloat());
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
    ready = nebula.create (findGlFunction);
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
}

void NebulaView::handleAsyncUpdate()
{
    problem = nebula.error();
    context.detach();
    repaint();
}

void NebulaView::renderOpenGL()
{
    const auto bounds = context.getTargetComponent()->getLocalBounds();
    const int width = juce::roundToInt (context.getRenderingScale() * bounds.getWidth());
    const int height = juce::roundToInt (context.getRenderingScale() * bounds.getHeight());
    if (! ready || width <= 0 || height <= 0)
    {
        juce::OpenGLHelpers::clear (colour::background);
        return;
    }

    // Some drivers ignore the screen's rate. This keeps them from drawing thousands of pictures.
    const float screen = expectedSeconds;
    const float expected = screen * static_cast<float> (juce::jmax (1, juce::roundToInt (1.0f / 60.0f / screen)));
    if (const double early = 0.5 * expected - (secondsNow() - lastTime); early > 0.0)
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
                    [] (const GrainEvent& e) { return visual::GrainStart { e.delaySeconds, juce::jlimit (-1.0f, 1.0f, e.pan) }; });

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
                     .controls = { values.sizeMs, values.overlap, values.texture, values.mix, values.pitchSemitones, values.freeze } },
                   context.getFrameBufferID(), width, height);
}

} // namespace nebula::ui
