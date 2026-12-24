#pragma once

#include "CaptureBuffer.h"
#include "Grain.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace nebula
{

// Works out what grains that already play will still play, from the moment when the next one starts. A search needs
// all of that at once, so it is prepared little by little before. That never changes the result, only when the work
// is done.
class GrainsAhead
{
public:
    static constexpr int most = 2048;   // samples compared

    std::vector<float> left, right, envelope;

    void prepare (std::size_t mostGrains)
    {
        playing.assign (mostGrains, {});
        for (auto* values : { &left, &right, &envelope })
            values->assign (static_cast<std::size_t> (most), 0.0f);
        clear();
    }

    void clear()
    {
        moment = -1;
        restarts = 0;
        empty();
    }

    // Works on what plays from "when" on, one sample out of newStep, up to frames of them. "ticks" calls are left to
    // do it. Only grains that read the live recording count.
    void prepare (const std::vector<Grain>& grains, const CaptureBuffer& source, std::int64_t now, std::int64_t when, int newStep, int frames, int newSatellite, int ticks)
    {
        if (when != moment || newStep != step || newSatellite != satellite)
        {
            if (moment >= 0 && ++restarts > mostRestarts)
                return;   // the moment keeps moving, so the work would be for nothing
            start (when, newStep, newSatellite);
        }
        look (grains, static_cast<int> (when - now), when, when);
        const int parts = (std::min (frames, most) + part - 1) / part;
        const auto waiting = static_cast<int> (std::count (isDone.begin(), isDone.begin() + parts, false));
        // A part has to wait where a grain reads up to its very start, which is not recorded before.
        int share = (waiting + ticks - 1) / ticks;
        for (int i = 0; i < parts && share > 0; ++i)
            if (! isDone[static_cast<std::size_t> (i)] && addPart (i, source, source, static_cast<int> (when - now), now))
                --share;
    }

    // Does the rest. Returns for how many samples something still plays, up to count.
    int finish (const std::vector<Grain>& grains, const CaptureBuffer& live, const CaptureBuffer& held, std::int64_t now, std::int64_t heldTime, int newStep, int count, int newSatellite)
    {
        if (moment != now || step != newStep || satellite != newSatellite || std::any_of (grains.begin(), grains.end(), [] (const Grain& g) { return g.active() && g.readsHeld; }))
            start (now, newStep, newSatellite);
        look (grains, 0, now, heldTime);
        for (int i = 0; i * part < count; ++i)
            if (! isDone[static_cast<std::size_t> (i)])
                addPart (i, live, held, 0, now);
        const int heard = std::min (count, sounding);
        // The caller compares whole groups, and nothing plays after the end.
        for (auto* values : { &left, &right, &envelope })
            std::fill (values->begin() + heard, values->begin() + std::max (heard, sounding), 0.0f);
        moment = -1;   // the grain that starts now changes everything
        restarts = 0;
        return heard;
    }

private:
    static constexpr int part = 32;   // samples compared
    static_assert (most % part == 0);
    static constexpr int mostRestarts = 2;

    void start (std::int64_t when, int newStep, int newSatellite)
    {
        empty();
        moment = when;
        step = newStep;
        satellite = newSatellite;
    }

    // Finds the grains that play "later" samples from now, and for how long. The ends are the times up to which they
    // may read by then.
    void look (const std::vector<Grain>& grains, int later, std::int64_t liveEnd, std::int64_t heldEnd)
    {
        numPlaying = 0;
        for (const auto& g : grains)
        {
            const int age = g.age + later;
            if (age >= g.length || age == 0 || g.fadeRemaining > 0 || g.backwards || g.satellite != satellite)
                continue;
            const auto longest = std::min<std::int64_t> (g.length - age, (g.readsHeld ? heldEnd : liveEnd) - g.startTime - age);
            const int n = static_cast<int> ((longest + step - 1) / step);
            if (n > 0 && numPlaying < playing.size())
                playing[numPlaying++] = { &g, n };
        }
    }

    // Adds all grains to one part, unless one reads what is not recorded yet.
    bool addPart (int which, const CaptureBuffer& live, const CaptureBuffer& held, int later, std::int64_t recorded)
    {
        const int from = which * part, to = from + part;
        const auto begin = playing.begin(), end = playing.begin() + static_cast<std::ptrdiff_t> (numPlaying);
        if (later > 0 && std::any_of (begin, end, [&] (const Playing& p) { return p.frames > from && p.grain->startTime + p.grain->age + later + static_cast<std::int64_t> (std::min (p.frames, to) - 1) * step >= recorded; }))
            return false;
        std::for_each (begin, end, [&] (const Playing& p)
        {
            const int n = std::min (p.frames, to);
            if (n <= from)
                return;
            const auto i = static_cast<std::size_t> (from);
            p.grain->addAhead (p.grain->readsHeld ? held : live, later + from * step, step, n - from, left.data() + i, right.data() + i, envelope.data() + i);
            sounding = std::max (sounding, n);
        });
        isDone[static_cast<std::size_t> (which)] = true;
        return true;
    }

    void empty()
    {
        for (auto* values : { &left, &right, &envelope })
            std::fill (values->begin(), values->begin() + sounding, 0.0f);
        sounding = 0;
        isDone.fill (false);
    }

    struct Playing { const Grain* grain; int frames; };   // samples compared

    std::vector<Playing> playing;
    std::size_t numPlaying = 0;
    std::int64_t moment = -1;
    int step = 1, satellite = -1, restarts = 0;
    int sounding = 0;   // samples compared, up to the last one that is not silent
    std::array<bool, most / part> isDone {};
};

} // namespace nebula
