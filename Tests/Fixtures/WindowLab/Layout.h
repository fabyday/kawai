#pragma once

#include <array>
#include <cstdint>

namespace Kawai::Tests::WindowLab
{
struct Rect
{
    int m_left;
    int m_top;
    int m_right;
    int m_bottom;
};

enum class Arrangement : std::uint8_t
{
    MainLeft,
    MainRight
};

// Returns physical work-area coordinates in resizable, fixed, borderless order.
// This fixture has no window handles and cannot modify a desktop.
std::array<Rect, 3> calculateLayout(Rect work, Arrangement arrangement);
} // namespace Kawai::Tests::WindowLab
