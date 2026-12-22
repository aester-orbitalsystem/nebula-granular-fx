#pragma once

#include <algorithm>
#include <cstddef>
#include <vector>

namespace nebula
{

// Cuts the work on one spectrum into small parts that run in order, so no single buffer has to carry it all.
template <typename Owner>
class SplitWork
{
public:
    using Work = void (Owner::*) (int which, int from, int to);

    void clear()
    {
        parts.clear();
        wholeCost = 0.0;
        done = 0;
    }

    // Costs are in nanoseconds for one item. They only need to be right roughly.
    void add (Work work, int which, int total, double cost)
    {
        const int most = std::max (1, static_cast<int> (partCost / cost));
        for (int from = 0; from < total; from += most)
        {
            const int to = std::min (total, from + most);
            parts.push_back ({ work, which, from, to, wholeCost });
            wholeCost += cost * (to - from);
        }
    }

    void restart() { done = 0; }

    // Runs the parts that are due once this share of the time has passed.
    void run (Owner& owner, double share)
    {
        for (const double due = wholeCost * share; done < parts.size() && parts[done].after < due; ++done)
            (owner.*parts[done].work) (parts[done].which, parts[done].from, parts[done].to);
    }

private:
    static constexpr double partCost = 12000.0;

    struct Part
    {
        Work work;
        int which, from, to;
        double after;   // the cost of all parts before this one
    };

    std::vector<Part> parts;
    double wholeCost = 0.0;
    std::size_t done = 0;
};

} // namespace nebula
