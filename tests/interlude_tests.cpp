#include "Interlude.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <vector>

using nebula::Interlude;

namespace
{
constexpr int block = 512;

struct Played { std::vector<float> samples; bool stateKept = false; double seconds = 0.0; };

// The music by itself, over silence. It is enraged and let go at these times.
Played play (double enragedAt, double letGoAt, bool inExport = false)
{
    NebulaProcessor p;
    p.setPlayConfigDetails (2, 2, 48000.0, block);
    p.parameter (nebula::id::texture).setValueNotifyingHost (0.7f);
    p.parameter (nebula::id::algorithm).setValueNotifyingHost (0.4f);
    p.prepareToPlay (48000.0, block);
    p.setNonRealtime (inExport);
    juce::MemoryBlock before, after;
    p.getStateInformation (before);
    auto& music = p.beginInterlude();
    for (int i = 0; i < 2000 && ! music.isReady(); ++i)
        juce::Thread::sleep (5);
    music.start();
    Played out;
    juce::AudioBuffer<float> audio { 2, block };
    juce::MidiBuffer midi;
    bool wasLetGo = false;
    for (int k = 0; k < (inExport ? 200 : 6000) && ! music.hasEnded(); ++k)
    {
        audio.clear();
        const double now = k * block / 48000.0;
        if (now >= enragedAt)
            music.enrage();
        if (now >= letGoAt && ! wasLetGo)
        {
            wasLetGo = true;
            music.letGo (0.03f);
        }
        music.follow (music.now());
        p.processBlock (audio, midi);
        for (int i = 0; i < block; ++i)
            out.samples.push_back (std::max (std::abs (audio.getSample (0, i)), std::abs (audio.getSample (1, i))));
    }
    p.endInterlude();
    p.getStateInformation (after);
    out.stateKept = before == after;
    out.seconds = static_cast<double> (out.samples.size()) / 48000.0;
    return out;
}

float peak (const std::vector<float>& s) { return s.empty() ? 0.0f : *std::max_element (s.begin(), s.end()); }

// The loudest second.
double loudest (const std::vector<float>& s, double from, double to)
{
    double most = 0.0, sum = 0.0;
    const auto start = static_cast<std::size_t> (from * 48000.0), end = std::min (s.size(), static_cast<std::size_t> (to * 48000.0));
    for (std::size_t i = start; i < end; ++i)
    {
        sum += s[i] * s[i];
        if (i >= start + 48000)
            sum -= s[i - 48000] * s[i - 48000];
        most = std::max (most, sum / 48000.0);
    }
    return std::sqrt (most);
}
}

TEST_CASE ("the interlude leaves the settings alone, and its outburst is no louder than its music")
{
    if (! Interlude::exists())
        return;   // built without its recordings
    const auto usual = play (99.0, 99.0), angry = play (12.0, 99.0);
    CHECK (usual.stateKept);
    CHECK (angry.stateKept);
    CHECK (usual.seconds == doctest::Approx (36.2).epsilon (0.02));
    CHECK (angry.seconds == doctest::Approx (12.0 + Interlude::calm).epsilon (0.02));
    CHECK (peak (usual.samples) < 1.0f);
    CHECK (peak (angry.samples) <= peak (usual.samples));
    CHECK (loudest (angry.samples, 12.0, 25.0) > 0.05);
    CHECK (loudest (angry.samples, 12.0, 25.0) <= loudest (usual.samples, 0.0, 36.0));
}

TEST_CASE ("the interlude stops at once when it is let go, and stays out of an export")
{
    if (! Interlude::exists())
        return;
    const auto stopped = play (4.0, 8.0);
    CHECK (stopped.stateKept);
    CHECK (stopped.seconds < 8.1);
    CHECK (peak (play (99.0, 99.0, true).samples) == doctest::Approx (0.0f));
}
