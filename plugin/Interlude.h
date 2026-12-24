#pragma once

#include "NebulaProcessor.h"

namespace nebula
{

// Nebula plays by itself for half a minute: five stems, the melody through a second Nebula of its own, which moves its own
// settings. The plugin around it is never touched, so nothing has to be put back afterwards, and the host sees nothing.
// The stems are not in the source. A build that is not given their file has no interlude.
class Interlude final : private juce::Thread, private juce::AudioPlayHead
{
public:
    static bool exists();

    explicit Interlude (double sampleRate);   // starts reading the stems, which takes a second or two
    ~Interlude() override;
    bool isReady() const { return ready; }

    // Times are in seconds of the music. 0 is the drop.
    static constexpr double lead = 1.2;       // it begins so long before
    static double impact();                   // the last one. From there on it fades by itself.
    double now() const { return shownTime; }

    // Window.
    NebulaProcessor& plugin() { return *second; }
    void start() { running = true; }
    void hurry() { hurried = true; }          // on to the last impact, at the next bar
    bool isHurried() const { return hurried; }
    void letGo (float seconds);               // fades out from where it is
    bool hasEnded() const { return ended; }
    // Sets everything as it is at this time. One control may be held by the mouse, and gives way by so much.
    void follow (double time, const juce::RangedAudioParameter* held = nullptr, float pull = 0.0f);

    bool melodyAlone = false;                 // to measure the levels in sections: the second Nebula without gains

    // Audio thread. Adds its sound.
    void add (juce::AudioBuffer<float>&, int channels, double sampleRate);

private:
    void run() override;
    juce::Optional<PositionInfo> getPosition() const override;

    static constexpr int mostSamples = 256, numStems = 5, melody = 4;
    const double rate;
    std::unique_ptr<NebulaProcessor> second;
    std::array<juce::AudioBuffer<float>, numStems> stems;
    juce::AudioBuffer<float> wet;
    juce::MidiBuffer noMidi;
    std::atomic<bool> ready { false }, running { false }, hurried { false }, ended { false };
    std::atomic<double> shownTime { -lead };
    std::atomic<float> fadeSeconds { 0.0f };

    // Audio thread.
    juce::int64 at = 0;               // the next sample of the stems
    juce::int64 leaving = -1;         // where it was before a jump, while that still fades
    int left = 0;                     // samples of that fade to come
    double lastLate = 0.0, late = 0.0;
    int lateLeft = 0;
    float level = 1.0f, wetGain = 1.0f;
    double heardTime = -lead;
};

} // namespace nebula
