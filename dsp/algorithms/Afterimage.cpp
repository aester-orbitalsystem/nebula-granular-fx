#include "Afterimage.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace nebula
{

namespace
{
constexpr double shortestGrain = 0.1, longestGrain = 0.25;   // seconds
constexpr double reachSeconds = 0.02;      // a grain moves this far to continue the wave of the last one
constexpr double spanSeconds = 0.03;       // and is compared over this long
constexpr double wanderSeconds = 0.06;     // how far BLUR scatters the grains
constexpr float leastWander = 0.2f;        // of that, so a clear image does not repeat like a machine
constexpr double energySeconds = 0.2;
constexpr int framesPerCopy = 2048;        // of an image, at each advance
constexpr float quietestImage = 1.0e-6f;   // mean square
constexpr float endLevel = 3.0e-4f;        // -70 dB
constexpr double fadeShare = 0.29;         // of LINGER, for one step of 8.7 dB: after LINGER it is 30 dB down
constexpr double slowestPace = 2.0;
constexpr float strength = 4.2f;           // of an image at EXPOSE 1
constexpr float stepsBack = 0.68f;         // how far, while there is playing
constexpr float dullest = 0.85f;
constexpr double brightest = 9000.0;       // Hz
constexpr std::size_t windowSize = 2048;

// The same number always gives the same value, so a loop in the song repeats its places and paces.
float randomAt (std::uint64_t number, std::uint64_t salt)
{
    std::uint64_t z = (number + salt) * 0x9e3779b97f4a7c15ull;
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return static_cast<float> ((z ^ (z >> 31)) >> 40) * 0x1.0p-24f;
}

float smoothing (double seconds, double rate) { return static_cast<float> (1.0 - std::exp (-1.0 / (seconds * rate))); }
}

void AfterimageMixer::prepare (double sampleRate)
{
    rate = sampleRate;
    meter.prepare (rate);
    reach = static_cast<int> (reachSeconds * rate);
    span = static_cast<int> (spanSeconds * rate);
    wander = static_cast<int> (wanderSeconds * rate);
    frames = static_cast<int> (longestGrain * rate) + 2 * (reach + wander);
    window.resize (windowSize + 2);
    for (std::size_t i = 0; i < window.size(); ++i)
        window[i] = static_cast<float> (0.5 - 0.5 * std::cos (2.0 * std::numbers::pi * static_cast<double> (i) / windowSize));
    for (auto& image : images)
    {
        image.left.assign (static_cast<std::size_t> (frames), 0.0f);
        image.right.assign (static_cast<std::size_t> (frames), 0.0f);
    }
    const auto compared = static_cast<std::size_t> (span / coarseStep()) + 1, starts = static_cast<std::size_t> (2 * reach / coarseStep()) + 1;
    before.assign (compared, 0.0f);
    read.assign (starts + compared, 0.0f);
    products.assign (starts, 0.0f);
    others.assign (starts, 0.0f);
    energies.assign (std::max<std::size_t> (1, static_cast<std::size_t> (energySeconds * rate / interval)), 0.0f);
    gliding = smoothing (0.02, rate);
    rise = smoothing (0.02, rate);
    fall = smoothing (0.3, rate);
    forget = smoothing (15.0, rate);
    wakes = static_cast<float> (1.0 / (0.02 * rate));
    set (settings);
    reset();
}

void AfterimageMixer::reset()
{
    for (auto& image : images)
    {
        image.used = image.ending = false;
        image.voices.fill ({});
    }
    std::fill (energies.begin(), energies.end(), 0.0f);
    nextEnergy = 0;
    mostEnergy = 0.0f;
    lastSource = nullptr;
    counting = hasStarted = false;
    level = usual = waking = 0.0f;
    working = settings.on;
    grainsGain = grainsTarget;
    imagesGain = imagesTarget;
}

void AfterimageMixer::set (const Settings& s)
{
    settings = s;
    settings.lingerSeconds = std::clamp (s.lingerSeconds, 0.05, 600.0);
    if (! s.on)
        settings.expose = 0.0f;
    // Grains start in advance(), so the distance between two is a number of intervals.
    const double hop = std::clamp (s.grainSeconds, shortestGrain, longestGrain) * rate / overlap;
    grainLength = overlap * interval * static_cast<int> (hop / interval);

    // How much the images add up to in power, for a steady sound: older ones count less, and only so many are kept.
    // Few images are not fully taken back, because AFTERIMAGE should fill the sound out.
    const double between = std::clamp (s.secondsBetween, 0.02, 600.0);
    const double fading = 0.5 * fadeShare * settings.lingerSeconds;
    const double sum = fading / between * (1.0 - std::exp (-afterimage::mostImages * between / fading));
    const double one = static_cast<double> (strength * settings.expose * (1.0f - stepsBack));
    const auto even = static_cast<float> (1.0 / std::sqrt (1.0 + std::min (1.0, 0.3 + 0.155 * sum) * one * one * sum));
    grainsTarget = even;
    imagesTarget = even * strength * settings.expose;
}

double AfterimageMixer::tailSeconds() const
{
    return settings.on && settings.expose > 0.0f ? -std::log (static_cast<double> (endLevel)) * fadeShare * slowestPace * settings.lingerSeconds : 0.0;
}

float AfterimageMixer::dissolved (const Image& image) const { return settings.blur * std::min (1.0f, image.progress); }

afterimage::Pictures AfterimageMixer::pictures() const
{
    afterimage::Pictures out;
    for (std::size_t n = 0; const auto& image : images)
        if (isShown (image) && n < out.size())
            out[n++] = { image.pan, image.level, dissolved (image), static_cast<float> (1 + (image.seed & 0xffff)) };
    return out;
}

const afterimage::Forms& AfterimageMixer::forms()
{
    bool hasMeasured = false;
    shownForms.fill (fx::noBands);
    for (std::size_t n = 0; auto& image : images)
    {
        if (! isShown (image) || n >= shownForms.size())
            continue;
        if (! image.isMeasured && ! std::exchange (hasMeasured, true))
        {
            const int count = std::min (frames, BandMeter::size);
            const auto from = (frames - count) / 2;   // the grains read around the middle
            image.form = meter.levelsOf (image.left.data() + from, image.right.data() + from, count);
            image.isMeasured = true;
        }
        shownForms[n++] = image.form;
    }
    return shownForms;
}

void AfterimageMixer::advance (const CaptureBuffer& source, std::int64_t now, std::int64_t heard, std::int64_t number, bool holding)
{
    hasStarted = false;
    if (settings.on && ! working)
    {
        reset();
        grainsGain = 1.0f;
        imagesGain = 0.0f;
    }
    if (! working)
        return;
    if (! settings.on && grainsGain == grainsTarget && imagesGain == imagesTarget)
        return reset();

    // The times of one recording mean nothing in another.
    if (&source != lastSource)
    {
        mostEnergy = 0.0f;
        for (auto& image : images)
            image.used = image.used && image.copied == frames;
        lastSource = &source;
    }
    if (! holding)
    {
        listen (source, now, heard);
        if (counting && number != lastNumber && settings.on)
            take (number);
        lastNumber = number;
        counting = true;
    }

    const auto age = static_cast<float> (interval / (settings.lingerSeconds * rate));
    for (auto& image : images)
    {
        if (! image.used)
            continue;
        if (image.copied < frames)
        {
            copy (image, source);
            continue;
        }
        if (! holding)
        {
            image.level *= std::exp (-age / (static_cast<float> (fadeShare) * image.pace));
            image.progress += age / image.pace;
        }
        image.ending = image.ending || image.level < endLevel;
        if (image.ending)
        {
            if (std::all_of (image.voices.begin(), image.voices.end(), [] (const Voice& v) { return v.age < 0; }))
                image.used = image.ending = false;
            continue;
        }
        image.sinceLast += interval;
        image.untilGrain -= interval;
        // Only one at a time, to share out the work of finding where it continues.
        if (image.untilGrain <= 0 && ! hasStarted)
        {
            image.untilGrain = grainLength / overlap;
            startGrain (image);
        }
    }
}

void AfterimageMixer::listen (const CaptureBuffer& source, std::int64_t now, std::int64_t heard)
{
    float energy = 0.0f;
    for (std::int64_t t = heard - interval; t < heard; ++t)
        energy += source.readLeft (t) * source.readLeft (t) + source.readRight (t) * source.readRight (t);
    energies[nextEnergy] = energy;
    nextEnergy = (nextEnergy + 1) % energies.size();
    float recent = 0.0f;
    for (float e : energies)
        recent += e;
    recent /= static_cast<float> (2 * interval * energies.size());

    // Forgets a moment that is about to be overwritten.
    if (loudest < now - source.capacity() + 2 * frames)
        mostEnergy = 0.0f;
    if (heard >= frames && recent > mostEnergy)
    {
        mostEnergy = recent;
        loudest = heard - frames;
    }
}

void AfterimageMixer::take (std::int64_t number)
{
    if (std::exchange (mostEnergy, 0.0f) < quietestImage)
        return;
    // The faintest image makes room for the new one.
    const auto counts = [] (const Image& i) { return i.used && ! i.ending; };
    if (std::count_if (images.begin(), images.end(), counts) >= afterimage::mostImages)
    {
        Image* faintest = nullptr;
        for (auto& i : images)
            if (counts (i) && (faintest == nullptr || i.level < faintest->level))
                faintest = &i;
        faintest->ending = true;
    }
    const auto slot = std::find_if (images.begin(), images.end(), [] (const Image& i) { return ! i.used; });
    if (slot == images.end())
        return;

    auto& image = *slot;
    image.used = true;
    image.copied = image.untilGrain = image.sinceLast = 0;
    image.last = -1;
    image.isMeasured = false;
    image.form = fx::noBands;
    image.from = loudest;
    image.level = image.alike = 1.0f;
    image.progress = image.lowLeft = image.lowRight = 0.0f;
    image.seed = static_cast<std::uint64_t> (number);
    image.grains = 0;
    image.pace = std::exp2 (2.0f * randomAt (image.seed, 0x17) - 1.0f);
    // Consecutive images are far from each other, and together they cover the whole width.
    const double turns = static_cast<double> (number) * 0.6180339887498949 + 0.2;
    image.pan = static_cast<float> (0.85 * (2.0 * (turns - std::floor (turns)) - 1.0));
}

// A few frames at a time, so no buffer has to carry a whole image.
void AfterimageMixer::copy (Image& image, const CaptureBuffer& source)
{
    const int count = std::min (framesPerCopy, frames - image.copied);
    for (int i = image.copied; i < image.copied + count; ++i)
    {
        image.left[static_cast<std::size_t> (i)] = source.readLeft (image.from + i);
        image.right[static_cast<std::size_t> (i)] = source.readRight (image.from + i);
    }
    image.copied += count;
}

// Moves a start by up to 20 ms, so the grain goes on where the wave of the last one is.
int AfterimageMixer::alignedStart (Image& image, int wanted)
{
    const int reference = image.last + image.sinceLast;
    if (image.last < 0 || reference + span > frames)
        return wanted;
    const int first = std::max (0, wanted - reach), last = std::min (frames - grainLength, wanted + reach);
    const int coarse = coarseStep();
    const auto mono = [&] (int at) { return image.left[static_cast<std::size_t> (at)] + image.right[static_cast<std::size_t> (at)]; };
    const auto compared = static_cast<std::size_t> ((span + coarse - 1) / coarse);
    float energy = 1.0e-9f;
    for (std::size_t i = 0; i < compared; ++i)
    {
        before[i] = mono (reference + static_cast<int> (i) * coarse);
        energy += before[i] * before[i];
    }

    int best = wanted;
    float most = -2.0f;
    // Compares all the starts of a row at once, which is much faster than one by one.
    const auto compare = [&] (int start, int step, std::size_t starts)
    {
        std::fill_n (products.begin(), starts, 0.0f);
        std::fill_n (others.begin(), starts, 1.0e-9f);
        const auto add = [&] (const float* after, float played)
        {
            for (std::size_t j = 0; j < starts; ++j)
            {
                products[j] += played * after[j];
                others[j] += after[j] * after[j];
            }
        };
        if (step == coarse)   // each start reads what the one before it reads, one step on
        {
            for (std::size_t i = 0; i < starts + compared - 1; ++i)
                read[i] = mono (start + static_cast<int> (i) * step);
            for (std::size_t i = 0; i < compared; ++i)
                add (read.data() + i, before[i]);
        }
        else
        {
            for (std::size_t i = 0; i < compared; ++i)
            {
                for (std::size_t j = 0; j < starts; ++j)
                    read[j] = mono (start + static_cast<int> (j) * step + static_cast<int> (i) * coarse);
                add (read.data(), before[i]);
            }
        }
        for (std::size_t j = 0; j < starts; ++j)
            if (const float value = products[j] / std::sqrt (energy * others[j]); value > most)
            {
                most = value;
                best = start + static_cast<int> (j) * step;
            }
    };
    if (last >= first)
        compare (first, coarse, static_cast<std::size_t> ((last - first) / coarse) + 1);
    const int fine = std::max (1, coarse / 4), from = std::max (first, best - coarse + 1), to = std::min (last, best + coarse - 1);
    if (to >= from)
        compare (from, fine, static_cast<std::size_t> ((to - from) / fine) + 1);
    image.alike += 0.3f * (std::clamp (most, 0.0f, 1.0f) - image.alike);
    return best;
}

void AfterimageMixer::startGrain (Image& image)
{
    const auto voice = std::find_if (image.voices.begin(), image.voices.end(), [] (const Voice& v) { return v.age < 0; });
    if (voice == image.voices.end())
        return;

    const float dull = dissolved (image);
    const float random = 2.0f * randomAt (image.seed * 0x9e3779b9ull + ++image.grains, 0x2b) - 1.0f;
    const float scatter = std::max (leastWander, dull) * static_cast<float> (wander);
    int start = (frames - grainLength) / 2 + static_cast<int> (random * scatter);
    // Once it is half dissolved, its grains no longer go on from each other.
    if (dull < 0.5f)
        start = alignedStart (image, start);
    else
        image.alike *= 0.7f;
    image.last = start;
    image.sinceLast = 0;

    // Grains that are alike add up in level, and others in power.
    const float related = 0.5f * overlap, unrelated = std::sqrt (0.375f * overlap);
    *voice = { .start = start, .length = grainLength, .age = 0, .gain = image.level / std::lerp (unrelated, related, image.alike) };
    const double cutoff = std::min (brightest * (1.0 - static_cast<double> (dullest * dull)), 0.45 * rate);
    image.brightness = static_cast<float> (1.0 - std::exp (-2.0 * std::numbers::pi * cutoff / rate));
    lastStarted = { image.from + start, image.pan };
    hasStarted = true;
}

void AfterimageMixer::process (float* left, float* right, int numSamples)
{
    if (! working)
        return;
    float sumLeft[interval] {}, sumRight[interval] {};
    for (auto& image : images)
    {
        if (! image.used || image.copied < frames)
            continue;
        float l[interval] {}, r[interval] {};
        for (auto& voice : image.voices)
        {
            if (voice.age < 0)
                continue;
            const int count = std::min (numSamples, voice.length - voice.age);
            const float* fromLeft = image.left.data() + voice.start + voice.age;
            const float* fromRight = image.right.data() + voice.start + voice.age;
            const float step = static_cast<float> (windowSize) / static_cast<float> (voice.length);
            for (int i = 0; i < count; ++i)
            {
                // Read between the entries: the steps of the table would be heard as a fine hiss.
                const float at = step * static_cast<float> (voice.age + i);
                const auto k = static_cast<std::size_t> (at);
                const float w = voice.gain * std::lerp (window[k], window[k + 1], at - static_cast<float> (k));
                l[i] += w * fromLeft[i];
                r[i] += w * fromRight[i];
            }
            voice.age += count;
            if (voice.age >= voice.length)
                voice.age = -1;
        }
        // Its middle goes to its place, and a little of its own width stays around it.
        const float toLeft = 0.5f * std::sqrt (1.0f - image.pan), toRight = 0.5f * std::sqrt (1.0f + image.pan);
        constexpr float width = 0.2f;
        for (int i = 0; i < numSamples; ++i)
        {
            const float middle = l[i] + r[i], side = width * (l[i] - r[i]);
            image.lowLeft += image.brightness * (toLeft * middle + side - image.lowLeft);
            image.lowRight += image.brightness * (toRight * middle - side - image.lowRight);
            sumLeft[i] += image.lowLeft;
            sumRight[i] += image.lowRight;
        }
    }

    const auto glide = [this] (float& value, float target)
    {
        value += gliding * (target - value);
        if (std::abs (target - value) < 1.0e-5f)
            value = target;
        return value;
    };
    for (int i = 0; i < numSamples; ++i)
    {
        const float now = left[i] * left[i] + right[i] * right[i];
        level += (now > level ? rise : fall) * (now - level);
        usual = std::max (usual - forget * usual, level);
        // The images step back in a moment, also for the very first grains, which nothing can be compared with.
        const bool hasPlayed = usual > 1.0e-9f;
        waking = hasPlayed ? std::min (1.0f, waking + wakes) : 0.0f;
        const float playing = hasPlayed ? waking * std::min (1.0f, 1.4f * std::sqrt (level / usual)) : 0.0f;
        const float grains = glide (grainsGain, grainsTarget);
        const float shown = glide (imagesGain, imagesTarget) * (1.0f - stepsBack * playing);
        left[i] = grains * left[i] + shown * sumLeft[i];
        right[i] = grains * right[i] + shown * sumRight[i];
    }
}

} // namespace nebula
