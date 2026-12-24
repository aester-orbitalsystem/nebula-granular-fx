// Renders a WAV file through the grain engine, the way a DAW would feed it.

#include "GrainEngine.h"

#define DR_WAV_IMPLEMENTATION
#include <dr_wav.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

namespace
{
constexpr double never = 1.0e9;

const char* usage =
    "Usage: nebula-render input.wav output.wav [options]\n"
    "  --size ms          grain length (120)\n"
    "  --density n        overlapping grains (4)\n"
    "  --position ms      how far back grains start (200)\n"
    "  --pitch semitones  transposes the wet signal (0)\n"
    "  --texture 0..1     (0)\n"
    "  --mix 0..1         (1)\n"
    "  --shape -1..1      swell to attack (0)\n"
    "  --reverse 0..1     share of grains that read backwards (0)\n"
    "  --memory 0..1      how much of the grains is recorded again (0)\n"
    "  --stretch 0..0.9   0.5 = the reading point moves at half speed (0)\n"
    "  --stretch-ms ms    when it returns to the present (2000), or with --bpm: --stretch-note n (1 BAR)\n"
    "  --bpm tempo        turns SYNC on; the song starts with the file. SYNC uses these notes\n"
    "                     instead of --size, --density and --position:\n"
    "  --size-note n      1/64 to 1/2, with D for dotted or T for triplet, 1 BAR, 2 BARS, 4 BARS (1/8)\n"
    "  --density-note n   one grain every n (1/8)\n"
    "  --position-note n  (1/4), or 0\n"
    "  --lfo-target 0..19  off, size, density, position, texture, mix, reach, wander,\n"
    "                     shape, reverse, memory, stretch, radius, gap, glow, diffuse, tint, flow, swell, waves (0)\n"
    "  --lfo-shape 0..23  sine, triangle, ramp up, ramp down, square, then as in the plugin (0)\n"
    "  --lfo-rate Hz      (0.5), or with --bpm: --lfo-note n (1 BAR)\n"
    "  --lfo-depth -1..1  (0.5)\n"
    "  --drift-reach ms   turns DRIFT on: how far past --position it goes (0 = off), or with --bpm:\n"
    "                     --drift-reach-note n (1/4), with any --drift-reach above 0\n"
    "  --drift-rate Hz    (0.1), or with --bpm: --drift-rate-note n (2 BARS)\n"
    "  --drift-wander 0..1  (0.5)\n"
    "  --drift-reverse 0..1 (0)\n"
    "  --orbit-radius 0..1  turns ORBIT on, instead of DRIFT (off)\n"
    "  --orbit-rate Hz    (0.1), or with --bpm: --orbit-rate-note n (2 BARS)\n"
    "  --orbit-gap ms     (250), or with --bpm: --orbit-gap-note n (1/8), or 0\n"
    "  --orbit-resonance 0..2  1:1:1, 1:2:4, 2:3:4 (1)\n"
    "  --orbit-together 0..1   with --bpm, all three play on every line (0)\n"
    "  --halo-glow 0..1   turns HALO on (off)\n"
    "  --halo-diffuse 0..1  (0.15)\n"
    "  --halo-bloom ms    (2000), or with --bpm: --halo-bloom-note n (1 BAR)\n"
    "  --halo-tint -1..1  (0)\n"
    "  --tide-flow ms     turns TIDE on (off), or with --bpm: --tide-flow-note n (1/8), or 0\n"
    "  --tide-rate Hz     (0.15), or with --bpm: --tide-rate-note n (2 BARS)\n"
    "  --tide-swell 0..1  (0.4)\n"
    "  --tide-waves 0.5..4  (1)\n"
    "  --spread 0..1, --jitter 0..1, --range MS  parts of TEXTURE on their own (0)\n"
    "  --roam 0..1  the place where grains read moves by itself (0)\n"
    "  --width 0..2, --pan -1..1, --mono-low HZ  the stereo image (1, 0, off)\n"
    "  --clean-low HZ   leaves the input alone below this, at any mix (off)\n"
    "  --in GAIN, --out GAIN (1)\n"
    "  --after-expose 0..1  turns AFTERIMAGE on (off)\n"
    "  --after-rate Hz    (1.1), or with --bpm: --after-rate-note n (1/4D)\n"
    "  --after-linger ms  (10000), or with --bpm: --after-linger-note n (4 BARS)\n"
    "  --after-blur 0..1  (0.6)\n"
    "  --freeze-at s      when FREEZE turns on, in seconds\n"
    "  --freeze-loops     1 = repeat what was played last instead of holding one moment\n"
    "  --freeze-start     FREEZE waits for the next line of this many quarter notes, 0 = at once\n"
    "  --freeze-length    how much it repeats, in quarter notes\n"
    "  --release-at s     when it turns off again\n"
    "  --seed n           random sequence (1)\n"
    "  --block samples    buffer size to simulate (512)\n"
    "  --tail seconds     silence added after the input (2)\n";

int fail (const std::string& message)
{
    std::fprintf (stderr, "%s\n%s", message.c_str(), usage);
    return 1;
}
}

