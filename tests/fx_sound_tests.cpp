#include "TestSupport.h"
#include "fx/FxChain.h"

#include <memory>
#include <set>
#include <doctest.h>

#include <random>
#include <string>

using namespace nebula;
using namespace test;

namespace
{
constexpr double rate = 48000.0;

using Change = std::function<void (FxValues&, std::size_t startSample)>;

// The effects alone. Values change every 64 samples, as in the engine.
Stereo play (FxChain& chain, FxValues values, const Stereo& in, int block = 64, const Change& change = {})
{
    auto out = in;
    if (change)
        change (values, 0);
    chain.reset();
    chain.set (values);
    for (std::size_t pos = 0; pos < in.left.size();)
    {
        if (pos % 64 == 0)
        {
            if (change)
                change (values, pos);
            chain.set (values);
        }
        const auto n = std::min ({ in.left.size() - pos, static_cast<std::size_t> (block), 64 - pos % 64 });
        chain.process (out.left.data() + pos, out.right.data() + pos, static_cast<int> (n), nullptr);
        pos += n;
    }
    return out;
}

Stereo play (const FxValues& values, const Stereo& in, int block = 64, const Change& change = {}, double sampleRate = rate)
{
    FxChain chain;
    chain.prepare (sampleRate, 64);
    return play (chain, values, in, block, change);
}

FxValues sifted (float amount, float tilt = 0.3f, int size = 1024) { FxValues v; v.sift = { true, amount, tilt, size }; return v; }
FxValues smeared (float amount, double seconds) { FxValues v; v.smear = { true, amount, seconds }; return v; }
FxValues combed (double hz, double seconds, float amount) { FxValues v; v.comb = { true, hz, seconds, amount }; return v; }
FxValues sinking (float semitones, double cycleSeconds, double tail = 13.0, double place = 0.0)
{
    FxValues v;
    v.sink = { true, place, 1.0 / (cycleSeconds * rate), semitones, tail };
    return v;
}
FxValues spread (float width, float speed) { FxValues v; v.aurora = { true, width, speed }; return v; }
FxValues recast (Matter matter, float amount = 1.0f, int notes = 5, float bright = 0.55f) { FxValues v; v.recast = { true, matter, amount, notes, bright }; return v; }
FxValues everything()
{
    auto v = sifted (0.8f);
    v.smear = { true, 0.7f, 1.5 };
    v.recast = { true, Matter::saw, 0.7f, 5, 0.55f };
    v.aurora = { true, 0.8f, 0.5f };
    v.comb = { true, 98.0, 1.5, 0.6f };
    v.sink = { true, 0.0, 1.0 / (4.0 * rate), 5.0f, 6.0 };
    return v;
}

// SINK's place in a song that plays from the start, with a cycle of so many seconds.
Change song (double cycleSeconds, double jumpAt = 1.0e9, double jumpBy = 0.0, double from = 0.0)
{
    return [=] (FxValues& v, std::size_t at)
    {
        const double seconds = static_cast<double> (at) / rate, cycles = (seconds + (seconds >= jumpAt ? jumpBy : 0.0)) / cycleSeconds + from;
        v.sink.cycle = cycles - std::floor (cycles);
    };
}

Stereo both (const Mono& x) { return { x, x }; }
// levelAt leaves out the first second, so it stands before the part.
Mono part (const Mono&, double from, double seconds);
double levelFrom (const Mono& x, double from, double seconds, double hz) { return levelAt (part (x, from - 1.0, seconds + 1.0), hz); }

Mono part (const Mono& x, double from, double seconds)
{
    const auto start = x.begin() + static_cast<std::ptrdiff_t> (from * rate);
    return { start, start + static_cast<std::ptrdiff_t> (seconds * rate) };
}
double decibels (double level) { return 20.0 * std::log10 (level + 1.0e-12); }

Mono noise (double seconds, unsigned seed = 1)
{
    std::minstd_rand random (seed);
    std::uniform_real_distribution<float> values (-0.3f, 0.3f);
    Mono x (static_cast<std::size_t> (seconds * rate));
    for (auto& v : x) v = values (random);
    return x;
}

// Where a sine crosses zero upwards, as a mean frequency.
double pitchOf (const Mono& x)
{
    double first = -1, last = 0;
    int count = -1;
    for (std::size_t i = 1; i < x.size(); ++i)
        if (x[i - 1] < 0.0f && x[i] >= 0.0f)
        {
            last = static_cast<double> (i) - static_cast<double> (x[i]) / static_cast<double> (x[i] - x[i - 1]);
            if (first < 0) first = last;
            ++count;
        }
    return count * rate / (last - first);
}
double cents (double a, double b) { return 1200.0 * std::log2 (a / b); }

// What a soft sine moves in one sample at most, as a share of its level: a click stands far above it.
double roughness (const Mono& x)
{
    double most = 0.0;
    for (std::size_t i = 2; i < x.size(); ++i)
        most = std::max (most, std::abs (static_cast<double> (x[i]) - 2.0 * static_cast<double> (x[i - 1]) + static_cast<double> (x[i - 2])));
    return most;
}
}

TEST_CASE ("FX: with every effect off, not one sample changes")
{
    const Stereo in { tone (110, 1), noise (1) };
    FxValues off = everything();
    off.recast.on = off.sift.on = off.smear.on = off.aurora.on = off.comb.on = off.sink.on = false;
    FxChain chain;
    chain.prepare (rate, 64);
    const auto out = play (chain, off, in);
    CHECK (out.left == in.left);
    CHECK (out.right == in.right);
    CHECK (chain.latency() == 0);
    CHECK (chain.tailSeconds() == 0.0);
}

TEST_CASE ("FX: once every effect has been switched off again, the sound is untouched and in time")
{
    const Stereo in { tone (110, 3), noise (3) };
    FxChain chain;
    chain.prepare (rate, 64);
    const auto out = play (chain, everything(), in, 64, [] (FxValues& v, std::size_t at) { v.recast.on = v.sift.on = v.smear.on = v.aurora.on = v.comb.on = v.sink.on = at < 48000; });
    CHECK (part (out.left, 2, 1) == part (in.left, 2, 1));
    CHECK (part (out.right, 2, 1) == part (in.right, 2, 1));
    CHECK (chain.latency() == 0);
}

