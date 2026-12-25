// Plays WAV files through presets and prints how loud each one is, to keep their levels even.
#include "NebulaProcessor.h"
#include "RandomSound.h"

#define DR_WAV_IMPLEMENTATION
#include <dr_wav.h>

namespace
{
struct Sound
{
    juce::AudioBuffer<float> audio;
    double sampleRate = 0.0;
};

struct Song final : juce::AudioPlayHead
{
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setBpm (100.0);
        info.setTimeSignature (TimeSignature { 4, 4 });
        info.setPpqPosition (quarters);
        info.setIsPlaying (true);
        return info;
    }
    double quarters = 0.0;
};

constexpr int longest = 20;   // seconds of each sound

Sound load (const juce::String& path)
{
    Sound s;
    unsigned channels = 0, rate = 0;
    drwav_uint64 frames = 0;
    if (float* data = drwav_open_file_and_read_pcm_frames_f32 (path.toRawUTF8(), &channels, &rate, &frames, nullptr))
    {
        s.sampleRate = rate;
        s.audio.setSize (2, static_cast<int> (juce::jmin (frames, static_cast<drwav_uint64> (longest) * rate)));
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < s.audio.getNumSamples(); ++i)
                s.audio.setSample (c, i, data[static_cast<unsigned> (i) * channels + (channels > 1 ? static_cast<unsigned> (c) : 0)]);
        drwav_free (data, nullptr);
    }
    return s;
}

// The K weighting of ITU-R BS.1770, without its gates: close to how loud a sound seems. In dB.
double loudness (const juce::AudioBuffer<float>& audio, double rate)
{
    double power = 0.0;
    for (int c = 0; c < audio.getNumChannels(); ++c)
    {
        juce::IIRFilter shelf, high;
        shelf.setCoefficients (juce::IIRCoefficients::makeHighShelf (rate, 1500.0, 0.707, 1.585f));
        high.setCoefficients (juce::IIRCoefficients::makeHighPass (rate, 38.0, 0.5));
        for (int i = 0; i < audio.getNumSamples(); ++i)
        {
            const double v = high.processSingleSampleRaw (shelf.processSingleSampleRaw (audio.getSample (c, i)));
            power += v * v;
        }
    }
    return 10.0 * std::log10 (power / audio.getNumSamples() + 1.0e-12);
}
}

int main (int argc, char** argv)
{
    if (argc < 3)
    {
        std::puts ("nebula-presets all|name.nebula|preset-name|random:count sound.wav [sound.wav ...] [--write folder]\n"
                   "Prints, for each sound, the loudness against the dry sound in dB, then the peak in dBFS.\n"
                   "--write also saves what is heard as WAV files.");
        return 1;
    }
    const juce::ScopedJuceInitialiser_GUI juce;
    std::vector<Sound> sounds;
    juce::StringArray names;
    juce::File folder;
    for (int i = 2; i < argc; ++i)
    {
        if (juce::String { argv[i] } == "--write" && i + 1 < argc)
        {
            folder = juce::File::getCurrentWorkingDirectory().getChildFile (argv[++i]);
            folder.createDirectory();
            continue;
        }
        sounds.push_back (load (argv[i]));
        names.add (juce::File::getCurrentWorkingDirectory().getChildFile (argv[i]).getFileNameWithoutExtension());
        if (sounds.back().audio.getNumSamples() == 0)
            return std::printf ("Cannot read %s\n", argv[i]), 1;
    }

    const juce::String wanted { argv[1] };
    std::vector<nebula::Preset> presets;
    if (const auto file = juce::File::getCurrentWorkingDirectory().getChildFile (wanted); file.existsAsFile())
    {
        if (auto preset = nebula::Preset::fromJson (file.loadFileAsString()))
            presets.push_back (*preset);
    }
    else if (wanted.startsWith ("random:"))
    {
        for (int i = 0; i < wanted.fromFirstOccurrenceOf (":", false, false).getIntValue(); ++i)
        {
            NebulaProcessor from;
            from.parameter (nebula::id::mix).setValueNotifyingHost (1.0f);
            from.parameter (nebula::id::sync).setValueNotifyingHost (static_cast<float> (i % 2));
            juce::Random random { static_cast<juce::int64> (static_cast<juce::uint64> (i + 1) * 0x5deece66d1234567u) };   // the first numbers of close seeds are alike
            presets.push_back (nebula::randomSound (from.capturePreset ({}, {}), from.locks, random));
            presets.back().name << " " << i;
        }
    }
    else
    {
        const nebula::PresetLibrary library;
        for (const auto& preset : library.presets())
            if (wanted == "all" || preset.name.equalsIgnoreCase (wanted))
                presets.push_back (preset);
    }
    if (presets.empty())
        return std::printf ("No preset called %s\n", argv[1]), 1;

    for (const auto& preset : presets)
    {
        std::printf ("%-24s", preset.name.toRawUTF8());
        double sum = 0.0;
        for (std::size_t s = 0; s < sounds.size(); ++s)
        {
            constexpr int block = 512;
            auto audio = sounds[s].audio;
            const double rate = sounds[s].sampleRate;
            NebulaProcessor processor;
            Song song;
            processor.loadPreset (preset);
            processor.setPlayHead (&song);
            processor.setPlayConfigDetails (2, 2, rate, block);
            processor.prepareToPlay (rate, block);
            juce::MidiBuffer midi;
            for (int from = 0; from < audio.getNumSamples(); from += block)
            {
                song.quarters = from / rate * 100.0 / 60.0;
                juce::AudioBuffer<float> part { audio.getArrayOfWritePointers(), 2, from, juce::jmin (block, audio.getNumSamples() - from) };
                processor.processBlock (part, midi);
            }
            const double difference = loudness (audio, rate) - loudness (sounds[s].audio, rate);
            sum += difference;
            std::printf ("  %+5.1f (%5.1f)", difference, juce::Decibels::gainToDecibels (audio.getMagnitude (0, audio.getNumSamples())));
            if (folder != juce::File {})
            {
                const auto out = folder.getChildFile (juce::File::createLegalFileName (preset.name + " - " + names[static_cast<int> (s)]) + ".wav");
                drwav_data_format format { drwav_container_riff, DR_WAVE_FORMAT_IEEE_FLOAT, 2, static_cast<drwav_uint32> (rate), 32 };
                drwav wav;
                if (drwav_init_file_write (&wav, out.getFullPathName().toRawUTF8(), &format, nullptr))
                {
                    for (int i = 0; i < audio.getNumSamples(); ++i)
                    {
                        const float frame[] { audio.getSample (0, i), audio.getSample (1, i) };
                        drwav_write_pcm_frames (&wav, 1, frame);
                    }
                    drwav_uninit (&wav);
                }
            }
        }
        std::printf ("  mean %+5.1f\n", sum / static_cast<double> (sounds.size()));
        std::fflush (stdout);
    }
    return 0;
}
