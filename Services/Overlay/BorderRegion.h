#pragma once

#include <Windows.h>

#include <memory>
#include <type_traits>

namespace Kawai::Services
{
struct RegionDeleter
{
    void operator()(HRGN region) const noexcept;
};

using Region = std::unique_ptr<std::remove_pointer_t<HRGN>, RegionDeleter>;

struct BorderShape
{
    int m_width;
    int m_height;
    int m_thickness;
    int m_radius;
    bool operator==(const BorderShape&) const = default;
};

// Creates an owned, hollow region in window-local physical pixels.
Region createBorderRegion(BorderShape shape);
} // namespace Kawai::Services
