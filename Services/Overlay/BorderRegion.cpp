#include "BorderRegion.h"

#include <algorithm>
#include <stdexcept>

namespace Kawai::Services
{
namespace
{
Region createOutline(BorderShape shape, int inset)
{
    const int right = shape.m_width - inset;
    const int bottom = shape.m_height - inset;
    const int radius = shape.m_radius - inset;
    if (radius <= 0)
    {
        return Region(CreateRectRgn(inset, inset, right, bottom));
    }
    // GDI's rounded region excludes the final row and column of the bounding
    // rectangle. Keep its occupied pixels aligned with the square variant.
    const int diameter = 2 * radius;
    return Region(CreateRoundRectRgn(inset, inset, right + 1, bottom + 1, diameter, diameter));
}
} // namespace

void RegionDeleter::operator()(HRGN region) const noexcept
{
    if (!DeleteObject(region))
    {
        OutputDebugStringW(L"Could not release the border region.\n");
    }
}

Region createBorderRegion(BorderShape shape)
{
    const int shorter = std::min(shape.m_width, shape.m_height);
    if (shape.m_thickness < 1 || shorter <= 2LL * shape.m_thickness || shape.m_width > 65536 ||
        shape.m_height > 65536 || shape.m_radius < 0)
    {
        throw std::invalid_argument("Invalid border shape");
    }
    shape.m_radius = std::min(shape.m_radius, shorter / 2);
    auto outer = createOutline(shape, 0);
    const auto inner = createOutline(shape, shape.m_thickness);
    if (!outer || !inner || CombineRgn(outer.get(), outer.get(), inner.get(), RGN_DIFF) == ERROR)
    {
        throw std::runtime_error("Could not create focus border region");
    }
    return outer;
}
} // namespace Kawai::Services
