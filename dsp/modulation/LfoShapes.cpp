#include "LfoShapes.h"

#include <vector>

// CHAOS must draw the same path on every computer, and a product and a sum rounded together would change it.
#if defined(__clang__)
#pragma STDC FP_CONTRACT OFF
#endif

namespace nebula
{

namespace
{
// A place of a shape, and how it goes on to the next one: 0 straight, above 0 late, below 0 early.
struct Point
{
    double x, y, bend = 0.0;
};
using Points = std::vector<Point>;
constexpr double soft = 100.0;   // or like half a wave

// Steps of the same length.
Points steps (std::initializer_list<double> heights)
{
    Points p;
    const auto count = static_cast<double> (heights.size());
    double i = 0.0;
    for (const double y : heights)
    {
        p.push_back ({ i / count, y });
        p.push_back ({ (i + 1.0) / count, y });
        i += 1.0;
    }
    return p;
}

// Hits on some of eight steps. Each dies away over two of them.
struct Hit { int step; double height; };
Points hits (std::initializer_list<Hit> list)
{
    Points p;
    for (const auto [step, height] : list)
    {
        if (step > 0)
            p.push_back ({ step / 8.0, -1.0 });
        p.push_back ({ step / 8.0, height, -3.0 });
        p.push_back ({ (step + 2) / 8.0, -1.0 });
    }
    return p;
}

template <typename Make>
Points series (int count, Make&& make)
{
    Points p;
    for (int i = 0; i < count; ++i)
        p.push_back (make (i));
    return p;
}

// The shapes that are not formulas. A drawn one would be the same kind of list.
Points pointsOf (LfoShape shape)
{
    switch (shape)
    {
        case LfoShape::rise:    return { { 0, -1, 2.6 }, { 0.8, 1, soft }, { 1, -1 } };
        case LfoShape::pluck:   return { { 0, 1, -4 }, { 1, -1 } };
        case LfoShape::breath:  return { { 0, -1, soft }, { 0.35, 1 }, { 0.45, 1, soft }, { 0.85, -1 }, { 1, -1 } };
        case LfoShape::heart:   return { { 0, -1, soft }, { 0.09, 1, soft }, { 0.2, -0.7, soft }, { 0.29, 0.45, soft }, { 0.45, -1 }, { 1, -1 } };
        case LfoShape::bounce:  return { { 0, 1, 2 }, { 0.3, -1, -2 }, { 0.45, 0.3, 2 }, { 0.6, -1, -2 }, { 0.7, -0.35, 2 }, { 0.8, -1, -2 }, { 0.86, -0.7, 2 }, { 0.92, -1 }, { 1, -1 } };
        case LfoShape::pulse:   return { { 0, 1 }, { 0.18, 1 }, { 0.18, -1 }, { 1, -1 } };
        case LfoShape::threeThreeTwo: return hits ({ { 0, 1 }, { 3, 1 }, { 6, 1 } });
        case LfoShape::stairs:  return steps ({ -1, -0.33, 0.33, 1 });
        case LfoShape::pyramid: return steps ({ -1, -0.33, 0.33, 1, 1, 0.33, -0.33, -1 });
        case LfoShape::gallop:  return hits ({ { 0, 1 }, { 4, 0.6 }, { 6, 0.6 } });
        case LfoShape::ripple:  return series (13, [] (int i) { return Point { i / 12.0, (i % 2 == 0 ? 1 : -1) * (1.0 - i / 12.0), soft }; });
        case LfoShape::tremor:  return series (17, [] (int i) { return Point { i / 16.0, 0.72 * std::sin (2.0 * std::numbers::pi * i / 16.0) + (i % 2 == 0 ? -0.28 : 0.28), soft }; });
        case LfoShape::spiral:  return series (12, [] (int i) { return Point { std::pow (i / 11.0, 1.9), i % 2 == 0 ? 1.0 : -1.0, soft }; });
        case LfoShape::echoes:  return { { 0, 1, -3 }, { 0.25, -1 }, { 0.25, 0.45, -3 }, { 0.5, -1 }, { 0.5, 0.05, -3 }, { 0.75, -1 }, { 0.75, -0.35, -3 }, { 1, -1 } };
        case LfoShape::eclipse: return { { 0, 1 }, { 0.36, 1, soft }, { 0.5, -1, soft }, { 0.64, 1 }, { 1, 1 } };
        case LfoShape::hills:   return { { 0, -1, -2 }, { 0.25, 0.2, 2 }, { 0.5, -1, -2 }, { 0.75, 1, 2 }, { 1, -1 } };
        case LfoShape::sine: case LfoShape::triangle: case LfoShape::rampUp: case LfoShape::rampDown: case LfoShape::square:
        case LfoShape::floating: case LfoShape::chaos: case LfoShape::leaps: break;
    }
    return {};
}

double along (const Points& points, double x)
{
    std::size_t i = 0;
    while (i + 2 < points.size() && x >= points[i + 1].x)
        ++i;
    const auto &from = points[i], &to = points[i + 1];
    const double t = std::clamp ((x - from.x) / std::max (1.0e-6, to.x - from.x), 0.0, 1.0);
    const double part = from.bend == soft ? 0.5 - 0.5 * std::cos (std::numbers::pi * t)
                        : from.bend > 0.0 ? std::pow (t, from.bend)
                        : from.bend < 0.0 ? 1.0 - std::pow (1.0 - t, -from.bend)
                                          : t;
    return from.y + (to.y - from.y) * part;
}

// One cycle of a shape and what lies under it. SMOOTH is an average around each place, taken twice, and with the sums
// of sums any width of it costs the same. So it needs no table for each setting, and automation stays exact.
class Cycle
{
public:
    explicit Cycle (LfoShape shape) : points (pointsOf (shape)), formula (shape)
    {
        double sum = 0.0, sumOfSums = 0.0;
        for (std::size_t i = 0; i < size; ++i)
        {
            constexpr double inside = 1.0e-9;   // on this side of a jump
            const auto left = static_cast<double> (i);
            auto& cell = cells[i];
            cell.from = at ((left + inside) / size);
            cell.slope = (at ((left + 1.0 - inside) / size) - cell.from) * size;
            cell.sum = sum;
            cell.sumOfSums = sumOfSums;
            sumOfSums = cell.twice (1.0 / size);
            sum = cell.once (1.0 / size);
        }
        whole = sum;
        wholeOfSums = sumOfSums;
    }

