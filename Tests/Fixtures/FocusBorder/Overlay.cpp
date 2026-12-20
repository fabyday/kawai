#include "Overlay.h"

#include <dwmapi.h>

#include <iterator>
#include <memory>
#include <stdexcept>
#include <string_view>
#include <system_error>
#include <type_traits>

namespace Kawai::Demo
{
namespace
{
constexpr wchar_t CLASS_NAME[] = L"Kawai.FocusBorder.Demo";

[[noreturn]] void throwWindowsError(const char* operation)
{
    const DWORD code = GetLastError();
    throw std::system_error(static_cast<int>(code), std::system_category(), operation);
}

LRESULT CALLBACK paintOverlay(HWND window, UINT message, WPARAM parameter, LPARAM data)
{
    if (message != WM_PAINT)
    {
        return DefWindowProcW(window, message, parameter, data);
    }
    PAINTSTRUCT paint{};
    const HDC dc = BeginPaint(window, &paint);
    if (dc)
    {
        const auto color = static_cast<COLORREF>(GetWindowLongPtrW(window, GWLP_USERDATA));
        if (SetDCBrushColor(dc, color) == CLR_INVALID ||
            !FillRect(dc, &paint.rcPaint, static_cast<HBRUSH>(GetStockObject(DC_BRUSH))))
        {
            OutputDebugStringW(L"Could not paint focus border.\n");
        }
        EndPaint(window, &paint);
    }
    else
    {
        OutputDebugStringW(L"BeginPaint failed for focus border.\n");
    }
    return 0;
}

Foreground inspectWindow(HWND window, RECT& bounds)
{
    if (!window || !IsWindowVisible(window))
    {
        return {};
    }
    wchar_t name[256]{};
    DWORD cloaked = 0;
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    const HMONITOR monitor = MonitorFromWindow(window, MONITOR_DEFAULTTONULL);
    // A foreground handle can vanish between queries. Hide until the next sample.
    if (!monitor || !GetMonitorInfoW(monitor, &info) ||
        !GetClassNameW(window, name, static_cast<int>(std::size(name))) ||
        FAILED(DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) ||
        FAILED(DwmGetWindowAttribute(window, DWMWA_EXTENDED_FRAME_BOUNDS, &bounds, sizeof(bounds))))
    {
        return {};
    }
    const std::wstring_view className(name);
    const RECT& area = info.rcMonitor;
    return {.m_visible = true,
            .m_minimized = IsIconic(window) != FALSE,
            .m_cloaked = cloaked != 0,
            .m_shell = window == GetShellWindow() || className == L"Progman" ||
                       className == L"WorkerW" || className == L"Shell_TrayWnd" ||
                       className == L"Shell_SecondaryTrayWnd",
            .m_tool = (GetWindowLongPtrW(window, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) != 0,
            .m_fullscreen = !IsZoomed(window) && bounds.left <= area.left &&
                            bounds.top <= area.top && bounds.right >= area.right &&
                            bounds.bottom >= area.bottom};
}

struct RegionDeleter
{
    void operator()(HRGN region) const noexcept
    {
        if (!DeleteObject(region))
        {
            OutputDebugStringW(L"Could not release the border region.\n");
        }
    }
};

void applyRing(HWND window, int width, int height, int pixels)
{
    using Region = std::unique_ptr<std::remove_pointer_t<HRGN>, RegionDeleter>;
    Region outer(CreateRectRgn(0, 0, width, height));
    Region inner(CreateRectRgn(pixels, pixels, width - pixels, height - pixels));
    if (!outer || !inner || CombineRgn(outer.get(), outer.get(), inner.get(), RGN_DIFF) == ERROR)
    {
        throw std::runtime_error("Could not create focus border region");
    }
    // Windows takes ownership only when SetWindowRgn succeeds.
    const HRGN ring = outer.release();
    if (!SetWindowRgn(window, ring, TRUE))
    {
        outer.reset(ring);
        throw std::runtime_error("Could not set focus border region");
    }
}
} // namespace

Overlay::Overlay()
{
    WNDCLASSW type{};
    type.hInstance = GetModuleHandleW(nullptr);
    type.lpfnWndProc = paintOverlay;
    type.lpszClassName = CLASS_NAME;
    if (!RegisterClassW(&type))
    {
        throwWindowsError("RegisterClassW");
    }
    constexpr DWORD STYLES =
        WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW;
    m_window = CreateWindowExW(STYLES, CLASS_NAME, L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr,
                               type.hInstance, nullptr);
    if (!m_window || !SetLayeredWindowAttributes(m_window, 0, 255, LWA_ALPHA))
    {
        const DWORD error = GetLastError();
        if (m_window && !DestroyWindow(m_window))
        {
            OutputDebugStringW(L"Could not destroy incomplete overlay.\n");
        }
        if (!UnregisterClassW(CLASS_NAME, type.hInstance))
        {
            OutputDebugStringW(L"Could not release overlay class.\n");
        }
        throw std::system_error(static_cast<int>(error), std::system_category(), "Create overlay");
    }
}

Overlay::~Overlay()
{
    if (!DestroyWindow(m_window) || !UnregisterClassW(CLASS_NAME, GetModuleHandleW(nullptr)))
    {
        OutputDebugStringW(L"Could not release the demo overlay.\n");
    }
}

void Overlay::updateBorder(const Policy& policy)
{
    const HWND target = GetForegroundWindow();
    RECT bounds{};
    const Foreground state = inspectWindow(target, bounds);
    const bool changed = state != m_previous;
    if (changed)
    {
        m_border = policy.resolveBorder(state);
        m_previous = state;
    }

    const int width = bounds.right - bounds.left;
    const int height = bounds.bottom - bounds.top;
    const UINT dpi = GetDpiForWindow(m_window);
    if (!dpi)
    {
        throwWindowsError("GetDpiForWindow");
    }
    const int pixels = m_border ? MulDiv(m_border->m_width, static_cast<int>(dpi), 96) : 0;
    if (!m_border || width <= 2 * pixels || height <= 2 * pixels || target != GetForegroundWindow())
    {
        if (m_pixels != 0)
        {
            ShowWindow(m_window, SW_HIDE);
            m_pixels = 0;
        }
        return;
    }
    if (!changed && pixels == m_pixels && EqualRect(&bounds, &m_bounds))
    {
        return;
    }
    if (changed || pixels != m_pixels || width != m_bounds.right - m_bounds.left ||
        height != m_bounds.bottom - m_bounds.top)
    {
        const unsigned rgb = m_border->m_rgb;
        SetLastError(ERROR_SUCCESS);
        if (!SetWindowLongPtrW(m_window, GWLP_USERDATA, RGB(rgb >> 16, rgb >> 8, rgb)) &&
            GetLastError() != ERROR_SUCCESS)
        {
            throwWindowsError("SetWindowLongPtrW");
        }
        applyRing(m_window, width, height, pixels);
    }
    if (!SetWindowPos(m_window, HWND_TOPMOST, bounds.left, bounds.top, width, height,
                      SWP_NOACTIVATE | SWP_SHOWWINDOW))
    {
        throwWindowsError("SetWindowPos");
    }
    m_pixels = pixels;
    m_bounds = bounds;
}
} // namespace Kawai::Demo
