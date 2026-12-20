#include "Fixtures/WindowLab/Layout.h"

#include <stdexcept>

void testLabLayout()
{
    using Kawai::Tests::WindowLab::Arrangement;
    using Kawai::Tests::WindowLab::calculateLayout;
    using Kawai::Tests::WindowLab::Rect;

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
