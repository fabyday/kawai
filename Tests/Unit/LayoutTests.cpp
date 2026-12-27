#include "Fixtures/WindowLab/Layout.h"

#include <array>
#include <cstddef>
#include <stdexcept>

void testLabLayout()
{
    using Kawai::Tests::WindowLab::Arrangement;
    using Kawai::Tests::WindowLab::calculateLayout;
    using Kawai::Tests::WindowLab::findSlot;
    using Kawai::Tests::WindowLab::Rect;
    using Kawai::Tests::WindowLab::SplitState;

    constexpr Rect WORK{-1920, -30, -1, 1010};
    constexpr int GAP = 32;
    const auto [main, upper, lower] = calculateLayout(WORK, Arrangement::MainLeft);
    if (main.m_left != WORK.m_left + GAP || main.m_right + GAP != upper.m_left ||
        main.m_top != WORK.m_top + GAP || main.m_bottom != WORK.m_bottom - GAP ||
        upper.m_top != main.m_top || upper.m_bottom + GAP != lower.m_top ||
        upper.m_left != lower.m_left || lower.m_right != WORK.m_right - GAP ||
        lower.m_bottom != main.m_bottom || upper.m_right != lower.m_right)
    {
        throw std::runtime_error("Nested split lost a gap or an outer edge");
    }
    const auto mirrored = calculateLayout(WORK, Arrangement::MainRight);
    if (mirrored[1].m_left != main.m_left || mirrored[1].m_right + GAP != mirrored[0].m_left ||
        mirrored[0].m_right != lower.m_right || mirrored[2].m_top != lower.m_top)
    {
        throw std::runtime_error("Mirroring changed a panel identity or vertical split");
    }
    if (findSlot(mirrored, main.m_left, main.m_top) != 1 ||
        findSlot(mirrored, mirrored[1].m_right, main.m_top) ||
        findSlot(mirrored, main.m_left, lower.m_top) != 2 ||
        findSlot(mirrored, main.m_left, main.m_bottom) || findSlot(mirrored, 0, 0))
    {
        throw std::runtime_error("Drop target must exclude gaps and outer edges");
    }
    SplitState state;
    using Visible = std::array<std::size_t, 3>;
    state.m_selected = 1;
    state.swapPanels(0, 2);
    if (state.getVisiblePanels() != Visible{3, 2, 1} || state.m_stack[0] != 0)
    {
        throw std::runtime_error("Dragging a stacked panel displaced its hidden neighbor");
    }
    state.m_selected = 0;
    state.swapPanels(1, 2);
    state.swapPanels(0, 0);
    if (state.getVisiblePanels() != Visible{0, 1, 2} || state.m_stack[1] != 3)
    {
        throw std::runtime_error("Stack selection or side swap lost a panel");
    }
    try
    {
        calculateLayout({0, 0, 1, 100}, Arrangement::MainLeft);
    }
    catch (const std::invalid_argument&)
    {
        return;
    }
    throw std::runtime_error("Accepted an empty panel");
}