int main (int argc, char** argv)
{
    std::map<std::string, double> options {
        { "--size", 120 }, { "--density", 4 }, { "--position", 200 }, { "--pitch", 0 }, { "--texture", 0 },
        { "--mix", 1 }, { "--bpm", 0 },
        { "--shape", 0 }, { "--reverse", 0 }, { "--memory", 0 }, { "--stretch", 0 }, { "--stretch-ms", 2000 },
        { "--drift-reach", 0 }, { "--drift-rate", 0.1 }, { "--drift-wander", 0.5 }, { "--drift-reverse", 0 },
        { "--orbit-radius", -1 }, { "--orbit-rate", 0.1 }, { "--orbit-gap", 250 }, { "--orbit-resonance", 1 }, { "--orbit-together", 0 },
        { "--halo-glow", -1 }, { "--halo-diffuse", 0.15 }, { "--halo-bloom", 2000 }, { "--halo-tint", 0 },
        { "--tide-flow", -1 }, { "--tide-rate", 0.15 }, { "--tide-swell", 0.4 }, { "--tide-waves", 1 },
        { "--spread", 0 }, { "--jitter", 0 }, { "--range", 0 }, { "--roam", 0 }, { "--width", 1 }, { "--pan", 0 }, { "--mono-low", 0 }, { "--clean-low", 0 }, { "--in", 1 }, { "--out", 1 }, { "--after-expose", -1 }, { "--after-rate", 1.1 }, { "--after-linger", 10000 }, { "--after-blur", 0.6 },
        { "--lfo-target", 0 }, { "--lfo-shape", 0 }, { "--lfo-rate", 0.5 }, { "--lfo-depth", 0.5 }, { "--freeze-at", never }, { "--release-at", never }, { "--freeze-loops", 0 }, { "--freeze-start", 0 }, { "--freeze-length", 4 }, { "--seed", 1 }, { "--block", 512 }, { "--tail", 2 }
    };
    nebula::EngineParams params;
    const std::map<std::string, nebula::NoteLength*> notes {
        { "--size-note", &params.sizeNote }, { "--density-note", &params.densityNote }, { "--position-note", &params.positionNote },
        { "--lfo-note", &params.lfos[0].rateNote }, { "--stretch-note", &params.stretchNote }, { "--drift-reach-note", &params.drift.reachNote }, { "--drift-rate-note", &params.drift.rateNote },
        { "--orbit-rate-note", &params.orbit.rateNote }, { "--orbit-gap-note", &params.orbit.gapNote },
        { "--halo-bloom-note", &params.halo.bloomNote },
        { "--tide-flow-note", &params.tide.flowNote }, { "--tide-rate-note", &params.tide.rateNote },
        { "--after-rate-note", &params.afterimage.rateNote }, { "--after-linger-note", &params.afterimage.lingerNote }
    };
    if (argc < 3)
        return fail ("An input and an output file are needed.");
    for (int i = 3; i < argc; i += 2)
    {
        if (const auto note = notes.find (argv[i]); note != notes.end() && i + 1 < argc)
        {
            const std::string wanted = argv[i + 1];
            const auto division = std::find_if (nebula::noteDivisions.begin(), nebula::noteDivisions.end(),
                                                [&] (const auto& d) { return wanted == d.name; });
            if (division != nebula::noteDivisions.end())
                *note->second = division->length;
            else if (wanted == "0" && (note->first == "--position-note" || note->first == "--orbit-gap-note" || note->first == "--tide-flow-note"))
                *note->second = {};
            else
                return fail ("Not a note length: " + wanted);
            continue;
        }
        const auto option = options.find (argv[i]);
        if (option == options.end())
            return fail (std::string ("Unknown option: ") + argv[i]);
        if (i + 1 >= argc)
            return fail (std::string ("Missing value for ") + argv[i]);
        char* end = nullptr;
        option->second = std::strtod (argv[i + 1], &end);
        if (end == argv[i + 1] || *end != 0 || ! std::isfinite (option->second))
            return fail (std::string ("Not a number: ") + argv[i + 1]);
    }
    if (options["--block"] < 1 || options["--tail"] < 0 || options["--seed"] < 0)
        return fail ("--block must be at least 1, and --tail and --seed cannot be negative.");

    unsigned int channels = 0, sampleRate = 0;
    drwav_uint64 frames = 0;
    float* interleaved = drwav_open_file_and_read_pcm_frames_f32 (argv[1], &channels, &sampleRate, &frames, nullptr);
    if (interleaved == nullptr)
        return fail (std::string ("Could not read ") + argv[1]);

    nebula::GrainEngine engine;
    engine.prepare ({ .sampleRate = static_cast<double> (sampleRate) });
    // The file starts where the input does, without the latency of the engine.
    const auto late = static_cast<std::size_t> (engine.latency());
    const auto total = static_cast<std::size_t> (frames) + static_cast<std::size_t> (options["--tail"] * sampleRate);
    std::vector<float> left (total + late), right (total + late);
    for (std::size_t i = 0; i < frames; ++i)
    {
        left[i] = interleaved[i * channels];
        right[i] = interleaved[i * channels + (channels > 1 ? 1 : 0)];
    }
    drwav_free (interleaved, nullptr);

    params.sizeMs = static_cast<float> (options["--size"]);
    params.density = static_cast<float> (options["--density"]);
    params.positionMs = static_cast<float> (options["--position"]);
    params.pitchSemitones = static_cast<float> (options["--pitch"]);
    params.texture = static_cast<float> (options["--texture"]);
    params.mix = static_cast<float> (options["--mix"]);
    params.sync = options["--bpm"] > 0;
    params.spread = static_cast<float> (options["--spread"]);
    params.jitter = static_cast<float> (options["--jitter"]);
    params.rangeMs = static_cast<float> (options["--range"]);
    params.roam = static_cast<float> (options["--roam"]);
    params.width = static_cast<float> (options["--width"]);
    params.pan = static_cast<float> (options["--pan"]);
    params.monoLowHz = static_cast<float> (options["--mono-low"]);
    params.cleanLowHz = static_cast<float> (options["--clean-low"]);
    params.inGain = static_cast<float> (options["--in"]);
    params.outGain = static_cast<float> (options["--out"]);
    params.shape = static_cast<float> (options["--shape"]);
    params.reverse = static_cast<float> (options["--reverse"]);
    params.memory = static_cast<float> (options["--memory"]);
    params.stretch = static_cast<float> (options["--stretch"]);
    params.stretchMs = static_cast<float> (options["--stretch-ms"]);
    params.algorithm = options["--drift-reach"] > 0 ? nebula::Algorithm::drift : nebula::Algorithm::off;
    params.drift.reachMs = static_cast<float> (options["--drift-reach"]);
    params.drift.rateHz = static_cast<float> (options["--drift-rate"]);
    params.drift.wander = static_cast<float> (options["--drift-wander"]);
    params.drift.reverse = options["--drift-reverse"] >= 0.5;
    if (options["--orbit-radius"] >= 0)
        params.algorithm = nebula::Algorithm::orbit;
    params.orbit.radius = static_cast<float> (options["--orbit-radius"]);
    params.orbit.rateHz = static_cast<float> (options["--orbit-rate"]);
    params.orbit.gapMs = static_cast<float> (options["--orbit-gap"]);
    params.orbit.resonance = static_cast<nebula::Resonance> (std::clamp (static_cast<int> (options["--orbit-resonance"]), 0, 2));
    params.orbit.together = options["--orbit-together"] >= 0.5;
    if (options["--halo-glow"] >= 0)
        params.algorithm = nebula::Algorithm::halo;
    params.halo.glow = static_cast<float> (options["--halo-glow"]);
    params.halo.diffuse = static_cast<float> (options["--halo-diffuse"]);
    params.halo.bloomMs = static_cast<float> (options["--halo-bloom"]);
    params.halo.tint = static_cast<float> (options["--halo-tint"]);
    if (options["--tide-flow"] >= 0)
        params.algorithm = nebula::Algorithm::tide;
    params.tide.flowMs = static_cast<float> (options["--tide-flow"]);
    params.tide.rateHz = static_cast<float> (options["--tide-rate"]);
    params.tide.swell = static_cast<float> (options["--tide-swell"]);
    params.tide.waves = static_cast<float> (options["--tide-waves"]);
    if (options["--after-expose"] >= 0)
        params.algorithm = nebula::Algorithm::afterimage;
    params.afterimage.expose = static_cast<float> (std::max (0.0, options["--after-expose"]));
    params.afterimage.rateHz = static_cast<float> (options["--after-rate"]);
    params.afterimage.lingerMs = static_cast<float> (options["--after-linger"]);
    params.afterimage.blur = static_cast<float> (options["--after-blur"]);
    params.lfos[0].target = static_cast<nebula::ModTarget> (std::clamp (static_cast<int> (options["--lfo-target"]), 0, static_cast<int> (nebula::numModTargets) - 1));
    params.lfos[0].shape = static_cast<nebula::LfoShape> (std::clamp (static_cast<int> (options["--lfo-shape"]), 0, nebula::numLfoShapes - 1));
    params.lfos[0].rateHz = static_cast<float> (options["--lfo-rate"]);
    params.lfos[0].depth = static_cast<float> (options["--lfo-depth"]);
    engine.setParams (params);
    engine.prepare ({ .sampleRate = static_cast<double> (sampleRate),
                      .seed = static_cast<std::uint64_t> (options["--seed"]) });

    const auto begin = std::chrono::steady_clock::now();
    const auto block = static_cast<std::size_t> (options["--block"]);
    for (std::size_t pos = 0; pos < total + late; pos += block)
    {
        const double time = static_cast<double> (pos) / sampleRate;
        params.freezeLoops = options["--freeze-loops"] > 0.5;
        params.freezeStart = { .quarters = options["--freeze-start"] };
        params.freezeLength = { .quarters = options["--freeze-length"] };
        params.freeze = time >= options["--freeze-at"] && time < options["--release-at"];
        engine.setParams (params);
        engine.setTransport ({ .bpm = options["--bpm"], .playing = params.sync, .position = time * options["--bpm"] / 60.0 });
        float* io[] { left.data() + pos, right.data() + pos };
        engine.process (io, 2, io, 2, static_cast<int> (std::min (block, total + late - pos)));
    }
    const double seconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - begin).count();

    std::vector<float> out (total * 2);
    float peak = 0.0f;
    for (std::size_t i = 0; i < total; ++i)
    {
        out[2 * i] = left[i + late];
        out[2 * i + 1] = right[i + late];
        peak = std::max ({ peak, std::abs (out[2 * i]), std::abs (out[2 * i + 1]) });
    }

    drwav_data_format format {};
    format.container = drwav_container_riff;
    format.format = DR_WAVE_FORMAT_IEEE_FLOAT;
    format.channels = 2;
    format.sampleRate = sampleRate;
    format.bitsPerSample = 32;
    drwav wav;
    if (! drwav_init_file_write (&wav, argv[2], &format, nullptr))
        return fail (std::string ("Could not write ") + argv[2]);
    const auto writtenFrames = drwav_write_pcm_frames (&wav, total, out.data());
    drwav_uninit (&wav);
    if (writtenFrames != total)
        return fail (std::string ("Could not finish writing ") + argv[2]);

    std::printf ("%s: %llu grains, peak %.1f dBFS, %.2f%% of one core\n", argv[2],
                 static_cast<unsigned long long> (engine.grainsStarted()),
                 20.0 * std::log10 (std::max (peak, 1.0e-9f)),
                 100.0 * seconds * sampleRate / static_cast<double> (total));
    return 0;
}
