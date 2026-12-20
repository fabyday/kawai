#pragma once

#include "Policy.h"

#include <Windows.h>

#include <optional>

namespace Kawai::Demo
{
// The guest UI thread owns one non-activating, click-through window.
class Overlay
{
  public:
    Overlay();
    ~Overlay();
    Overlay(const Overlay&) = delete;
    Overlay& operator=(const Overlay&) = delete;

    void updateBorder(const Policy& policy);

  private:
    HWND m_window = nullptr;
    RECT m_bounds{};
    Foreground m_previous;
    std::optional<Border> m_border;
    int m_pixels = 0;
};
} // namespace Kawai::Demo