    double at (double x) const { return points.empty() ? static_cast<double> (lfoValue (formula, x)) : along (points, x); }

    // `half` is where LEAN puts the middle of the cycle, and `width` is of each of the two averages.
    double smooth (double x, double half, double width) const
    {
        const auto sums = [&] (double place) { return under (place, half); };
        return (sums (x + width) - 2.0 * sums (x) + sums (x - width)) / (width * width);
    }

private:
    static constexpr std::size_t size = 600;   // so that every jump of a shape lies between two cells
    struct Cell
    {
        double from, slope, sum, sumOfSums;
        double once (double t) const { return sum + t * (from + 0.5 * slope * t); }
        double twice (double t) const { return sumOfSums + t * (sum + t * (0.5 * from + slope * t / 6.0)); }
    };
    struct Sums { double once, twice; };

    Sums sumsTo (double x) const
    {
        const auto i = std::min (size - 1, static_cast<std::size_t> (x * size));
        const double t = x - static_cast<double> (i) / size;
        return { cells[i].once (t), cells[i].twice (t) };
    }

    // The same, up to a place of the cycle that LEAN has bent: each half of the shape is stretched or squeezed.
    Sums leanedTo (double x, double half) const
    {
        const auto middle = sumsTo (0.5);
        const double before = 2.0 * half, after = 2.0 * (1.0 - half);
        if (x < half)
        {
            const auto s = sumsTo (x / before);
            return { before * s.once, before * before * s.twice };
        }
        const double past = x - half, place = 0.5 + past / after;
        const auto s = place < 1.0 ? sumsTo (place) : Sums { whole, wholeOfSums };
        // The second sum starts again at the middle, on top of the first sum there.
        return { before * middle.once + after * (s.once - middle.once),
                 before * before * middle.twice + before * middle.once * past + after * after * (s.twice - middle.twice - middle.once * past / after) };
    }