TEST_CASE ("FX: the output is the same in every block size, also while effects are switched")
{
    const Stereo in { tone (110, 3), tone (165, 3) };
    const Change busy = [] (FxValues& v, std::size_t at)
    {
        const auto step = at / 9600;
        v.sift.on = step % 5 != 3;
        v.sift.size = 512 << (step % 4);
        v.smear.on = step % 3 != 1;
        v.recast.on = step % 8 != 6;
        v.recast.matter = static_cast<Matter> (step % 3);
        v.recast.notes = 1 + static_cast<int> (step % 8);
        v.aurora.on = step % 7 != 5;
        v.comb.on = step % 4 != 2;
        v.comb.hz = 60.0 + static_cast<double> (at % 48000) / 100.0;
        v.sink.on = step % 6 != 4;
        v.sink.cycle = static_cast<double> ((at / 64 * 64 + (step > 7 ? 60000 : 0)) % 192000) / 192000.0;
    };
    const auto whole = play (everything(), in, 64, busy);
    for (int block : { 1, 7, 33 })
    {
        CAPTURE (block);
        const auto out = play (everything(), in, block, busy);
        CHECK (out.left == whole.left);
        CHECK (out.right == whole.right);
    }
}

TEST_CASE ("RECAST: with AMOUNT at 0 the sound only comes later")
{
    const Stereo in { tone (110, 2), noise (2) };
    FxChain chain;
    chain.prepare (rate, 64);
    const auto out = play (chain, recast (Matter::saw, 0), in);
    CHECK (chain.latency() == 7936);
    for (std::size_t i = 7936; i < out.left.size(); ++i)
    {
        REQUIRE (out.left[i] == in.left[i - 7936]);
        REQUIRE (out.right[i] == in.right[i - 7936]);
    }
}

TEST_CASE ("RECAST: every matter plays the note at its true pitch and level, also between two semitones")
{
    for (const auto matter : { Matter::sine, Matter::organ, Matter::saw, Matter::square })
        for (const double hz : { 82.4, 226.5, 880.0 })
        {
            CAPTURE (static_cast<int> (matter)); CAPTURE (hz);
            const auto x = sine (hz, 4);
            FxChain chain;
            chain.prepare (rate, 64);
            const auto out = play (chain, recast (matter), both (x));
            FxNow now;
            chain.report (now);
            const auto loudest = std::max_element (now.recastLevel.begin(), now.recastLevel.end()) - now.recastLevel.begin();
            CHECK (now.recastPitch[static_cast<std::size_t> (loudest)] == doctest::Approx (69.0 + 12.0 * std::log2 (hz / 440.0)).epsilon (0.0004));
            CHECK (std::count_if (now.recastLevel.begin(), now.recastLevel.end(), [] (float l) { return l > 0.0f; }) == 1);
            if (matter == Matter::sine)   // one side is a little above, the other below
                CHECK (std::abs (0.5 * (cents (pitchOf (part (out.left, 2, 1.5)), hz) + cents (pitchOf (part (out.right, 2, 1.5)), hz))) < 2.0);
            const double level = std::hypot (rms (part (out.left, 2, 1.5)), rms (part (out.right, 2, 1.5))) / std::hypot (rms (x), rms (x));
            CHECK (std::abs (decibels (level)) < 1.0);
        }
}

TEST_CASE ("RECAST: NOTES says how many notes are played, the loudest first, and overtones are no notes")
{
    Mono x (4 * 48000);
    const std::vector<double> chord { 48, 55, 64, 71 };   // MIDI
    float level = 0.3f;
    for (const double note : chord)
    {
        for (int h = 1; h <= 3; ++h)
        {
            const auto t = sine (h * 440.0 * std::exp2 ((note - 69.0) / 12.0), 4, rate, level / static_cast<float> (h));
            for (std::size_t i = 0; i < x.size(); ++i) x[i] += t[i];
        }
        level *= 0.7f;
    }
    for (const int notes : { 1, 2, 4, 8 })
    {
        CAPTURE (notes);
        FxChain chain;
        chain.prepare (rate, 64);
        play (chain, recast (Matter::sine, 1, notes), both (x));
        FxNow now;
        chain.report (now);
        std::vector<int> found;
        for (std::size_t i = 0; i < now.recastPitch.size(); ++i)
            if (now.recastLevel[i] > 0.1f) found.push_back (static_cast<int> (std::lround (now.recastPitch[i])));
        std::sort (found.begin(), found.end());
        CHECK (found.size() == static_cast<std::size_t> (std::min (notes, 4)));
        for (const int f : found) CHECK (std::find (chord.begin(), chord.end(), f) != chord.end());
    }
}

namespace
{
// The notes that RECAST plays, 750 times a second, after the first second.
std::vector<std::vector<float>> notesOf (const Mono& x, const FxValues& v)
{
    auto chain = std::make_unique<FxChain>();
    chain->prepare (rate, 64);
    std::vector<std::vector<float>> heard;
    Mono left = x, right = x;
    for (std::size_t at = 0; at + 64 <= x.size(); at += 64)
    {
        chain->set (v);
        chain->process (left.data() + at, right.data() + at, 64, nullptr);
        if (at < 48000)
            continue;
        FxNow now;
        chain->report (now);
        heard.emplace_back();
        for (std::size_t i = 0; i < now.recastPitch.size(); ++i)
            if (now.recastLevel[i] > 0.05f)
                heard.back().push_back (now.recastPitch[i]);
    }
    return heard;
}

FxValues inScale (Scale scale, int key, float retuneMs, Matter matter = Matter::saw)
{
    auto v = recast (matter);
    v.recast.scale = scale;
    v.recast.key = key;
    v.recast.retuneMs = retuneMs;
    return v;
}

// Each pitch, in MIDI, with five overtones, for the same time.
Mono melody (const std::vector<double>& pitches, double secondsEach)
{
    Mono x;
    double cycles = 0.0;
    for (const double pitch : pitches)
        for (int i = 0; i < static_cast<int> (secondsEach * rate); ++i)
        {
            cycles += 440.0 * std::exp2 ((pitch - 69.0) / 12.0) / rate;
            double sum = 0.0;
            for (int n = 1; n < 6; ++n)
                sum += 0.2 / n * std::sin (2.0 * std::numbers::pi * n * cycles);
            x.push_back (static_cast<float> (sum));
        }
    return x;
}
}

