#pragma once

#include "CaptureBuffer.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>

namespace nebula
{

// Records the input twice. FREEZE stops the second copy, so grains can keep reading it while the
// first copy goes on recording. After release, the second copy catches up a little at a time.
//
// The second copy can also repeat its end: then it goes on by itself, as if that part were played again
// and again. It has its own time, heldTime(), which stands still unless it repeats.
class FreezeRecorder
{
public:
    // fadeFrames is the crossfade between two passes of a repeated part.
    void prepare (std::size_t minimumFrames, int fadeFrames)
    {
        fade = std::max (1, fadeFrames);
        live.prepare (minimumFrames);
        held.prepare (minimumFrames);
        reset();
    }

    void reset()
    {
        live.clear();
        held.clear();
        start();
    }

    // The same, but the recording is cleared little by little, because all of it at once would take too long for the
    // audio thread. Nothing may be read until clearMore() has returned false.
    void startToClear()
    {
        start();
        oldTo = 0;
    }

    // Call after writing numSamples. Returns whether something of the old recording is left.
    bool clearMore (int numSamples)
    {
        const auto oldest = time - live.capacity();   // new sound has replaced what came before
        const auto from = std::max (oldest, oldTo - static_cast<std::int64_t> (numSamples) * clearSpeed);
        live.clear (from, oldTo);
        held.clear (from, oldTo);
        oldTo = from;
        return oldTo > oldest;
    }

    // Samples until then, at least 1.
    std::int64_t untilClear() const { return std::max<std::int64_t> (1, (oldTo - time + live.capacity() + clearSpeed) / (clearSpeed + 1)); }

    void write (float l, float r)
    {
        // One bad sample from another plugin would otherwise be replayed by every grain.
        l = std::isfinite (l) ? l : 0.0f;
        r = std::isfinite (r) ? r : 0.0f;
        live.write (time, l, r);
        if (state == State::following)
            held.write (time, l, r);
        else if (looping)
            repeat (l, r);
        else if (tail > 0)
            writeTail (l, r);
        ++time;
    }

    // Copies part of what the held buffer missed, newest first. Call after writing numSamples.
    void catchUp (int numSamples)
    {
        if (state == State::released)
            return;
        // Anything older than this has already been overwritten in the live buffer.
        missingFrom = std::max (missingFrom, time - live.capacity());
        if (missingFrom >= missingTo)
            return;
        const auto from = std::max (missingFrom, missingTo - static_cast<std::int64_t> (numSamples) * catchUpSpeed);
        held.copyFrom (live, from, missingTo);
        missingTo = from;
    }

    // True if a freeze now would have at least this much history to play.
    bool canFreeze (std::int64_t historyNeeded) const
    {
        return state == State::following && time >= historyNeeded && (missingFrom >= missingTo || time - missingTo >= historyNeeded);
    }

    // Samples after which canFreeze() may turn true, at least 1.
    std::int64_t untilHistory (std::int64_t historyNeeded) const
    {
        std::int64_t left = historyNeeded - time;
        if (missingFrom < missingTo)   // catching up adds to the history at both ends
            left = std::max (left, std::min (historyNeeded - (time - missingTo), missingTo - missingFrom) / (catchUpSpeed + 1));
        return std::max<std::int64_t> (1, left);
    }

    void freeze()
    {
        state = State::frozen;
        frozenAt = heldAt = time;
        looping = tailRepeats = false;
        tail = tailLength = fade;
    }

    // While frozen: repeats the last frames before heldTime(), or fewer if the held buffer has fewer. A part that
    // already repeats can become shorter.
    void startLoop (std::int64_t frames)
    {
        while (frames + fade > heldHistory())
            frames /= 2;
        if (frames < 2 * fade)
            return;
        // What follows the part: its next pass, the tail kept after it or, right after freeze(), the input.
        followsBy = looping ? loopLength : 0;
        followsInput = ! looping && tail == fade && ! tailRepeats;
        looping = true;
        tail = 0;
        tailLength = fade;
        loopLength = frames;
        loopedAt = heldAt;

        // Both sides of the crossfade add up in level when they are alike, and in power when they are not.
        double product = 0.0, before = 1.0e-9, after = 1.0e-9;
        for (std::int64_t i = heldAt - fade; i < heldAt; ++i)
        {
            const double a = static_cast<double> (held.readLeft (i)) + held.readRight (i);
            const double b = static_cast<double> (held.readLeft (i - frames)) + held.readRight (i - frames);
            product += a * b;
            before += a * a;
            after += b * b;
        }
        alike = static_cast<float> (std::clamp (product / std::sqrt (before * after), 0.0, 1.0));
    }