    // The sum of sums from 0 to any place, over as many cycles as that takes.
    double under (double x, double half) const
    {
        const double n = std::floor (x);
        const auto cycle = leanedTo (1.0, half);
        return leanedTo (x - n, half).twice + n * cycle.once * (x - n) + n * cycle.twice + 0.5 * n * (n - 1.0) * cycle.once;
    }

    Points points;
    LfoShape formula;
    std::array<Cell, size> cells {};
    double whole = 0.0, wholeOfSums = 0.0;
};

// Lorenz's equations: a path that circles one centre, then the other, and never repeats.
constexpr int placesPerCycle = 64, cyclesOfPath = 512;

std::vector<ChaosPlace> makePath()
{
    struct V { double x, y, z; };
    const auto speed = [] (V v) { return V { 10.0 * (v.y - v.x), v.x * (36.0 - v.z) - v.y, v.x * v.y - 8.0 / 3.0 * v.z }; };
    const auto moved = [] (V v, V by, double t) { return V { v.x + t * by.x, v.y + t * by.y, v.z + t * by.z }; };
    constexpr int stepsPerPlace = 5, before = 900, size = placesPerCycle * cyclesOfPath;
    constexpr double step = 0.65 / placesPerCycle / stepsPerPlace;
    V p { 1.0, 1.0, 20.0 };
    std::vector<ChaosPlace> path;
    path.reserve (static_cast<std::size_t> (size + placesPerCycle));
    for (int i = -before; i < size + placesPerCycle; ++i)
    {
        for (int j = 0; j < stepsPerPlace; ++j)
        {
            const V a = speed (p), b = speed (moved (p, a, 0.5 * step)), c = speed (moved (p, b, 0.5 * step)), d = speed (moved (p, c, step));
            const V sum { a.x + 2.0 * b.x + 2.0 * c.x + d.x, a.y + 2.0 * b.y + 2.0 * c.y + d.y, a.z + 2.0 * b.z + 2.0 * c.z + d.z };
            p = moved (p, sum, step / 6.0);
        }
        const auto within = [] (double v) { return static_cast<float> (std::clamp (v, -1.0, 1.0)); };
        if (i >= 0)
            path.push_back ({ within (p.x / 23.5), within ((p.z - 34.0) / 29.0), within (p.y / 33.0) });
    }
    // It is read in a loop, so it fades over one cycle from what would come next into its start.
    for (int i = 0; i < placesPerCycle; ++i)
    {
        const float t = static_cast<float> (i) / placesPerCycle, part = t * t * (3.0f - 2.0f * t);
        const auto next = path[static_cast<std::size_t> (size + i)];
        auto& at = path[static_cast<std::size_t> (i)];
        at = { next.side + (at.side - next.side) * part, next.height + (at.height - next.height) * part, next.depth + (at.depth - next.depth) * part };
    }
    path.resize (static_cast<std::size_t> (size));
    return path;
}

struct Bank
{
    std::vector<Cycle> cycles;
    std::vector<ChaosPlace> path = makePath();
    Bank()
    {
        for (int i = 0; i < firstLivingShape; ++i)
            cycles.emplace_back (static_cast<LfoShape> (i));
    }
};

const Bank& bank()
{
    static const Bank made;
    return made;
}

// A number from -1 to 1 that belongs to a whole number.
double dice (std::int64_t number)
{
    auto n = static_cast<std::uint32_t> (number) ^ 0x9e3779b9u;
    n *= 0x85ebca6bu;
    n ^= n >> 13;
    n *= 0xc2b2ae35u;
    n ^= n >> 16;
    return n / 2147483648.0 - 1.0;
}

std::int64_t wholeOf (double x) { return static_cast<std::int64_t> (std::floor (x)); }

// From one number of the dice to the next, without corners.
double softDice (double x)
{
    const auto i = wholeOf (x);
    const double t = x - std::floor (x), from = dice (i);
    return from + (dice (i + 1) - from) * t * t * (3.0 - 2.0 * t);
}

double floatingAt (double x, double wild)
{
    return (0.4 + 0.5 * wild) * softDice (2.0 * x) + 0.45 * wild * softDice (5.3 * x + 900.0) + 0.3 * wild * wild * softDice (13.7 * x + 1700.0);
}

ChaosPlace pathAt (double cycles)
{
    const auto& path = bank().path;
    const double size = static_cast<double> (path.size());
    const double place = cycles * placesPerCycle - std::floor (cycles * placesPerCycle / size) * size;
    const auto i = std::min (path.size() - 1, static_cast<std::size_t> (place));
    const auto t = static_cast<float> (place - static_cast<double> (i));
    const auto &a = path[i], &b = path[(i + 1) % path.size()];
    return { a.side + (b.side - a.side) * t, a.height + (b.height - a.height) * t, a.depth + (b.depth - a.depth) * t };
}

// Below three quarters of FLARE it stays nearer to the middle, down to a fifth of the way.
double chaosAt (double x, double wild)
{
    const auto p = pathAt (x);
    const double calm = std::min (1.0, 0.2 + 0.8 * wild / 0.75);
    const double turn = chaosTurn (static_cast<float> (wild));
    return calm * ((1.0 - turn) * 0.7 * p.height + turn * p.side);
}

// One value for each cycle. Above half of FLARE, some cycles are cut in 2 or 4. SMOOTH is the time to glide there.
double leapsAt (double x, double wild, double smooth)
{
    struct Leap { double value, since, start; };
    const auto leap = [wild] (double at)
    {
        const auto i = wholeOf (at);
        const bool isCut = wild > 0.5 && dice (i + 5000) < 3.0 * (wild - 0.5) - 1.0;
        const int cuts = ! isCut ? 1 : dice (i + 7000) > 0.0 ? 4 : 2;
        const double inside = (at - std::floor (at)) * cuts;
        const int j = std::min (cuts - 1, static_cast<int> (inside));
        return Leap { (0.2 + 0.8 * wild) * dice (4 * i + j), inside - j, std::floor (at) + static_cast<double> (j) / cuts };
    };
    const auto now = leap (x);
    if (smooth < 0.001 || now.since >= smooth)
        return now.value;
    const double before = leap (now.start - 1.0e-6).value;
    return before + (now.value - before) * (0.5 - 0.5 * std::cos (std::numbers::pi * now.since / smooth));
}

// START picks another passage of the same path.
double passageOf (const LfoParams& lfo, std::size_t number, double cycles)
{
    return cycles + 7.0 * std::round (360.0 * static_cast<double> (lfo.phase)) + 131.0 * static_cast<double> (number);
}

double livingValue (const LfoParams& lfo, double x)
{
    const double wild = lfo.wild, smooth = lfo.smooth;
    if (lfo.shape == LfoShape::leaps)
        return leapsAt (x, wild, smooth);
    const auto at = lfo.shape == LfoShape::chaos ? chaosAt : floatingAt;
    if (smooth < 0.001)
        return at (x, wild);
    double sum = 0.0;
    for (int i = -4; i <= 4; ++i)
        sum += std::clamp (at (x + 0.09 * smooth * i, wild), -1.0, 1.0);
    return sum / 9.0;
}
}

float chaosTurn (float wild) { return wild * wild * (3.0f - 2.0f * wild); }

ChaosPlace chaosPlace (const LfoParams& lfo, std::size_t number, double cycles) { return pathAt (passageOf (lfo, number, cycles)); }

void prepareLfoShapes() { bank(); }

float lfoValue (const LfoParams& lfo, std::size_t number, double cycles)
{
    if (isLiving (lfo.shape))
        return static_cast<float> (std::clamp (livingValue (lfo, passageOf (lfo, number, cycles)), -1.0, 1.0));
    const double x = cycles + lfo.phase;
    if (lfo.shape <= LfoShape::square && lfo.lean == 0.0f && lfo.smooth == 0.0f)
        return lfoValue (lfo.shape, x);   // as in the first versions, to the last bit
    const auto& cycle = bank().cycles[static_cast<std::size_t> (lfo.shape)];
    const double place = x - std::floor (x), half = 0.5 + 0.44 * lfo.lean;
    const double width = 0.5 * lfo.smooth;
    const double value = width < 0.0005 ? cycle.at (place < half ? 0.5 * place / half : 0.5 + 0.5 * (place - half) / (1.0 - half))
                                        : cycle.smooth (place, half, width);
    return static_cast<float> (std::clamp (value, -1.0, 1.0));
}

} // namespace nebula
