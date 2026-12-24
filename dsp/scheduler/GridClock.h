#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace nebula
{

// What the host says about the song. Positions are in quarter notes from the start of the song.
struct Transport
{
    double bpm = 120.0;
    double quartersPerBar = 4.0;
    bool playing = false;
    double position = 0.0;   // at the first sample of the next process call; used only while playing
    double barStart = 0.0;   // start of the current bar
    bool looping = false;
    double loopStart = 0.0;
    double loopEnd = 0.0;
};

// Follows the song and decides on which sample each grain starts in SYNC. While the song is
// stopped it keeps counting, so live input is still granulated in time.
class GridClock
{
public:
    void prepare (double newSampleRate)
    {
        sampleRate = newSampleRate;
        reset();
    }

    void reset()
    {
        song = {};
        origin = 0.0;
        lookahead = 0.0;
        jumpTo (0.0);
        findNextLine (0.0);
    }

    double quartersPerSample() const { return song.bpm / 60.0 / sampleRate; }
    double quartersPerBar() const { return song.quartersPerBar; }

    void setTransport (Transport t)
    {
        const auto valid = [] (double v, double low, double high) { return std::isfinite (v) && v >= low && v <= high; };
        constexpr double furthest = 1.0e7;
        if (! valid (t.bpm, 10.0, 1000.0)) t.bpm = song.bpm;
        if (! valid (t.quartersPerBar, 0.25, 64.0)) t.quartersPerBar = song.quartersPerBar;
        if (! valid (t.position, -furthest, furthest)) t.playing = false;
        if (! valid (t.barStart, -furthest, furthest)) t.barStart = 0.0;
        t.looping = t.looping && valid (t.loopStart, -furthest, furthest) && valid (t.loopEnd, -furthest, furthest)
                    && t.loopEnd - t.loopStart > 0.01;

        const double current = position();
        const bool starting = t.playing && ! song.playing;
        if (t.bpm != song.bpm)
            moveTo (current);
        song = t;
        if (! song.playing)
            return;

        // Bars count from the start of the song, unless an earlier time signature change moved them.
        const double newOrigin = t.barStart - std::round (t.barStart / t.quartersPerBar) * t.quartersPerBar;
        const bool barsMoved = std::abs (newOrigin - origin) > 1.0e-3;
        if (barsMoved)
            origin = newOrigin;

        const double errorMs = std::abs (t.position - current) * 60000.0 / t.bpm;
        if (starting || errorMs > jumpMs)
        {
            jumpTo (t.position);
            // The grain on the first line must not be lost to the lookahead when playback starts.
            findNextLine (starting ? 0.0 : lookahead);
        }
        else
        {
            // Hosts round their position. Small errors are ignored, and larger ones corrected
            // without playing a line twice.
            if (errorMs > toleranceMs)
                moveTo (t.position);
            if (barsMoved)
                findNextLine (lookahead);
        }
    }

    // Distance between grains, in quarter notes.
    void setStep (double quarters)
    {
        if (quarters == step)
            return;
        step = quarters;
        findNextLine (lookahead);
        // The new grid may share the line that has just played.
        while (origin + nextLine * step < lastPlayed + 1.0e-6)
            nextLine += 1.0;
    }

    // Grains start this many samples early, to make up for later delay.
    void setLookahead (double samples) { lookahead = samples; }

    // Quarter notes since the start of the song's first bar.
    double songPosition (double samplesAhead) const { return position() + samplesAhead * quartersPerSample() - origin; }

    // Seconds since the start of the song, at its tempo now.
    double seconds() const { return position() * 60.0 / song.bpm; }
    // Changes when the song starts, is moved to another place, or starts its loop again.
    unsigned jumps() const { return numJumps; }

    // Samples since the last line of another grid, seen from this many samples ahead. The step is in quarter notes.
    double sinceLine (double quarters, double samplesAhead) const
    {
        const double slack = roundingSamples * quartersPerSample();
        const double at = songPosition (samplesAhead) + slack;
        return std::max (0.0, at - std::floor (at / quarters) * quarters - slack) / quartersPerSample();
    }

    // Samples until its next line, at least 1.
    int untilLine (double quarters, double samplesAhead) const
    {
        const double left = quarters / quartersPerSample() - sinceLine (quarters, samplesAhead);
        return static_cast<int> (std::clamp (std::ceil (left - roundingSamples), 1.0, 1.0e9));
    }

    // Call when SYNC turns on, so lines that passed in FREE are not caught up.
    void restart() { findNextLine (lookahead); }

    bool isDue() const { return elapsed >= sampleOf (nextLine); }

    void grainStarted()
    {
        // Lines that were skipped by a correction count as played.
        const double line = std::max (nextLine, std::floor (lineAt (lookahead) + 1.0e-6));
        lastPlayed = origin + line * step;
        nextLine = line + 1.0;
    }

    // Quarter notes from the start of the song's first bar to the line that has just played, and its number.
    double playedPosition() const { return lastPlayed - origin; }
    std::int64_t playedLine() const { return std::llround (playedPosition() / step); }

    // Samples until the next grain or the end of the song's loop, from 1 to limit.
    int distance (int limit) const
    {
        const double next = std::min (sampleOf (nextLine), loops() ? loopEndSample() : 1.0e18);
        return static_cast<int> (std::clamp (next - elapsed, 1.0, static_cast<double> (limit)));
    }

    void advance (int samples)
    {
        elapsed += samples;
        if (loops() && elapsed >= loopEndSample())
        {
            jumpTo (song.loopStart + (position() - song.loopEnd));
            findNextLine (lookahead);
        }
    }

private:
    static constexpr double toleranceMs = 1.0;
    static constexpr double jumpMs = 20.0;
    static constexpr double roundingSamples = 1.0e-3;
    static constexpr double never = -1.0e18;

    double position() const { return anchor + elapsed * quartersPerSample(); }

    void moveTo (double quarters)
    {
        anchor = quarters;
        elapsed = 0.0;
    }

    void jumpTo (double quarters)
    {
        moveTo (quarters);
        lastPlayed = never;
        ++numJumps;
    }

    double lineAt (double samplesAhead) const
    {
        return (position() + samplesAhead * quartersPerSample() - origin) / step;
    }

    // Everything is counted from the anchor, so the result does not depend on the buffer size.
    double sampleOf (double line) const
    {
        return std::ceil ((origin + line * step - anchor) / quartersPerSample() - lookahead - roundingSamples);
    }

    // Loops only from inside: the song may be playing beyond its loop.
    bool loops() const { return song.playing && song.looping && anchor < song.loopEnd - 1.0e-6; }
    double loopEndSample() const { return std::ceil ((song.loopEnd - anchor) / quartersPerSample() - roundingSamples); }

    // The first line at or after the current position. One sample of slack covers a jump that lands
    // just past a line because a loop rarely ends exactly on a sample.
    void findNextLine (double samplesAhead)
    {
        nextLine = std::ceil (lineAt (samplesAhead) - (1.0 + roundingSamples) * quartersPerSample() / step);
    }

    double sampleRate = 48000.0;
    Transport song;
    double origin = 0.0;
    double step = 1.0;
    double lookahead = 0.0;
    double anchor = 0.0;    // song position when elapsed was zero
    double elapsed = 0.0;   // whole samples
    double nextLine = 0.0;
    unsigned numJumps = 0;
    double lastPlayed = never;   // song position of the last line that started a grain
};

} // namespace nebula