TEST_CASE ("RECAST: each scale plays its own notes only, in every key")
{
    const std::vector<std::vector<int>> notes { { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 }, { 0, 2, 4, 5, 7, 9, 11 }, { 0, 2, 3, 5, 7, 8, 10 },
                                                { 0, 2, 3, 5, 7, 8, 11 }, { 0, 2, 4, 7, 9 }, { 0, 3, 5, 7, 10 } };
    std::vector<double> climb;
    for (int i = 0; i < 14; ++i)
        climb.push_back (60.0 + i * 1.0);
    for (std::size_t s = 0; s < notes.size(); ++s)
        for (const int key : { 0, 5, 11 })
        {
            CAPTURE (s);
            CAPTURE (key);
            std::set<int> played;
            bool isExact = true;
            for (const auto& moment : notesOf (melody (climb, 0.25), inScale (static_cast<Scale> (s + 1), key, 0.0f)))
                for (const float pitch : moment)
                {
                    const int note = static_cast<int> (std::lround (pitch));
                    isExact = isExact && std::abs (pitch - static_cast<float> (note)) < 0.01f;
                    played.insert ((note + 12 - key) % 12);
                }
            CHECK (isExact);
            for (const int note : played)
                CHECK (std::find (notes[s].begin(), notes[s].end(), note) != notes[s].end());
            CHECK (played.size() + 3 >= notes[s].size());   // the first second is not counted
        }
}

TEST_CASE ("RECAST: with a scale or none, a pitch that wavers between two semitones plays only one")
{
    Mono wavering (3 * 48000);
    double cycles = 0.0;
    for (std::size_t i = 0; i < wavering.size(); ++i)
    {
        cycles += 452.9 * std::exp2 (10.0 / 1200.0 * std::sin (2.0 * std::numbers::pi * 5.0 * static_cast<double> (i) / rate)) / rate;
        wavering[i] = 0.3f * static_cast<float> (std::sin (2.0 * std::numbers::pi * cycles));
    }
    const auto most = [] (const auto& heard) { std::size_t n = 0; for (const auto& h : heard) n = std::max (n, h.size()); return n; };
    CHECK (most (notesOf (wavering, recast (Matter::saw))) == 1);
    CHECK (most (notesOf (wavering, inScale (Scale::all, 0, 0.0f))) == 1);

    // Two notes a semitone apart are still two, where the spectrum tells them apart.
    auto pair = sine (880.0, 2, rate, 0.2f);
    const auto above = sine (932.33, 2, rate, 0.2f);
    for (std::size_t i = 0; i < pair.size(); ++i)
        pair[i] += above[i];
    CHECK (notesOf (pair, inScale (Scale::all, 0, 0.0f)).back().size() == 2);
}

TEST_CASE ("RECAST: with a scale, an instrument a third of a semitone off plays its own notes, not their neighbours")
{
    for (const double off : { -0.33, -0.2, 0.2, 0.33 })
        for (int first = 45; first < 90; first += 9)
            for (const int last : { first, first + 1 })
            {
                CAPTURE (off);
                CAPTURE (first);
                CAPTURE (last);
                const auto heard = notesOf (melody ({ first + off, 2 * first + 1 - last + off, last + off }, 0.8), inScale (Scale::all, 0, 0.0f));
                REQUIRE (heard.back().size() >= 1);
                CHECK (std::any_of (heard.back().begin(), heard.back().end(), [&] (float p) { return std::abs (p - static_cast<float> (last)) < 0.01f; }));
            }
}

TEST_CASE ("RECAST: RETUNE is the time a voice takes to glide to its next note, and at zero it jumps")
{
    const auto x = melody ({ 69.0, 71.0 }, 1.5);
    const auto between = [&] (float ms)
    {
        int count = 0;
        for (const auto& moment : notesOf (x, inScale (Scale::major, 0, ms)))
            count += std::any_of (moment.begin(), moment.end(), [] (float p) { return p > 69.2f && p < 70.8f; }) ? 1 : 0;
        return count / 750.0;   // seconds
    };
    CHECK (between (0.0f) < 0.02);
    const double quick = between (40.0f), slow = between (250.0f);
    CHECK (quick > 0.05);
    CHECK (quick < 0.2);
    CHECK (slow > 3.0 * quick);
    // It arrives, and one voice has gone from one note to the other.
    const auto end = notesOf (x, inScale (Scale::major, 0, 40.0f)).back();
    REQUIRE (end.size() == 1);
    CHECK (end[0] == doctest::Approx (71.0).epsilon (0.001));
}