    // Holds the moment that the repeated part has reached. Grains already playing may still read the given
    // number of frames after it.
    void stopLoop (std::int64_t framesInUse)
    {
        looping = false;
        tailRepeats = true;
        tail = tailLength = static_cast<int> (std::max<std::int64_t> (fade, framesInUse));
    }

    // False for a moment after a change, while the next crossfade is being prepared.
    bool canStartLoop() const { return tail == 0 || (tail == fade && ! tailRepeats); }
    bool canChangeLoop() const { return heldAt - loopedAt >= fade; }
    // Samples until then, at least 1.
    std::int64_t untilLoopCanChange() const { return std::max<std::int64_t> (1, looping ? fade - (heldAt - loopedAt) : tail); }
    bool isLooping() const { return looping; }
    int fadeLength() const { return fade; }

    // New grains should use the live buffer from here. Existing ones may still read the held one.
    void release() { state = State::released; }

    // Call once no grain reads the held buffer any more.
    void follow()
    {
        missingFrom = missingFrom < missingTo ? missingFrom : frozenAt;
        missingTo = time;
        state = State::following;
        looping = false;
        tail = 0;
    }

    bool isFrozen() const { return state == State::frozen; }
    bool isReleased() const { return state == State::released; }

    const CaptureBuffer& source (bool useHeld) const { return useHeld ? held : live; }
    std::int64_t now() const { return time; }
    std::int64_t heldTime() const { return heldAt; }
    std::int64_t capacity() const { return live.capacity(); }

    // How far back from heldTime() the held buffer is complete.
    std::int64_t heldHistory() const
    {
        const auto atFreeze = missingFrom < missingTo ? frozenAt - missingTo : held.capacity();
        return std::min (atFreeze + (heldAt - frozenAt), held.capacity() - tailLength);
    }

private:
    static constexpr int catchUpSpeed = 128;
    static constexpr int clearSpeed = 256;

    void start()
    {
        state = State::following;
        time = frozenAt = heldAt = missingFrom = missingTo = 0;
        looping = false;
        tail = tailLength = 0;
    }

    // One frame of the repeated part. A pass begins with a crossfade from what followed the part.
    void repeat (float l, float r)
    {
        const auto pass = heldAt - loopedAt;
        float left = held.readLeft (heldAt - loopLength), right = held.readRight (heldAt - loopLength);
        // Later passes copy the first one, crossfade included.
        if (pass < fade)
        {
            const double angle = 0.5 * std::numbers::pi * (static_cast<double> (pass) + 0.5) / fade;
            const auto in = static_cast<float> (std::sin (angle)), out = static_cast<float> (std::cos (angle));
            const float scale = 1.0f / std::sqrt (1.0f + 2.0f * alike * in * out);
            left = scale * (in * left + out * (followsInput ? l : held.readLeft (heldAt - followsBy)));
            right = scale * (in * right + out * (followsInput ? r : held.readRight (heldAt - followsBy)));
        }
        held.write (heldAt, left, right);
        ++heldAt;
    }

    // While a moment is held, keeps what came after it for a later crossfade.
    void writeTail (float l, float r)
    {
        const auto at = heldAt + tailLength - tail;
        if (tailRepeats)
            held.write (at, held.readLeft (at - loopLength), held.readRight (at - loopLength));
        else
            held.write (at, l, r);
        --tail;
    }

    enum class State { following, frozen, released };

    CaptureBuffer live, held;
    State state = State::following;
    std::int64_t time = 0;
    std::int64_t frozenAt = 0;   // when FREEZE began
    std::int64_t heldAt = 0;
    bool looping = false;
    std::int64_t loopLength = 0;
    std::int64_t loopedAt = 0;   // heldAt when the loop started
    float alike = 0.0f;
    bool followsInput = false;
    std::int64_t followsBy = 0;
    int fade = 1;
    int tailLength = 0;          // frames kept after heldAt while a moment is held
    int tail = 0;                // those still to write
    bool tailRepeats = false;
    std::int64_t missingFrom = 0, missingTo = 0;
    std::int64_t oldTo = 0;      // what clearMore() still has to clear ends here
};

} // namespace nebula
