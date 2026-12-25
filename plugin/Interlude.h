#pragma once

#include "NebulaProcessor.h"

namespace nebula
{

// Nebula plays by itself for half a minute: five stems, the melody through a second Nebula of its own, which moves its own
// settings. The plugin around it is never touched, so nothing has to be put back afterwards, and the host sees nothing.
// The stems are not in the source and not under its licence: they are a file beside the plugin. Without it there is no interlude.
class Interlude final : private juce::Thread, private juce::AudioPlayHead
{
public:
    static juce::File& recordings();          // where the stems are. The tests choose another place.
    static bool exists();

    explicit Interlude (double sampleRate);   // starts reading the stems, which takes a second or two
    ~Interlude() override;
    bool isReady() const { return ready; }
    bool isReading() const { return isThreadRunning(); }

    // Times are in seconds of the music. 0 is the drop.
    static constexpr double lead = 1.2;       // it begins so long before
    static double impact();                   // the last one. From there on it fades by itself.
    double now() const { return shownTime; }

    // Window.
    NebulaProcessor& plugin() { return *second; }
    void start() { running = true; }
    // It has had enough: the music stops dead, then everything goes wild for some seconds, never louder than the music was.
    // It runs down, sulks and ends.
    void enrage() { enraged = true; }
    double anger() const { return shownAnger; }   // in seconds since then, negative before
    static constexpr double beat = 3.0 / 7.0, outburst = 2.0 * beat, exhaustion = 22.0 * beat, sulking = exhaustion + 1.1, calm = sulking + 1.9;
    void letGo (float seconds);               // fades out from where it is
    bool hasEnded() const { return ended; }
    // Sets everything as it is at this time. One control may be held by the mouse, and gives way by so much.
    void follow (double time, const juce::RangedAudioParameter* held = nullptr, float pull = 0.0f);

    bool melodyAlone = false;                 // to measure the levels in sections: the second Nebula without gains

    // Audio thread. Adds its sound.
    void add (juce::AudioBuffer<float>&, int channels, double sampleRate);

private:
    void rave (double time);
    void nextPiece (double time);
    float rageSample (int stem, int channel, int i) const;
    void run() override;
    juce::Optional<PositionInfo> getPosition() const override;

    static constexpr int mostSamples = 256, numStems = 5, melody = 4;
    const juce::File file;
    const double rate;
    std::unique_ptr<NebulaProcessor> second;
    std::array<juce::AudioBuffer<float>, numStems> stems;
    juce::AudioBuffer<float> wet;
    juce::MidiBuffer noMidi;
    std::atomic<bool> ready { false }, running { false }, enraged { false }, ended { false };
    std::atomic<double> shownTime { -lead };
    std::atomic<double> shownAnger { -1.0 };
    std::atomic<float> fadeSeconds { 0.0f };

    // Audio thread.
    juce::int64 at = 0;               // the next sample of the stems
    double lastLate = 0.0, late = 0.0;
    int lateLeft = 0;
    float level = 1.0f, wetGain = 1.0f;
    double heardTime = -lead;

    // The outburst: the stems cut into pieces. Each has its own place, speed and way to slow down.
    struct Piece { double at = 0.0, step = 1.0, slowing = 0.0; };
    Piece piece, pieceBefore;
    juce::int64 rageAt = -1;          // samples since it began
    int pieceLeft = 0, pieceLength = 0, pieceAge = 0;
    int repeats = 0;                  // of the same piece still to come
    double repeatFrom = 0.0, repeatStep = 1.0;
    juce::Random dice { 7 };
    struct Spot { double now, before; float share, level; };   // for each sample of a block
    std::array<Spot, mostSamples> spots {};
    float power = 0.0f, wetPower = 0.0f;
    std::array<std::array<float, 2>, 2> dull {};
};

} // namespace nebula