TEST_CASE ("RECAST: with a scale, a held note keeps its voice when others come and go beside it")
{
    // In how many moments a note of the chord has no voice.
    const auto missing = [] (const std::vector<double>& chord, const std::vector<double>& passing)
    {
        Mono x (4 * 48000);
        const auto play = [&] (double pitch, double from, double to)
        {
            const double hz = 440.0 * std::exp2 ((pitch - 69.0) / 12.0);
            for (auto i = static_cast<std::size_t> (from * rate); i < x.size() && static_cast<double> (i) < to * rate; ++i)
            {
                const double t = static_cast<double> (i) / rate, edge = std::min ({ 1.0, (t - from) / 0.005, (to - t) / 0.02 });
                for (int n = 1; n < 6; ++n)
                    x[i] += static_cast<float> (0.1 * edge / n * std::sin (2.0 * std::numbers::pi * n * hz * t + n * pitch));
            }
        };
        for (const double pitch : chord)
            play (pitch, 0.0, 10.0);
        for (std::size_t i = 0; i < passing.size(); ++i)
            play (passing[i], 1.2 + 0.4 * static_cast<double> (i), 1.4 + 0.4 * static_cast<double> (i));
        auto v = inScale (Scale::all, 0, 200.0f, Matter::sine);
        v.recast.notes = 8;
        int count = 0;
        for (const auto& moment : notesOf (x, v))
            for (const double pitch : chord)
                count += std::any_of (moment.begin(), moment.end(), [&] (float p) { return std::abs (p - static_cast<float> (pitch)) < 0.1f; }) ? 0 : 1;
        return count;
    };
    int count = 0;
    for (const double low : { 50.0, 57.0, 62.0, 66.0 })
        count += missing ({ low, low + 4.0, low + 7.0 }, { low + 9.0, low + 2.0, low - 2.0, low + 12.0, low + 5.0, low + 9.0 });
    CHECK (count < 700);   // of about 36000. More than 2700 when a masked note lends its voice
}

TEST_CASE ("RECAST: with a scale, a pitch that slides takes its voice along")
{
    for (const double from : { 48.0, 60.0, 72.0 })
    {
        CAPTURE (from);
        std::vector<double> slide (400, from);
        for (int i = 0; i < 400; ++i)
            slide.push_back (from + 3.0 * i / 400.0);
        std::size_t most = 0;
        for (const auto& moment : notesOf (melody (slide, 0.005), inScale (Scale::all, 0, 40.0f)))
            most = std::max (most, moment.size());
        CHECK (most == 1);
    }
}

TEST_CASE ("RECAST: low chords and close neighbours keep every note, and a pitch between two semitones has one voice")
{
    // How many moments miss a note of the chord, or play another one beside it.
    const auto faults = [] (const std::vector<double>& chord)
    {
        Mono x (3 * 48000);
        for (const double pitch : chord)
            for (int n = 1; n < 12; ++n)
            {
                const auto t = sine (n * 440.0 * std::exp2 ((pitch - 69.0) / 12.0), 3, rate, 0.1f / std::pow (static_cast<float> (n), 1.3f));
                for (std::size_t i = 0; i < x.size(); ++i) x[i] += t[i];
            }
        const auto moments = notesOf (x, recast (Matter::sine));
        int count = 0;
        for (std::size_t i = moments.size() / 2; i < moments.size(); ++i)
        {
            const auto isIn = [] (const auto& list, double pitch) { return std::any_of (list.begin(), list.end(), [&] (auto p) { return std::abs (static_cast<double> (p) - pitch) < 0.2; }); };
            const bool all = std::all_of (chord.begin(), chord.end(), [&] (double p) { return isIn (moments[i], p); });
            const bool isDoubled = std::any_of (moments[i].begin(), moments[i].end(), [&] (float p) { return ! isIn (chord, static_cast<double> (p)) && static_cast<double> (p) < chord.back() + 3.0; });
            count += all && ! isDoubled ? 0 : 1;
        }
        return count;
    };
    for (const auto& chord : std::vector<std::vector<double>> { { 36, 40, 43 }, { 38, 41, 45 }, { 40, 43, 47 }, { 45, 48, 52, 55 }, { 55, 56 }, { 57, 59 }, { 62, 64 }, { 69, 70 }, { 52.5 }, { 64.48 } })
    {
        CAPTURE (chord.front()); CAPTURE (chord.size());
        CHECK (faults (chord) == 0);
    }
}

TEST_CASE ("RECAST: the deepest notes keep their pitch and their weight")
{
    for (const double hz : { 30.9, 32.7, 36.7, 41.2, 49.0, 55.0 })
    {
        CAPTURE (hz);
        Mono x (4 * 48000);
        for (int n = 1; n < 6; ++n)
        {
            const auto t = sine (n * hz, 4, rate, 0.4f / static_cast<float> (n * n));
            for (std::size_t i = 0; i < x.size(); ++i) x[i] += t[i];
        }
        const auto heard = notesOf (x, recast (Matter::saw));
        REQUIRE (! heard.back().empty());
        CHECK (std::abs (*std::min_element (heard.back().begin(), heard.back().end()) - static_cast<float> (69.0 + 12.0 * std::log2 (hz / 440.0))) < 0.05f);
        const auto out = play (recast (Matter::saw), both (x));
        const auto level = [&] (const Mono& side)   // each is a few cents off
        {
            double most = 0.0;
            for (double cent = -9.0; cent <= 9.0; cent += 0.5)
                most = std::max (most, levelAt (part (side, 2, 1.5), hz * std::exp2 (cent / 1200.0)));
            return most;
        };
        CHECK (std::abs (decibels (std::hypot (level (out.left), level (out.right)) / std::hypot (0.4, 0.4))) < 2.0);
    }
}

TEST_CASE ("RECAST: without a scale, KEY and RETUNE change nothing")
{
    const auto x = melody ({ 57.3, 62.0, 64.4 }, 0.6);
    CHECK (play (inScale (Scale::off, 7, 0.0f), both (x)).left == play (inScale (Scale::off, 0, 500.0f), both (x)).left);
}

TEST_CASE ("RECAST: SCALE, KEY and RETUNE change without a click")
{
    const auto x = sine (330.0 * std::exp2 (0.4 / 12.0), 6, rate, 0.3f);
    const auto out = play (recast (Matter::sine), both (x), 64, [] (FxValues& v, std::size_t at)
    {
        v.recast.scale = at > 96000 && at < 192000 ? Scale::major : Scale::off;
        v.recast.key = at > 144000 ? 1 : 0;
        v.recast.retuneMs = at > 144000 ? 0.0f : 100.0f;
    }).left;
    const double calm = roughness (part (out, 1.2, 0.6));
    for (const double from : { 1.9, 2.9, 3.9 })
        CHECK (roughness (part (out, from, 0.6)) < 1.3 * calm);   // a jump of a semitone at RETUNE zero is part of it
}

