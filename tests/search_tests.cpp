#include <doctest.h>

#include "scheduler/GrainScheduler.h"
#include "spectrum/LikenessSearch.h"

#include <cmath>
#include <vector>

using namespace nebula;

namespace
{
struct Best { int place = -1; float likeness = 0.0f; };

struct Comparison
{
    std::vector<float> playedLeft, playedRight, envelope, left, right, power;

    float at (int place) const
    {
        float product = 0.0f, energy = 0.0f;
        for (std::size_t i = 0; i < envelope.size(); ++i)
        {
            const auto k = i + static_cast<std::size_t> (place);
            product += playedLeft[i] * left[k] + playedRight[i] * right[k];
            energy += envelope[i] * power[k];
        }
        return product / std::sqrt (energy + 1.0e-9f);
    }

    void consider (Best& best, int place) const
    {
        if (const float likeness = at (place); likeness > best.likeness)
            best = { place, likeness };
    }
};
}

TEST_CASE ("the quick search finds the same place as comparing all of them")
{
    constexpr int count = 880, places = 551;
    LikenessSearch search;
    search.prepare (count + places);
    Random random;
    long checked = 0, all = 0;
    for (int run = 0; run < 60; ++run)
    {
        random.seed (static_cast<std::uint64_t> (run));
        const auto noise = [&] { return 2.0f * random.next() - 1.0f; };
        Comparison c;
        // Held notes, noise, a quiet sound before a loud one, and silence.
        const int kind = run % 4;
        const double turn = 0.02 + 0.5 * static_cast<double> (random.next());
        for (int i = 0; i < count + places - 1; ++i)
        {
            const auto wave = static_cast<float> (std::sin (turn * i) + 0.4 * std::sin (2.51 * turn * i));
            const float level = kind == 2 && i < 700 ? 1.0e-4f : 0.5f;
            c.left.push_back (kind == 3 ? 0.0f : level * (kind == 1 ? noise() : wave + 0.01f * noise()));
            c.right.push_back (kind == 3 ? 0.0f : level * (kind == 1 ? noise() : 0.3f * wave));
            c.power.push_back (c.left.back() * c.left.back() + c.right.back() * c.right.back());
        }
        for (int i = 0; i < count; ++i)
        {
            const float window = 1.0f - static_cast<float> (i) / count;
            c.envelope.push_back (3.0f * window);
            c.playedLeft.push_back (window * static_cast<float> (std::sin (turn * i + 1.0)));
            c.playedRight.push_back (window * 0.3f * noise());
        }
        Best slow, quick;
        for (int i = 0; i < places; ++i)
            c.consider (slow, i);
        search.find ({ c.playedLeft.data(), c.playedRight.data(), c.envelope.data(), count }, { c.left.data(), c.right.data(), c.power.data(), places },
                     0.0f, [&] (int place) { c.consider (quick, place); ++checked; });
        CHECK (quick.place == slow.place);
        CHECK (quick.likeness == slow.likeness);
        all += places;
    }
    CHECK (checked * 10 < all);
}
