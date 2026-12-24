#pragma once

#include "../core/CaptureBuffer.h"
#include "../fx/BandMeter.h"
#include "../scheduler/NoteDivision.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

namespace nebula
{

struct AfterimageParams
{
    float expose = 0.68f;               // 0 to 1: how strong the images are. At 0 there are none
    float rateHz = 1.1f;                // images per second, in FREE
    float lingerMs = 10000.0f;          // how long an image is clearly heard, on average, in FREE
    float blur = 0.6f;                  // 0 to 1: how much an image dissolves as it ages
    NoteLength rateNote { .quarters = 1.5 };    // these two replace rateHz and lingerMs in SYNC
    NoteLength lingerNote { .bars = 4.0 };
};

namespace afterimage
{
inline constexpr int mostImages = 8;

// What the window draws.
struct Picture
{
    float pan = 0.0f;     // -1 = left, 1 = right
    float level = 0.0f;   // 1 when it is taken, then down to 0
    float blur = 0.0f;    // 0 to 1
    float number = 0.0f;  // stays with the image
};
using Pictures = std::array<Picture, mostImages>;
using Forms = std::array<fx::Bands, mostImages>;   // the sound of each image: the level of every band, in dB
}

// AFTERIMAGE: takes an image of the sound at a steady pace, a short moment that its own grains keep playing.
// Images pile up. Each has its own place, fades at its own pace, and turns darker and less clear on the way.
// They step back while there is playing and come forward in the gaps.
class AfterimageMixer
{
public:
    static constexpr int interval = 64;   // samples between two calls of advance

    struct Settings
    {
        bool on = false;               // when it turns off, everything fades quickly
        float expose = 0.0f, blur = 0.0f;
        double secondsBetween = 1.0;   // only keeps the level even
        double lingerSeconds = 10.0;
        double grainSeconds = 0.2;     // used within limits
    };
    struct StartedGrain { std::int64_t start; float pan; };

    void prepare (double sampleRate);
    void reset();
    void set (const Settings&);

    // Call at fixed samples. The source is recorded up to "now", and images only show it up to "heard". A new number
    // takes an image and decides its place and pace. While holding, no image is taken and none fades.
    void advance (const CaptureBuffer& source, std::int64_t now, std::int64_t heard, std::int64_t number, bool holding);

    // Adds the images to the grains, in place. Call for at most the samples up to the next advance.
    void process (float* left, float* right, int numSamples);

    double tailSeconds() const;
    afterimage::Pictures pictures() const;
    // In the order of pictures(). Measures at most one image a call, so it does not cost much at once.
    const afterimage::Forms& forms();
    const StartedGrain* startedGrain() const { return hasStarted ? &lastStarted : nullptr; }   // by the last advance

private:
    static constexpr int numSlots = afterimage::mostImages + 3;   // replaced images need a moment to end
    static constexpr int overlap = 4;
    static constexpr int voicesPerImage = 2 * overlap + 2;        // enough while the grains get shorter

    struct Voice
    {
        int start = 0, length = 0;
        int age = -1;   // or -1 when silent
        float gain = 0.0f;
    };

    struct Image
    {
        bool used = false, ending = false;
        int copied = 0;            // frames so far; it starts to play when all are there
        std::int64_t from = 0;
        std::vector<float> left, right;
        bool isMeasured = false;
        fx::Bands form = fx::noBands;
        float level = 0.0f;
        float progress = 0.0f;     // 1 when it is as blurred as it gets
        float pace = 1.0f;
        float pan = 0.0f;
        float alike = 1.0f;        // how well its grains go on from each other
        int untilGrain = 0;
        int last = -1;             // what the last grain reads, and how long ago it began
        int sinceLast = 0;
        std::uint64_t seed = 0, grains = 0;
        float brightness = 1.0f, lowLeft = 0.0f, lowRight = 0.0f;
        std::array<Voice, voicesPerImage> voices {};
    };

    void listen (const CaptureBuffer&, std::int64_t now, std::int64_t heard);
    void take (std::int64_t number);
    void copy (Image&, const CaptureBuffer&);
    void startGrain (Image&);
    int alignedStart (Image&, int wanted);
    int coarseStep() const { return std::max (1, static_cast<int> (rate / 8000.0)); }   // at about 8 kHz
    float dissolved (const Image&) const;

    bool isShown (const Image& i) const { return settings.on && i.used && ! i.ending && i.copied == frames; }

    BandMeter meter;
    afterimage::Forms shownForms {};
    double rate = 48000.0;
    int grainLength = 0, reach = 0, span = 0, wander = 0, frames = 0;
    std::vector<float> window;
    std::array<Image, numSlots> images;
    std::vector<float> before, read, products, others;   // for alignedStart()
    StartedGrain lastStarted {};
    bool hasStarted = false;

    Settings settings;
    bool working = false;
    float grainsTarget = 1.0f, imagesTarget = 0.0f;
    float grainsGain = 1.0f, imagesGain = 0.0f;
    float gliding = 0.0f;

    // The loudest moment since the last image.
    const CaptureBuffer* lastSource = nullptr;
    std::vector<float> energies;   // of the last blocks
    std::size_t nextEnergy = 0;
    float mostEnergy = 0.0f;
    std::int64_t loudest = 0;
    std::int64_t lastNumber = 0;
    bool counting = false;

    // How strongly someone is playing: the level now against the loudest of the last while.
    float level = 0.0f, usual = 0.0f;
    float waking = 0.0f;   // 0 before anything has played, 1 soon after
    float rise = 0.0f, fall = 0.0f, forget = 0.0f, wakes = 0.0f;
};

} // namespace nebula