TEST_CASE ("RECAST: SQUARE has only the odd overtones, and is as loud as SAW")
{
    const auto x = sine (220, 5, rate, 0.3f);
    const auto of = [&] (Matter matter) { return part (play (recast (matter), both (x)).left, 2, 2.5); };
    const auto saw = of (Matter::saw), square = of (Matter::square);
    const auto partial = [] (const Mono& sound, double hz)   // each side is a few cents off
    {
        double most = 0.0;
        for (double cent = -9.0; cent <= 9.0; cent += 0.5)
            most = std::max (most, levelAt (sound, hz * std::exp2 (cent / 1200.0)));
        return most;
    };
    CHECK (partial (square, 440) < 0.01 * partial (square, 220));
    CHECK (partial (square, 660) > 0.2 * partial (square, 220));
    CHECK (partial (saw, 440) > 0.3 * partial (saw, 220));
    CHECK (std::abs (decibels (rms (square) / rms (saw))) < 0.5);
}

TEST_CASE ("RECAST: MATTER changes without a click")
{
    const auto x = sine (330, 5, rate, 0.3f);
    for (const auto other : { Matter::organ, Matter::saw, Matter::square })
    {
        CAPTURE (static_cast<int> (other));
        const auto out = play (recast (Matter::sine), both (x), 64, [&] (FxValues& v, std::size_t at) { v.recast.matter = at > 96000 && at < 192000 ? other : Matter::sine; }).left;
        const double calm = roughness (part (out, 2.5, 1.3));
        CHECK (roughness (part (out, 1.9, 0.5)) < 1.2 * calm);
        CHECK (roughness (part (out, 3.9, 0.5)) < 1.2 * calm);
    }
}

TEST_CASE ("RECAST keeps the rhythm of the sound")
{
    // Short notes with silence between them.
    Mono x (6 * 48000);
    for (std::size_t start = 0; start < 6; ++start)
        for (std::size_t i = 0; i < 14400; ++i)
            x[start * 48000 + i] = 0.4f * static_cast<float> (std::sin (2.0 * std::numbers::pi * 330.0 * static_cast<double> (i) / rate) * std::exp (-static_cast<double> (i) / 6000.0));
    const auto out = play (recast (Matter::saw), both (x)).left;
    const double late = 7936.0 / rate;
    for (double at : { 2.0, 3.0, 4.0 })
    {
        CAPTURE (at);
        CHECK (rms (part (out, at + late + 0.05, 0.1)) > 20.0 * rms (part (out, at + late + 0.5, 0.1)));
        CHECK (rms (part (out, at + late + 0.05, 0.05)) > 0.5 * rms (part (x, at + 0.05, 0.05)));
    }
}

TEST_CASE ("RECAST: BRIGHT opens every matter")
{
    const auto x = tone (110, 3);
    const auto highs = [&] (Matter matter, float bright)
    {
        const auto out = play (recast (matter, 1, 5, bright), both (x)).left;
        double sum = 0.0;
        for (int h = 2; h <= 12; ++h) sum += levelFrom (out, 1.5, 1, 110.0 * h);
        return sum / rms (part (out, 1.5, 1));
    };
    for (const auto matter : { Matter::sine, Matter::organ, Matter::saw, Matter::square })
    {
        CAPTURE (static_cast<int> (matter));
        CHECK (highs (matter, 1) > 1.3 * highs (matter, 0));
    }
}

TEST_CASE ("SIFT: with AMOUNT at 0 the sound only comes later, by what latency tells")
{
    const Stereo in { tone (110, 2), noise (2) };
    for (int size : { 512, 1024, 2048, 4096 })
    {
        CAPTURE (size);
        FxChain chain;
        chain.prepare (rate, 64);
        const auto out = play (chain, sifted (0, 0.3f, size), in);
        const auto late = static_cast<std::size_t> (chain.latency());
        CHECK (late == static_cast<std::size_t> (size + size / 4));
        float most = 0.0f;
        for (std::size_t i = late + 9600; i < out.left.size(); ++i)
            most = std::max ({ most, std::abs (out.left[i] - in.left[i - late]), std::abs (out.right[i] - in.right[i - late]) });
        CHECK (most < 2.0e-6f);
    }
}

TEST_CASE ("SIFT: what is under the threshold is cut to nothing, and what is above stays as it is")
{
    auto x = sine (1000, 4, rate, 0.5f);
    const auto soft = sine (4000, 4, rate, 0.5f * std::pow (10.0f, -30.0f / 20.0f));
    for (std::size_t i = 0; i < x.size(); ++i) x[i] += soft[i];
    const auto out = play (sifted (1, 0), both (x)).left;       // 11 dB under the loudest
    CHECK (decibels (levelAt (out, 1000)) == doctest::Approx (decibels (0.5)).epsilon (0.01));
    CHECK (decibels (levelAt (out, 4000)) < -100.0);
    const auto open = play (sifted (0.2f, 0), both (x)).left;   // 44 dB under it
    CHECK (levelAt (open, 4000) == doctest::Approx (levelAt (x, 4000)).epsilon (0.02));
}

TEST_CASE ("SIFT: TILT keeps the highs or the lows, and never cuts everything")
{
    auto x = sine (150, 4, rate, 0.2f);
    const auto high = sine (6000, 4, rate, 0.2f);
    for (std::size_t i = 0; i < x.size(); ++i) x[i] += high[i];
    CHECK (levelAt (play (sifted (1, 1), both (x)).left, 6000) > 0.19);
    CHECK (levelAt (play (sifted (1, 1), both (x)).left, 150) < 0.001);
    CHECK (levelAt (play (sifted (1, -1), both (x)).left, 150) > 0.19);
    CHECK (levelAt (play (sifted (1, -1), both (x)).left, 6000) < 0.001);
    for (double hz : { 60.0, 300.0, 9000.0 })
        for (float tilt : { -1.0f, 0.0f, 1.0f })
        {
            CAPTURE (hz); CAPTURE (tilt);
            const auto alone = sine (hz, 3);
            CHECK (rms (part (play (sifted (1, tilt), both (alone)).left, 1, 1)) > 0.8 * rms (alone));
        }
}

