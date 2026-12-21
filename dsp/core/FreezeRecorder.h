#pragma once

#include "CaptureBuffer.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace nebula
{

// Records the input twice. FREEZE stops the second copy, so grains can keep reading it while the
// first copy goes on recording. After release, the second copy catches up a little at a time.
class FreezeRecorder
{
public:
    void prepare (std::size_t minimumFrames)
    {
        live.prepare (minimumFrames);
        held.prepare (minimumFrames);
        reset();
    }

    void reset()
    {
        live.clear();
        held.clear();
        state = State::following;
        time = heldAt = missingFrom = missingTo = 0;
    }

    void write (float l, float r)
    {
        // One bad sample from another plugin would otherwise be replayed by every grain.
        l = std::isfinite (l) ? l : 0.0f;
        r = std::isfinite (r) ? r : 0.0f;
        live.write (time, l, r);
        if (state == State::following)
            held.write (time, l, r);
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

    void freeze()
    {
        state = State::frozen;
        heldAt = time;
    }

    // New grains should use the live buffer from here. Existing ones may still read the held one.
    void release() { state = State::released; }

    // Call once no grain reads the held buffer any more.
    void follow()
    {
        missingFrom = missingFrom < missingTo ? missingFrom : heldAt;
        missingTo = time;
        state = State::following;
    }

    bool isFrozen() const { return state == State::frozen; }
    bool isReleased() const { return state == State::released; }

    const CaptureBuffer& source (bool useHeld) const { return useHeld ? held : live; }
    std::int64_t now() const { return time; }
    std::int64_t heldTime() const { return heldAt; }
    std::int64_t capacity() const { return live.capacity(); }

    // How far back from the freeze point the held buffer is complete.
    std::int64_t heldHistory() const
    {
        return missingFrom < missingTo ? heldAt - missingTo : held.capacity();
    }

private:
    static constexpr int catchUpSpeed = 128;

    enum class State { following, frozen, released };

    CaptureBuffer live, held;
    State state = State::following;
    std::int64_t time = 0;
    std::int64_t heldAt = 0;
    std::int64_t missingFrom = 0, missingTo = 0;
};

} // namespace nebula
