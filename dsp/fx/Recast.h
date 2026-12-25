#pragma once

#include "FxParams.h"
#include "SpectralLine.h"
#include "SteadyLines.h"

namespace nebula::fx
{

// RECAST: finds the notes in the sound and plays them again with another matter, at their true pitch and with the
// rhythm of the sound itself.
class RecastLine : public SpectralLine<RecastLine>
{
public:
    void prepare (double sampleRate);
    void set (const FxValues::Recast& v) { wanted = v; }
    void advance();   // every interval samples
    void process (const float* inLeft, const float* inRight, float* outLeft, float* outRight, int numSamples);
    void report (FxNow&) const;

    // How late the sound leaves: the notes of a moment are only sure once four more spectra have confirmed them, and the
    // long windows that tell low notes apart see further ahead.
    int latency() const { return 6 * hop + later; }
    int softStart() const { return size; }
    double seconds() const { return static_cast<double> (size + latency()) / rate; }

private:
    friend class SpectralLine<RecastLine>;
    template <typename, int> friend class LineSwitch;

    static constexpr int lowestNote = 21, numNotes = 76;      // MIDI, one voice for each semitone
    static constexpr int numMatters = 4;
    static constexpr int numSpectra = 9, middle = numSpectra / 2;
    static constexpr std::size_t mostPeaks = 96;
    static constexpr float silentLine = 1.0e-10f, faintestLine = 1.0e-5f;   // of power

    struct Peak { float hz, power, root; };                   // of what no note has taken yet
    struct Heard { float level = 0.0f, hz = 0.0f; };          // of one note in one spectrum
    using Notes = std::array<Heard, static_cast<std::size_t> (numNotes)>;

    // A value that moves evenly up to the next call of advance.
    struct Glide
    {
        float now = 0.0f, step = 0.0f;
        void aim (float target, int samples = interval) { step = (target - now) / static_cast<float> (samples); }
        void jump (float target) { now = target; step = 0.0f; }
        float next() { return now += step; }
    };

    struct Voice
    {
        bool sounds = false, isPassedOn = false;  // the second: its note rings out, but another plays it now
        float level = 0.0f, hz = 0.0f;            // at the end of this hop
        Glide left, right;                        // how loud on each side
        struct { const float* saw = nullptr; const float* square = nullptr; } waves;   // of its note
        Glide loudness, pitch;                    // the pitch in cycles a sample
        int quietFor = 1000;                      // spectra
        std::array<double, 2> phase {};           // cycles, up to 2
        std::array<Glide, 2> sway {};             // of the organ, in cycles
        std::array<Glide, 3> softener {};         // of the saw and the square
        std::array<float, 2> first {}, second {};
    };

    void shapeSpectrum();
    void forget();
    void measure (int, int from, int to);
    void collectPeaks (int, int from, int to);
    void takeLong (int band, int, int) { steady.take (band, time - time % hop - later - size / 2); }
    void transformLong (int pass, int from, int to) { steady.transform (pass / 100, pass % 100, from, to); }
    void findLines (int, int, int) { steady.find (std::max (silentLine, loudest * faintestLine)); }
    void separateLows (int, int, int);
    bool isRepeated (const SteadyLines::Line&) const;
    void findNote (int, int from, int to);
    void keepNotes (int, int, int);
    bool isTuned() const { return wanted.scale != Scale::off; }
    bool isInScale (std::size_t note) const;
    std::size_t placeInScale (float hz) const;                // which note plays this pitch
    int timesHeard (std::size_t note, int newestSpectra = numSpectra) const;
    void followPartials();
    bool isMasked (std::size_t note, float byHz) const;
    bool isEnding (std::size_t note) const;
    void passVoicesOn (const Notes& now);
    std::array<float, 2> sidesOf (std::size_t note) const;    // left and right

    void nextNotes();
    void showNotes();
    void listenToRhythm();
    void aimMatter();
    float aimVoices();                                        // tells the power of all of them together
    void aimLevel (float power);
    double sourceEnergy() const;
    void shareGlides (int numSamples);
    void play (Voice&, int numSamples);
    void makeWaves();

    FxValues::Recast wanted {};

    // The spectrum that is worked on.
    int lastBin = 0;
    float loudest = 0.0f, peakPower = 0.0f;                   // levels squared
    std::vector<float> power;
    std::vector<Peak> peaks, separated;
    SteadyLines steady;
    std::vector<float> lineLevels;                            // squared, of the lines of steady, in this very moment
    int notesLeft = 0;
    Notes finding {};

    // The last spectra, and the voices that play the one in the middle.
    std::array<Notes, static_cast<std::size_t> (numSpectra)> spectra {};
    std::size_t newest = 0;
    struct Partials { float hz = 0.0f; std::array<float, 4> power {}; bool isStill = false; };
    std::array<Partials, static_cast<std::size_t> (numNotes)> partials {};   // of each note, with a scale
    std::array<Voice, static_cast<std::size_t> (numNotes)> voices {};
    std::array<int, static_cast<std::size_t> (mostNotes)> shown {};   // which voices are in the picture, -1 for none

    // The rhythm of the sound: its level, and how freshly it was struck.
    std::vector<float> energies, levelWindow;                 // of every interval, a ring
    double quick = 0.0, slow = 0.0;
    float struck = 0.0f, softStruck = 0.0f;
    double quickShare = 0.0, slowShare = 0.0;
    float struckFall = 0.0f, struckShare = 0.0f;
    float riseShare = 0.0f, fallShare = 0.0f, loudestFall = 0.0f;

    std::array<Glide, static_cast<std::size_t> (numMatters)> shares {};
    Glide direct, wet, gain, overtone, highs, detune;
    float cut = 1.0f;                                         // of the saw and the square, in overtones
    bool isFirst = true;
    double swayTime = 0.0;                                    // cycles
    double compared = 0.0;                                    // seconds of sound
    LevelMatch match;

    // One cycle, or two for the organ, with the first sample again at the end.
    std::vector<float> sineWave, organLows, organHighs, sawPowers, squarePowers;
    std::vector<std::vector<float>> sawWaves, squareWaves;    // by the number of overtones

    // For the samples up to the next call of advance.
    template <typename T> using Block = std::array<T, static_cast<std::size_t> (interval)>;
    struct Shared
    {
        std::array<Block<double>, 2> pace {};                 // of the phase on each side, for the detune
        std::array<Block<float>, static_cast<std::size_t> (numMatters)> share {};
        Block<float> over {}, top {};
    };
    Shared shared;
    std::array<bool, static_cast<std::size_t> (numMatters)> heardMatters {};
    Block<float> mixLeft {}, mixRight {};
};

class Recast
{
public:
    void prepare (double sampleRate);
    void start (const FxValues::Recast& v) { lines.start (v.on ? 0 : Lines::through); }   // the first values, without a blend
    void advance (const FxValues::Recast&);                                                // every interval samples
    void process (float* left, float* right, int numSamples) { lines.process (left, right, numSamples); }
    void report (FxNow&) const;

    int latency() const { return lines.latency(); }
    double tailSeconds() const { return lines.lineSeconds(); }

private:
    using Lines = LineSwitch<RecastLine, 1>;
    Lines lines;
};

} // namespace nebula::fx