TEST_CASE ("SIFT cuts the same on a quiet sound as on a loud one")
{
    const auto loud = noise (3);
    auto quiet = loud;
    for (auto& v : quiet) v *= 0.01f;
    const auto a = play (sifted (0.85f), both (loud)).left, b = play (sifted (0.85f), both (quiet)).left;
    CHECK (rms (b, 48000) == doctest::Approx (0.01 * rms (a, 48000)).epsilon (0.001));
}

TEST_CASE ("SMEAR: with AMOUNT at 0 the sound only comes later")
{
    const Stereo in { tone (110, 3), tone (165, 3) };
    const auto out = play (smeared (0, 1), in);
    float most = 0.0f;
    for (std::size_t i = 20000; i < out.left.size(); ++i)
        most = std::max ({ most, std::abs (out.left[i] - in.left[i - 4608]), std::abs (out.right[i] - in.right[i - 4608]) });
    CHECK (most < 1.0e-5f);
}

TEST_CASE ("SMEAR: a held note keeps its pitch and its level")
{
    for (double hz : { 98.0, 443.0, 2093.0 })
        for (float amount : { 0.55f, 1.0f })
        {
            CAPTURE (hz); CAPTURE (amount);
            const auto x = sine (hz, 6);
            const auto out = play (smeared (amount, 1.5), both (x)).left;
            CHECK (std::abs (cents (pitchOf (part (out, 2, 3)), hz)) < 2.0);
            CHECK (std::abs (decibels (rms (part (out, 2, 3)) / rms (x))) < 1.5);
        }
}

TEST_CASE ("SMEAR: LENGTH says how long a note goes on, and attacks melt")
{
    Mono x (6 * 48000);
    const auto note = sine (440, 0.5);
    std::copy (note.begin(), note.end(), x.begin() + 48000);
    for (double seconds : { 0.5, 2.0 })
    {
        CAPTURE (seconds);
        const auto out = play (smeared (1, seconds), both (x)).left;
        const double fall = decibels (rms (part (out, 1.75, 0.05)) / rms (part (out, 1.75 + 0.4 * seconds, 0.05)));
        CHECK (fall == doctest::Approx (24.0).epsilon (0.1));
        CHECK (rms (part (out, 1.1, 0.02)) < 0.5 * rms (note));   // the sound itself would be there at once, 96 ms late
    }
}

TEST_CASE ("AURORA: with WIDTH at 0 the sound only comes later")
{
    const Stereo in { tone (110, 3), tone (165, 3) };
    const auto out = play (spread (0, 1), in);
    float most = 0.0f;
    for (std::size_t i = 20000; i < out.left.size(); ++i)
        most = std::max ({ most, std::abs (out.left[i] - in.left[i - 2304]), std::abs (out.right[i] - in.right[i - 2304]) });
    CHECK (most < 1.0e-5f);
}

TEST_CASE ("AURORA: every frequency has its own place, the lows stay in the middle, and mono keeps everything")
{
    const std::vector<double> notes { 80, 500, 700, 1000, 1400, 2000, 2800, 4000 };
    Mono x (8 * 48000);
    for (const double hz : notes)
    {
        const auto note = sine (hz, 8, rate, 0.08f);
        for (std::size_t i = 0; i < x.size(); ++i) x[i] += note[i];
    }
    const auto sideOf = [] (const Stereo& s, double hz, double from) { return decibels (levelFrom (s.left, from, 0.5, hz) / levelFrom (s.right, from, 0.5, hz)); };
    const auto out = play (spread (1, 1), both (x)), still = play (spread (1, 0), both (x));
    CHECK (std::abs (sideOf (out, 80, 3)) < 0.1);
    double toLeft = 0, toRight = 0, moved = 0;
    for (const double hz : notes)
    {
        CAPTURE (hz);
        toLeft = std::max (toLeft, sideOf (out, hz, 3));
        toRight = std::min (toRight, sideOf (out, hz, 3));
        moved = std::max (moved, std::abs (sideOf (out, hz, 6) - sideOf (out, hz, 3)));
        CHECK (std::abs (sideOf (still, hz, 6) - sideOf (still, hz, 3)) < 3.0);
    }
    CHECK (toLeft > 6.0);
    CHECK (toRight < -6.0);
    CHECK (moved > 6.0);
    // In mono all frequencies have kept their balance.
    Mono mono (out.left.size());
    for (std::size_t i = 0; i < mono.size(); ++i) mono[i] = 0.5f * (out.left[i] + out.right[i]);
    const double first = levelFrom (mono, 5, 1, notes.front());
    CHECK (first > 0.05);
    for (const double hz : notes)
        CHECK (std::abs (decibels (levelFrom (mono, 5, 1, hz) / first)) < 0.2);
    CHECK (std::abs (decibels (std::hypot (rms (part (out.left, 4, 4)), rms (part (out.right, 4, 4))) / std::hypot (rms (x), rms (x)))) < 1.0);
}

TEST_CASE ("COMB: the string is in tune, and RING says how long it sounds")
{
    Mono x (4 * 48000);
    x[4800] = 0.9f;
    for (float hz : { 41.2f, 98.0f, 440.0f, 1760.0f })
    {
        CAPTURE (hz);
        const auto out = play (combed (hz, 2, 1), both (x)).left;
        // Where the first harmonic is strongest.
        double best = 0.0, place = 0.0;
        for (double c = -12; c <= 12; c += 1)
        {
            const double level = levelAt (out, hz * std::exp2 (c / 1200.0));
            if (level > best) { best = level; place = c; }
        }
        CHECK (std::abs (place) <= 1.0);
        if (hz < 500.0f)
            CHECK (decibels (rms (part (out, 0.5, 0.2)) / rms (part (out, 1.5, 0.2))) == doctest::Approx (30.0).epsilon (0.25));
    }
}

