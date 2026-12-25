#pragma once

#include "../spectrum/SplitFourier.h"
#include "../spectrum/SplitWork.h"

#include <array>
#include <cstdint>
#include <vector>

namespace nebula
{

// Transposes a whole sound and leaves its timbre in place: the notes move, the balance of lows and highs stays.
//
// It stretches the sound in time, then reads it back faster or slower. The stretching turns the phase of every
// frequency so that it goes on both from the moment before and from its neighbours, the loudest first ("Phase Vocoder
// Done Right", Prusa and Holighaus, 2017). Long windows tell low notes apart, short ones keep attacks sharp: the
// window gets shorter as the frequency rises, and one single phase calculation runs through all of them.
//
// The delay is always the same, whatever the interval, and the output does not depend on how the audio is split.
class TimbreTranspose
{
public:
    static constexpr float mostSemitones = 12.0f;

    void prepare (double sampleRate);
    void reset();
    void setSemitones (float semitones);
    // The two outputs may not be the inputs.
    void process (const float* left, const float* right, float* outLeft, float* outRight, int numSamples);

    int latency() const { return delay; }
    int longestWindow() const { return bands[0].length; }

private:
    using Complex = SplitFourier::Complex;
    using Stereo = std::array<std::vector<float>, 2>;
    static constexpr std::size_t numBands = 4;

    // One length of window, and the part of the spectrum that uses it.
    struct Band
    {
        SplitFourier fourier;
        int length = 0, span = 0;      // the window in samples, and the power of two it fits into
        int apart = 1, size = 0;       // the samples used are this far apart, and so many
        double hzPerBin = 0.0;
        int first = 0, last = 0;       // the bins whose phase is worked out here
        int lowest = 0;                // from here to first, the band below has worked it out
        int firstNode = 0;
        int finer = 1;                 // bins of the band below in one of this one
        std::vector<float> window, share, filter;
        int halfFilter = 0;
        std::array<std::vector<Complex>, 2> now, before;
        Stereo sum;                    // the stretched sound, still adding up
        std::vector<float> windows;    // the windows adding up
    };

    // A bin of the band that decides on its phase. From the lowest frequency to the highest.
    struct Node
    {
        int band = 0, bin = 0;
        double hz = 0.0;
    };

    struct Step
    {
        float power;
        int node;
        bool isNow;     // goes on to the neighbours, or else from the moment before
        bool operator< (const Step& other) const { return power < other.power; }
    };

    // Between two spectra the reading speed moves evenly from the last to this one.
    struct Stretch
    {
        std::int64_t from = 0;          // sample of the input
        double at = 0.0;                // the place in the stretched sound
        double speed = 1.0, change = 0.0;
        int length = 0;
    };

    void beginFrame();
    void takeFrame (int band, int from, int to);
    void transform (int which, int from, int to);
    void separate (int band, int from, int to);
    void measure (int, int from, int to);
    void findTimbre (int, int from, int to);
    void keepTimbre (int, int from, int to);
    void startPhases (int, int from, int to);
    void spreadPhases (int, int from, int to);
    void turn (int, int from, int to);
    void join (int band, int from, int to);
    void addFrame (int band, int from, int to);
    void finish (int, int from, int to);

    float fromBefore (int node) const;
    float toNext (int node) const;
    template <typename Value> double between (const std::vector<Value>& curve, double hz) const;
    double energyAround (double hz) const;
    void push (Step);

    double rate = 48000.0;
    double wantedSpeed = 1.0;
    int delay = 0, half = 0, longestHop = 0;
    std::array<Band, numBands> bands;
    std::vector<Node> nodes;
    SplitWork<TimbreTranspose> work;

    Stereo input, ready;
    std::size_t inputMask = 0, summingMask = 0, stretchedMask = 0;
    std::int64_t time = 0;             // samples of the input so far

    std::int64_t frameAt = 0;          // the middle of the frame being worked on
    std::int64_t placed = 0;           // the same in the stretched sound
    std::int64_t finished = 0;         // the stretched sound is ready up to here
    double place = 0.0, speed = 1.0;
    int hop = 0, stretchedHop = 0, sinceFrame = 0, nextHop = 0;
    bool isFirst = true;

    std::vector<Stretch> stretches;
    std::size_t newest = 0, reading = 0;

    std::vector<float> power, powerBefore, phase, phaseBefore, gain;
    std::vector<double> energy;        // adding up from the lowest node
    std::vector<double> timbre;        // power per hertz around each node
    std::vector<double> fall;          // how far it may fall from one node to the next
    std::vector<unsigned char> isDone;
    std::vector<Complex> rotation;
    std::vector<Step> steps;
    std::array<std::vector<float>, 4> scratch;
    int left = 0;
    float loudest = 0.0f, makeUp = 1.0f;

    std::vector<float> reader;         // the kernel that reads between two samples
};

} // namespace nebula
