#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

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

using Slots = std::array<Rect, 3>;
std::optional<std::size_t> findSlot(const Slots& slots, int x, int y);

// The first slot owns two pages. A swap moves only the visible page.
struct SplitState
{
    std::array<std::size_t, 2> m_stack{0, 1};
    std::array<std::size_t, 2> m_side{2, 3};
    std::size_t m_selected = 0;

    std::array<std::size_t, 3> getVisiblePanels() const;
    void swapPanels(std::size_t source, std::size_t target);
};
} // namespace Kawai::Tests::WindowLab