TEST_CASE ("COMB: at the longest RING the string stays finite and keeps the level, on its own note too")
{
    for (float hz : { 20.0f, 98.0f, 2000.0f })
    {
        CAPTURE (hz);
        const auto x = sine (hz, 20, rate, 0.7f);
        const auto out = play (combed (hz, 8, 1), both (x)).left;
        CHECK (peak (out) < 4.0f);
        CHECK (std::abs (decibels (rms (part (out, 14, 5)) / rms (x))) < 2.0);
        const auto loud = play (combed (hz, 8, 1), both (noise (10))).left;
        CHECK (std::abs (decibels (rms (part (loud, 5, 5)) / rms (noise (1)))) < 3.0);
    }
}

TEST_CASE ("COMB: FREQ moves without a click")
{
    const auto x = sine (220, 4, rate, 0.3f);
    const auto out = play (combed (100, 1, 0.8f), both (x), 64, [] (FxValues& v, std::size_t at) { v.comb.hz = at < 96000 ? 100.0 : 300.0; });
    CHECK (roughness (part (out.left, 1.9, 0.5)) < 0.02);
}

TEST_CASE ("SINK: echoes sink in the first half of the cycle and rise in the second")
{
    // Short notes at the start of each half, then only echoes.
    const auto glide = [] (double place)
    {
        Mono x (12 * 48000);
        const auto note = sine (440, 0.3);
        for (std::size_t i = 0; i < note.size(); ++i) x[4800 + i] = note[i] * static_cast<float> (std::sin (std::numbers::pi * static_cast<double> (i) / static_cast<double> (note.size())));
        const auto out = play (sinking (3, 20, 16, place), both (x), 64, song (20, 1.0e9, 0, place)).left;
        return cents (pitchOf (part (out, 7.5, 0.2)), 440);
    };
    CHECK (glide (0.0) < -150.0);
    CHECK (glide (0.0) > -400.0);
    CHECK (glide (0.5) > 150.0);
    CHECK (glide (0.5) < 400.0);
}

TEST_CASE ("SINK: DEPTH says how deep a sound is at the end of the fall")
{
    for (float depth : { 1.0f, 3.0f, 9.0f })
    {
        CAPTURE (depth);
        // Its middle enters as the fall starts.
        Mono x (static_cast<std::size_t> (8.2 * rate));
        const auto note = sine (880, 0.4);
        for (std::size_t i = 0; i < note.size(); ++i) x[i] = note[i] * static_cast<float> (std::sin (std::numbers::pi * static_cast<double> (i) / static_cast<double> (note.size())));
        const auto out = play (sinking (depth, 16, 20), both (x), 64, song (16));
        const auto fell = [&] (const Mono& side) { return cents (880, pitchOf (part (side, 7.7, 0.4))) / 100.0; };
        CHECK (0.5 * (fell (out.left) + fell (out.right)) == doctest::Approx (fx::Sink::sunk (depth)).epsilon (0.07));
        CHECK (fx::Sink::depthThatSinks (fx::Sink::sunk (depth)) == doctest::Approx (depth));
    }
}

TEST_CASE ("SINK: with DEPTH at 0 the echoes stay in tune")
{
    Mono x (5 * 48000);
    const auto note = sine (440, 0.3);
    std::copy (note.begin(), note.end(), x.begin() + 4800);
    CHECK (std::abs (cents (pitchOf (part (play (sinking (0, 8, 10), both (x)).left, 3.0, 1.0)), 440)) < 8.0);
}

TEST_CASE ("SINK: TAIL says how long the echoes last and does not change the level")
{
    // Without the highs, which die first in the loop.
    auto x = noise (8);
    for (int pass = 0; pass < 2; ++pass)
        for (std::size_t i = 1; i < x.size(); ++i) x[i] = x[i - 1] + 0.15f * (x[i] - x[i - 1]);
    for (double tail : { 0.2, 4.0, 20.0 })
    {
        CAPTURE (tail);
        CHECK (std::abs (decibels (rms (part (play (sinking (3, 8, tail), both (x), 64, song (8)).left, 5, 3)) / rms (x))) < 2.0);
    }
    auto y = noise (12);
    std::fill (y.begin() + 48000, y.end(), 0.0f);
    const auto out = play (sinking (0, 8, 8), both (y)).left;
    CHECK (decibels (rms (part (out, 2, 1)) / rms (part (out, 6, 1))) == doctest::Approx (30.0).epsilon (0.2));
}

TEST_CASE ("SINK: when the song jumps, no click is heard and no pitch bends")
{
    const auto x = sine (440, 12, rate, 0.3f);
    const auto calm = play (sinking (6, 8), both (x), 64, song (8)).left;
    const auto jumps = play (sinking (6, 8), both (x), 64, song (8, 7.0, 3.5)).left;
    CHECK (part (calm, 0, 7) == part (jumps, 0, 7));
    CHECK (part (calm, 7, 2) != part (jumps, 7, 2));
    CHECK (roughness (part (jumps, 6.9, 1.0)) < 1.6 * roughness (part (calm, 2, 9)));
    // Rounding of the host's position changes nothing that can be heard.
    const auto uneven = play (sinking (6, 8), both (x), 64, [] (FxValues& v, std::size_t at)
                              { song (8) (v, at + (at / 64) % 2); }).left;
    double difference = 0.0;
    for (std::size_t i = 0; i < uneven.size(); ++i) difference = std::max (difference, std::abs (static_cast<double> (uneven[i] - calm[i])));
    CHECK (difference < 0.01);
}

