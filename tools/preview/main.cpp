// Opens the plugin's window and plays a WAV through it silently, in real time, to look at the
// interface and the nebula without a DAW.
#include "NebulaEditor.h"

#define DR_WAV_IMPLEMENTATION
#include <dr_wav.h>

namespace
{
class Player final : public juce::Thread
{
public:
    Player (NebulaProcessor& p, const char* path) : Thread ("Player"), processor (p)
    {
        unsigned channels = 0, rate = 0;
        drwav_uint64 frames = 0;
        if (float* data = drwav_open_file_and_read_pcm_frames_f32 (path, &channels, &rate, &frames, nullptr))
        {
            sound.setSize (2, static_cast<int> (frames));
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < sound.getNumSamples(); ++i)
                    sound.setSample (c, i, data[static_cast<unsigned> (i) * channels + (channels > 1 ? static_cast<unsigned> (c) : 0)]);
            drwav_free (data, nullptr);
            sampleRate = rate;
        }
    }
    ~Player() override { stopThread (1000); }

    bool isLoaded() const { return sound.getNumSamples() > block; }

    void run() override
    {
        processor.setPlayConfigDetails (2, 2, sampleRate, block);
        processor.prepareToPlay (sampleRate, block);
        juce::AudioBuffer<float> audio (2, block);
        juce::MidiBuffer midi;
        const double start = juce::Time::getMillisecondCounterHiRes();
        for (juce::int64 played = 0; ! threadShouldExit(); played += block)
        {
            const int from = static_cast<int> (played % (sound.getNumSamples() - block));
            for (int c = 0; c < 2; ++c)
                audio.copyFrom (c, 0, sound, c, from, block);
            processor.processBlock (audio, midi);
            const double due = start + 1000.0 * static_cast<double> (played + block) / sampleRate;
            wait (juce::jmax (1, juce::roundToInt (due - juce::Time::getMillisecondCounterHiRes())));
        }
    }

private:
    static constexpr int block = 512;
    NebulaProcessor& processor;
    juce::AudioBuffer<float> sound;
    double sampleRate = 44100.0;
};

struct Preview final : juce::DocumentWindow
{
    Preview (NebulaProcessor& p) : DocumentWindow ("Nebula", juce::Colours::black, closeButton)
    {
        setUsingNativeTitleBar (true);
        setContentOwned (p.createEditor(), true);
        setResizable (true, false);
        setVisible (true);
    }
    void closeButtonPressed() override { juce::MessageManager::getInstance()->stopDispatchLoop(); }
};
}

int main (int argc, char** argv)
{
    if (argc < 2)
    {
        std::puts ("nebula-preview sound.wav [seconds] [adv|fx|presets|save] [silent] [reopen=seconds] [software] [scale=percent] [about] [parameter=value ...]\n"
                   "presets and save open the list of presets and the form that saves one.\n"
                   "silent never starts the sound, as in a host that waits. reopen makes the window's content again after that time.\n"
                   "scale sets the size of the window, up to 200, for pictures. about opens the panel behind the logo.\n"
                   "software draws the controls without Direct2D, which Wine needs.\n"
                   "Values are as shown in a DAW, for example size=500 freeze=On lfo1Target=Mix, or \"preset=Three Moons\".");
        return 1;
    }
    const juce::ScopedJuceInitialiser_GUI juce;
    NebulaProcessor processor;
    Player player (processor, argv[1]);
    if (! player.isLoaded())
    {
        std::printf ("Cannot play %s\n", argv[1]);
        return 1;
    }
    int seconds = 0, reopen = 0, scale = 0;
    auto view = nebula::ui::View::main;
    bool silent = false, software = false, presets = false, saving = false, about = false;
    for (int i = 2; i < argc; ++i)
    {
        const auto argument = juce::String::fromUTF8 (argv[i]);
        if (argument == "adv")
            view = nebula::ui::View::adv;
        else if (argument == "fx")
            view = nebula::ui::View::fx;
        else if (argument == "presets")
            presets = true;
        else if (argument == "save")
            presets = saving = true;
        else if (argument == "silent")
            silent = true;
        else if (argument.startsWith ("reopen="))
            reopen = argument.fromFirstOccurrenceOf ("=", false, false).getIntValue();
        else if (argument.startsWith ("scale="))
            scale = argument.fromFirstOccurrenceOf ("=", false, false).getIntValue();
        else if (argument == "about")
            about = true;
        else if (argument == "software")
            software = true;
        else if (argument.startsWith ("preset="))
        {
            const nebula::PresetLibrary library;
            for (const auto& preset : library.presets())
                if (preset.name.equalsIgnoreCase (argument.fromFirstOccurrenceOf ("=", false, false)))
                    processor.loadPreset (preset);
        }
        else if (argument.containsChar ('='))
        {
            const juce::String wanted = argument.upToFirstOccurrenceOf ("=", false, false);
            for (auto* p : processor.getParameters())
                if (auto* named = dynamic_cast<juce::RangedAudioParameter*> (p); named != nullptr && named->getParameterID() == wanted)
                    named->setValueNotifyingHost (named->getValueForText (argument.fromFirstOccurrenceOf ("=", false, false)));
        }
        else
            seconds = argument.getIntValue();
    }
    Preview window (processor);
    auto& editor = *dynamic_cast<nebula::ui::NebulaEditor*> (window.getContentComponent());
    if (scale > 0)
        editor.setWindowPercent (scale);
    editor.showView (view);
    if (about)
        editor.showAbout (true);
    if (presets)
        editor.showBrowser (true, saving);
    if (auto* peer = window.getPeer(); software && peer != nullptr)
        peer->setCurrentRenderingEngine (0);
    if (! silent)
        player.startThread();
    if (reopen > 0)
        juce::Timer::callAfterDelay (1000 * reopen, [&]
        {
            window.clearContentComponent();
            window.setContentOwned (processor.createEditor(), true);
        });
    if (seconds > 0)
        juce::Timer::callAfterDelay (1000 * seconds, [] { juce::MessageManager::getInstance()->stopDispatchLoop(); });
    juce::MessageManager::getInstance()->runDispatchLoop();
    return 0;
}
