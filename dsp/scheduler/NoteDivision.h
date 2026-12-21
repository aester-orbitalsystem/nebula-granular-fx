#pragma once

#include <array>
#include <cstddef>

namespace nebula
{

// A musical length. A quarter note is always the same; a bar depends on the time signature.
struct NoteLength
{
    double quarters = 0.0;
    double bars = 0.0;

    double inQuarters (double quartersPerBar) const { return quarters + bars * quartersPerBar; }
};

struct NoteDivision
{
    const char* name;   // T = triplet, D = dotted
    NoteLength length;
};

// Shortest to longest in 4/4. Projects store the index, so the order cannot change after a release.
inline constexpr std::array<NoteDivision, 19> noteDivisions { {
    { "1/64", { 1.0 / 16 } },
    { "1/32T", { 1.0 / 12 } },
    { "1/32", { 1.0 / 8 } },
    { "1/16T", { 1.0 / 6 } },
    { "1/32D", { 3.0 / 16 } },
    { "1/16", { 1.0 / 4 } },
    { "1/8T", { 1.0 / 3 } },
    { "1/16D", { 3.0 / 8 } },
    { "1/8", { 1.0 / 2 } },
    { "1/4T", { 2.0 / 3 } },
    { "1/8D", { 3.0 / 4 } },
    { "1/4", { 1.0 } },
    { "1/2T", { 4.0 / 3 } },
    { "1/4D", { 3.0 / 2 } },
    { "1/2", { 2.0 } },
    { "1/2D", { 3.0 } },
    { "1 BAR", { 0.0, 1.0 } },
    { "2 BARS", { 0.0, 2.0 } },
    { "4 BARS", { 0.0, 4.0 } },
} };

} // namespace nebula