TEST_CASE ("FX: switching an effect or the size of SIFT makes no click")
{
    const auto x = sine (330, 6, rate, 0.3f);
    const double calm = roughness (x);
    const auto check = [&] (const std::string& what, FxValues v, const Change& change)
    {
        CAPTURE (what);
        const auto out = play (v, both (x), 64, change).left;
        CHECK (roughness (part (out, 1, 5)) < 2.0 * calm * std::max (1.0f, peak (out) / 0.3f));
        CHECK (peak (out) < 0.8f);
        for (double at = 1; at < 5.8; at += 0.05)   // and no hole
            REQUIRE (rms (part (out, at, 0.05)) > 0.02);
    };
    const auto around = [] (std::size_t at) { return at > 96000 && at < 192000; };
    check ("SIFT", sifted (0.7f), [&] (FxValues& v, std::size_t at) { v.sift.on = around (at); });
    check ("FFT", sifted (0.7f), [&] (FxValues& v, std::size_t at) { v.sift.size = around (at) ? 4096 : 512; });
    check ("SMEAR", smeared (0.6f, 1), [&] (FxValues& v, std::size_t at) { v.smear.on = around (at); });
    check ("RECAST", recast (Matter::sine), [&] (FxValues& v, std::size_t at) { v.recast.on = around (at); });
    check ("AURORA", spread (0.65f, 0.35f), [&] (FxValues& v, std::size_t at) { v.aurora.on = around (at); });
    check ("COMB", combed (110, 1, 0.6f), [&] (FxValues& v, std::size_t at) { v.comb.on = around (at); });
    check ("SINK", sinking (3, 8, 4), [&] (FxValues& v, std::size_t at) { v.sink.on = around (at); song (8) (v, at); });
}

TEST_CASE ("FX: silence stays silent, and strange sample rates work")
{
    for (double sampleRate : { 22050.0, 44100.0, 96000.0, 192000.0 })
    {
        CAPTURE (sampleRate);
        const auto quiet = play (everything(), both (Mono (static_cast<std::size_t> (sampleRate))), 64, {}, sampleRate);
        CHECK (peak (quiet.left) == 0.0f);
        const auto out = play (everything(), both (tone (110, 2, sampleRate)), 64, {}, sampleRate);
        for (float v : out.left) REQUIRE (std::isfinite (v));
        CHECK (rms (out.left, static_cast<std::size_t> (sampleRate)) > 0.02);
        CHECK (peak (out.left) < 2.0f);
    }
}

TEST_CASE ("in the engine: the same sound at every buffer size with every effect on, moved by LFOs and switched")
{
    const auto x = tone (110, 3), y = tone (165, 3);
    const auto play = [&] (int block, bool sync)
    {
        EngineParams p { .density = 6, .pitchSemitones = 2, .texture = 0.3f, .mix = 0.8f, .sync = sync, .memory = 0.4f };
        p.recast.on = p.sift.on = p.smear.on = p.aurora.on = p.comb.on = p.sink.on = true;
        p.sink.cycle = { .bars = 1 };
        p.lfos[0] = { .shape = LfoShape::sine, .rateHz = 3, .rateNote = { .quarters = 1 }, .depth = 1 };
        for (auto t = static_cast<std::size_t> (ModTarget::siftAmount); t < numModTargets; ++t)
            p.lfos[0].amounts[t] = 0.3f;
        GrainEngine e;
        e.setParams (p);
        e.prepare ({ .sampleRate = rate });
        return renderLate (e, x, y, block, [&] (GrainEngine& engine, std::size_t at)
        {
            if (at % 24000 != 0)   // hosts only change values between buffers
                return;
            const auto step = at / 24000;
            p.sift.size = step % 2 == 0 ? 1024 : 4096;
            p.smear.on = step % 4 != 2;
            p.comb.on = step % 3 != 1;
            p.aurora.on = step % 4 != 1;
            p.recast.on = step % 3 != 2;
            engine.setParams (p);
            engine.setTransport ({ .bpm = 120, .playing = true, .position = static_cast<double> (at) / 24000 + (step >= 4 ? 7.3 : 0.0) });
        });
    };
    for (const bool sync : { false, true })
    {
        const auto whole = play (480, sync);
        for (int block : { 32, 75, 1000 })
        {
            CAPTURE (block); CAPTURE (sync);
            const auto out = play (block, sync);
            CHECK (out.left == whole.left);
            CHECK (out.right == whole.right);
        }
    }
}

TEST_CASE ("in the engine: in SYNC the grains stay on the grid behind SIFT and SMEAR")
{
    // One short note, and one short grain every quarter note, half a second later.
    Mono x (4 * 48000);
    for (std::size_t i = 0; i < 2400; ++i)
        x[48000 + i] = static_cast<float> (0.4 * std::sin (2.0 * std::numbers::pi * 440.0 * static_cast<double> (i) / rate) * std::pow (std::sin (std::numbers::pi * static_cast<double> (i) / 2400.0), 2.0));
    const auto middleOf = [&] (bool sift, bool smear)
    {
        EngineParams p { .mix = 1, .sync = true, .sizeNote = { .quarters = 0.0625 }, .densityNote = { .quarters = 1 }, .positionNote = { .quarters = 1 } };
        p.sift = { .on = sift, .amount = 0 };
        p.smear = { .on = smear, .amount = 0 };
        GrainEngine e;
        e.setParams (p);
        e.prepare ({ .sampleRate = rate });
        const auto out = render (e, x, x, 512, [] (GrainEngine& engine, std::size_t at) { engine.setTransport ({ .bpm = 120, .playing = true, .position = static_cast<double> (at) / 24000 }); }).left;
        double sum = 0, weighted = 0;
        for (std::size_t i = 60000; i < 90000; ++i)
        {
            const double energy = static_cast<double> (out[i]) * out[i];
            sum += energy;
            weighted += energy * static_cast<double> (i) / rate;
        }
        REQUIRE (sum > 0.0);
        return weighted / sum;
    };
    const double plain = middleOf (false, false);
    CHECK (std::abs (middleOf (true, false) - plain) < 0.0005);
    CHECK (std::abs (middleOf (true, true) - plain) < 0.0005);
}
