#pragma once

// Where everything in the window stands, on its 1440 x 720 design. MAIN, ADV and FX share these lines, so a new panel or
// control takes its place from here. tests/layout_tests.cpp checks them and can draw them over the views.
namespace nebula::ui::grid
{

inline constexpr int margin = 28;     // from the window's edge to the first thing in it
inline constexpr int gutter = 16;     // between two panels, and between a panel and the buttons beside it
inline constexpr int padding = 20;    // from a panel's edge to what is in it, on every side
inline constexpr int gap = 12;        // between two boxes

// On each side, a column as wide as the box of PANIC: logo, IN and PANIC on the left, settings, OUT and BYPASS on the right.
inline constexpr int side = 48;
inline constexpr int leftAxis = margin + side / 2, rightAxis = 1440 - leftAxis;

// Between them, twelve columns for the panels.
inline constexpr int left = margin + side + gutter, right = 1440 - left;
inline constexpr int numColumns = 12, column = (right - left + gutter) / numColumns;
static_assert (column * numColumns == right - left + gutter);
constexpr int columnX (int first) { return left + first * column; }
constexpr int columnsWidth (int count) { return count * column - gutter; }

// Two rows, below the header, which stands midway between the window's edge and the panels.
inline constexpr int header = 92;
inline constexpr int top = header, bottom = 720 - margin;
inline constexpr int upperHeight = 256, lowerY = top + upperHeight + gutter, lowerHeight = bottom - lowerY;

// Inside a panel.
inline constexpr int boxHeight = 34;
inline constexpr int titleAxis = padding + boxHeight / 2;      // of the title and of what is beside it
inline constexpr int secondBox = 82, thirdBox = 144;           // the top of the boxes below, which have their name above them
inline constexpr int ringFromBottom = 126, ring = 80;          // the rings stand on one line, and their names end at the padding

// The buttons below: PANIC, FREEZE, RANDOM and BYPASS.
inline constexpr int buttonY = 624, buttonAxis = buttonY + side / 2;

} // namespace nebula::ui::grid
