#include "Adapter.h"
#include "BorderRegion.h"
#include "Items.h"

#include <Windows.h>

#include <iterator>
#include <optional>
#include <stdexcept>
#include <system_error>

namespace Kawai::Services
{
namespace
{
constexpr wchar_t CLASS_NAME[] = L"Kawai.Overlay.Border";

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

struct Style
{
    int m_pixels;
    unsigned m_rgb;
    int m_radius;
};

class Overlay
{
  public:
    Overlay();
    ~Overlay();
    Overlay(const Overlay&) = delete;
    Overlay& operator=(const Overlay&) = delete;

    void showBorder(const RECT& bounds, Style style);
    void hideBorder();

  private:
    HWND m_window = nullptr;
    RECT m_bounds{};
    unsigned m_rgb = 0;
    BorderShape m_shape{};
    bool m_visible = false;
};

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
        OutputDebugStringW(L"Could not release the overlay.\n");
    }
}

void Overlay::hideBorder()
{
    if (m_visible)
    {
        ShowWindow(m_window, SW_HIDE);
        m_visible = false;
    }
}

void Overlay::showBorder(const RECT& bounds, Style style)
{
    const auto [pixels, rgb, radius] = style;
    const BorderShape shape{bounds.right - bounds.left, bounds.bottom - bounds.top, pixels, radius};
    const bool resized = shape.m_width != m_shape.m_width || shape.m_height != m_shape.m_height;
    const bool repaint = rgb != m_rgb || shape != m_shape;
    if (m_visible && !repaint && EqualRect(&bounds, &m_bounds))
    {
        return;
    }
    if (rgb != m_rgb)
    {
        SetLastError(ERROR_SUCCESS);
        if (!SetWindowLongPtrW(m_window, GWLP_USERDATA, RGB(rgb >> 16, rgb >> 8, rgb)) &&
            GetLastError() != ERROR_SUCCESS)
        {
            throwWindowsError("SetWindowLongPtrW");
        }
    }
    if (shape != m_shape)
    {
        auto region = createBorderRegion(shape);
        // Windows owns the region only on success.
        const HRGN ring = region.release();
        if (!SetWindowRgn(m_window, ring, FALSE))
        {
            region.reset(ring);
            throw std::runtime_error("Could not set focus border region");
        }
    }
    // Moving an unchanged ring needs no allocation, resize or paint.
    UINT flags = SWP_NOACTIVATE;
    if (!resized)
    {
        flags |= SWP_NOSIZE;
    }
    if (m_visible)
    {
        flags |= SWP_NOZORDER;
    }
    else
    {
        flags |= SWP_SHOWWINDOW;
    }
    if (!SetWindowPos(m_window, HWND_TOPMOST, bounds.left, bounds.top, shape.m_width,
                      shape.m_height, flags))
    {
        throwWindowsError("SetWindowPos");
    }
    if (repaint && !RedrawWindow(m_window, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW))
    {
        throwWindowsError("RedrawWindow");
    }
    m_visible = true;
    m_shape = shape;
    m_rgb = rgb;
    m_bounds = bounds;
}
struct Layer
{
    std::optional<Overlay> m_border;
    std::optional<Items> m_items;
};

void showItem(Layer& layer, const int32_t* args, KawaiResult&)
{
    if (!layer.m_items)
    {
        layer.m_items.emplace();
    }
    layer.m_items->showItem(args);
}

void removeItem(Layer& layer, const int32_t* args, KawaiResult&)
{
    if (layer.m_items)
    {
        layer.m_items->removeItem(args[0]);
    }
}

void takeClick(Layer& layer, const int32_t*, KawaiResult& result)
{
    if (layer.m_items)
    {
        layer.m_items->takeClick(result);
    }
}

void applyBorder(Layer& layer, const int32_t* args, int radius)
{
    const RECT bounds{args[0], args[1], args[2], args[3]};
    const auto pixels = args[4];
    const auto rgb = args[5];
    const auto width = static_cast<int64_t>(bounds.right) - bounds.left;
    const auto height = static_cast<int64_t>(bounds.bottom) - bounds.top;
    if (radius < 0 || pixels < 1 || pixels > 256 || rgb < 0 || rgb > 0xFFFFFF ||
        width <= 2LL * pixels || height <= 2LL * pixels || width > 65536 || height > 65536)
    {
        throw std::invalid_argument("Invalid border");
    }
    if (!layer.m_border)
    {
        layer.m_border.emplace();
    }
    layer.m_border->showBorder(bounds, {pixels, static_cast<unsigned>(rgb), radius});
}

void showBorder(Layer& layer, const int32_t* args, KawaiResult&)
{
    applyBorder(layer, args, 0);
}

void showRoundedBorder(Layer& layer, const int32_t* args, KawaiResult&)
{
    applyBorder(layer, args, args[6]);
}

void hideBorder(Layer& layer, const int32_t*, KawaiResult&)
{
    if (layer.m_border)
    {
        layer.m_border->hideBorder();
    }
}

constexpr KawaiMethod METHODS[] = {{"showBorder", 6, invokeMethod<Layer, showBorder>},
                                   {"hideBorder", 0, invokeMethod<Layer, hideBorder>},
                                   {"showRoundedBorder", 7, invokeMethod<Layer, showRoundedBorder>},
                                   {"showItem", 10, invokeMethod<Layer, showItem>},
                                   {"removeItem", 1, invokeMethod<Layer, removeItem>},
                                   {"takeClick", 0, invokeMethod<Layer, takeClick>}};
constexpr KawaiService SERVICE{
    KAWAI_SERVICE_ABI,     {"Overlay", 1, 0},     0, nullptr, std::size(METHODS), METHODS,
    createInstance<Layer>, destroyInstance<Layer>};
} // namespace
} // namespace Kawai::Services

extern "C" __declspec(dllexport) const KawaiService* __cdecl getKawaiService(uint32_t abi) noexcept
{
    return abi == KAWAI_SERVICE_ABI ? &Kawai::Services::SERVICE : nullptr;
}
