#include "SplitView.h"

#include "Layout.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <exception>
#include <optional>
#include <stdexcept>

namespace Kawai::Tests::WindowLab
{
namespace
{
constexpr wchar_t CLASS_NAME[] = L"Kawai.Test.SplitView";
constexpr std::array<const wchar_t*, 4> TITLES{L"Window A", L"Window B", L"Window C", L"Window D"};
constexpr std::array<const wchar_t*, 4> LETTERS{L"A", L"B", L"C", L"D"};
constexpr std::array<COLORREF, 4> COLORS{RGB(90, 225, 195), RGB(255, 182, 107), RGB(177, 155, 255),
                                         RGB(109, 184, 255)};
constexpr COLORREF BACKGROUND = RGB(21, 25, 35);
constexpr COLORREF MUTED = RGB(166, 180, 201);

struct Drag
{
    std::size_t m_source;
    POINT m_start;
    std::optional<std::size_t> m_target;
};

struct View
{
    SplitState m_state;
    Arrangement m_direction = Arrangement::MainLeft;
    Slots m_slots{};
    std::optional<Drag> m_drag;
    std::array<HWND, 4> m_windows{};

    ~View()
    {
        m_drag.reset();
        for (auto window : m_windows)
        {
            if (window && !DestroyWindow(window))
            {
                OutputDebugStringW(L"Split View could not release a window\n");
            }
        }
    }
};

void placePanels(const View& view)
{
    const auto visible = view.m_state.getVisiblePanels();
    for (std::size_t i = 0; i < visible.size(); ++i)
    {
        const auto window = view.m_windows[visible[i]];
        const auto& slot = view.m_slots[i];
        if (!SetWindowPos(window, HWND_TOP, slot.m_left, slot.m_top, slot.m_right - slot.m_left,
                          slot.m_bottom - slot.m_top, SWP_NOACTIVATE | SWP_SHOWWINDOW) ||
            !InvalidateRect(window, nullptr, FALSE))
        {
            throw std::runtime_error("Could not arrange split panels");
        }
    }
    ShowWindow(view.m_windows[view.m_state.m_stack[1 - view.m_state.m_selected]], SW_HIDE);
}

void updateWorkArea(View& view)
{
    RECT area{};
    if (!SystemParametersInfoW(SPI_GETWORKAREA, 0, &area, 0))
    {
        throw std::runtime_error("Could not read the split work area");
    }
    view.m_slots =
        calculateLayout({area.left, area.top, area.right, area.bottom}, view.m_direction);
    placePanels(view);
}

void showPage(View& view, std::size_t page)
{
    view.m_state.m_selected = page;
    placePanels(view);
    const auto window = view.m_windows[view.m_state.m_stack[page]];
    if (!SetForegroundWindow(window))
    {
        OutputDebugStringW(L"Click the stack to focus the selected page\n");
    }
}

struct Canvas
{
    int m_width;
    int m_height;
    int m_unit;
};

Canvas getCanvas(HWND window)
{
    RECT area{};
    const auto dpi = GetDpiForWindow(window);
    if (!dpi || !GetClientRect(window, &area))
    {
        throw std::runtime_error("Could not measure split panel");
    }
    const int unit = std::clamp(MulDiv(16, static_cast<int>(dpi), 96), 1,
                                std::max(1, std::min<int>(area.right / 20, area.bottom / 14)));
    return {area.right, area.bottom, unit};
}

// Use the same physical rectangles for rendering and hit testing.
RECT getMarker(const Canvas& canvas, std::size_t page)
{
    const int unit = canvas.m_unit;
    const int top = canvas.m_height / 2 + (page == 0 ? -5 * unit : unit / 4);
    return {unit, top, 3 * unit, top + 19 * unit / 4};
}

void drawLabel(HDC dc, RECT box, int size, const wchar_t* text, COLORREF color)
{
    const auto font = CreateFontW(-size, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                  OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                  DEFAULT_PITCH, L"Segoe UI");
    const auto previous = font ? SelectObject(dc, font) : nullptr;
    SetTextColor(dc, color);
    DrawTextW(dc, text, -1, &box,
              DT_SINGLELINE | DT_CENTER | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
    if (font)
    {
        if (previous)
        {
            SelectObject(dc, previous);
        }
        if (!DeleteObject(font))
        {
            OutputDebugStringW(L"Cannot release split label font\n");
        }
    }
}

void drawTile(HDC dc, COLORREF color, const RECT& bounds, int radius)
{
    SetDCBrushColor(dc, color);
    RoundRect(dc, bounds.left, bounds.top, bounds.right, bounds.bottom, radius, radius);
}

void drawStack(HDC dc, const Canvas& canvas, const SplitState& state)
{
    const int unit = canvas.m_unit;
    for (std::size_t page = 0; page < state.m_stack.size(); ++page)
    {
        const auto panel = state.m_stack[page];
        const auto marker = getMarker(canvas, page);
        const bool active = state.m_selected == page;
        drawTile(dc, active ? COLORS[panel] : RGB(45, 53, 71), marker, unit * 2);
        drawLabel(dc, marker, unit, LETTERS[panel], active ? BACKGROUND : COLORS[panel]);
    }
}

void drawPanel(HDC dc, const Canvas& canvas, const View& view, std::size_t slot)
{
    const int unit = canvas.m_unit;
    const int width = canvas.m_width;
    const int height = canvas.m_height;
    const int middle = height / 2;
    const auto panel = view.m_state.getVisiblePanels()[slot];
    const auto accent = COLORS[panel];
    const bool target = view.m_drag && view.m_drag->m_target == slot;
    const RECT area{0, 0, width, height};
    const auto brush = GetStockObject(DC_BRUSH);
    SelectObject(dc, brush);
    SelectObject(dc, GetStockObject(NULL_PEN));
    SetBkMode(dc, TRANSPARENT);
    SetDCBrushColor(dc, target ? RGB(37, 53, 73) : BACKGROUND);
    FillRect(dc, &area, static_cast<HBRUSH>(brush));

    if (slot == 0)
    {
        drawStack(dc, canvas, view.m_state);
    }
    const auto label = [&](int y, const wchar_t* text, COLORREF color, int size) {
        drawLabel(dc, {unit, y - size, width - unit, y + size}, size, text, color);
    };
    label(2 * unit, slot == 0 ? L"KAWAI    /    STACK" : L"KAWAI    /    SPLIT", MUTED,
          unit * 3 / 4);

    // Diagram follows the actual mirrored layout and identifies this window's slot.
    const auto map = calculateLayout(
        {width / 2 - 3 * unit, middle - 3 * unit, width / 2 + 3 * unit, middle + unit},
        view.m_direction);
    for (std::size_t i = 0; i < map.size(); ++i)
    {
        const auto& tile = map[i];
        drawTile(dc, i == slot ? accent : RGB(54, 63, 82),
                 {tile.m_left, tile.m_top, tile.m_right, tile.m_bottom}, unit / 2);
    }
    const bool swapping = view.m_drag && view.m_drag->m_source == slot && view.m_drag->m_target;
    label(middle + 5 * unit / 2, swapping ? L"Release to swap" : TITLES[panel], accent,
          unit * 3 / 2);
    label(height - 2 * unit,
          slot == 0 ? L"Tab   Switch page      /      Drag to swap"
                    : L"Drag to swap      /      L   Flip      R   Reset",
          MUTED, unit * 4 / 5);
}

void finishDrag(View& view)
{
    view.m_drag.reset();
    if (GetCapture() && !ReleaseCapture())
    {
        OutputDebugStringW(L"Could not release split pointer capture\n");
    }
    placePanels(view);
}

POINT getPointer()
{
    POINT point{};
    if (!GetCursorPos(&point))
    {
        throw std::runtime_error("Could not get split pointer position");
    }
    return point;
}

void beginDrag(View& view, HWND window, std::size_t slot)
{
    const auto point = getPointer();
    if (slot == 0)
    {
        const auto canvas = getCanvas(window);
        auto local = point;
        if (!ScreenToClient(window, &local))
        {
            throw std::runtime_error("Could not map stack click");
        }
        for (std::size_t page = 0; page < view.m_state.m_stack.size(); ++page)
        {
            const auto marker = getMarker(canvas, page);
            if (PtInRect(&marker, local))
            {
                showPage(view, page);
                return;
            }
        }
    }
    SetCapture(window);
    if (GetCapture() == window)
    {
        view.m_drag = Drag{slot, point, std::nullopt};
    }
}

void movePanel(View& view, HWND window)
{
    const auto point = getPointer();
    auto& drag = *view.m_drag;
    auto target = findSlot(view.m_slots, point.x, point.y);
    if (target == drag.m_source)
    {
        target.reset();
    }
    if (target != drag.m_target)
    {
        drag.m_target = target;
        for (const auto index : view.m_state.getVisiblePanels())
        {
            if (!InvalidateRect(view.m_windows[index], nullptr, FALSE))
            {
                throw std::runtime_error("Cannot refresh split target");
            }
        }
    }
    const auto& bounds = view.m_slots[drag.m_source];
    if (!SetWindowPos(window, HWND_TOP, bounds.m_left + point.x - drag.m_start.x,
                      bounds.m_top + point.y - drag.m_start.y, 0, 0, SWP_NOACTIVATE | SWP_NOSIZE))
    {
        throw std::runtime_error("Cannot move split panel");
    }
}

LRESULT handleInput(View& view, HWND window, UINT message, WPARAM key, LPARAM data)
{
    if (message == WM_CLOSE)
    {
        PostQuitMessage(0);
        return 0;
    }
    if ((message == WM_DISPLAYCHANGE || message == WM_DPICHANGED ||
         (message == WM_SETTINGCHANGE && key == SPI_SETWORKAREA)) &&
        view.m_windows.back())
    {
        if (view.m_drag)
        {
            finishDrag(view);
        }
        updateWorkArea(view);
        return 0;
    }
    const auto panels = view.m_state.getVisiblePanels();
    std::size_t slot = 0;
    while (slot < panels.size() && view.m_windows[panels[slot]] != window)
    {
        ++slot;
    }
    if (slot == panels.size())
    {
        return DefWindowProcW(window, message, key, data);
    }
    if (message == WM_PAINT)
    {
        const auto canvas = getCanvas(window);
        PAINTSTRUCT paint{};
        const auto dc = BeginPaint(window, &paint);
        if (!dc)
        {
            throw std::runtime_error("Cannot paint split panel");
        }
        drawPanel(dc, canvas, view, slot);
        EndPaint(window, &paint);
        return 0;
    }
    if (message == WM_LBUTTONDOWN)
    {
        beginDrag(view, window, slot);
        return 0;
    }
    if (view.m_drag && slot == view.m_drag->m_source)
    {
        if (message == WM_MOUSEMOVE)
        {
            movePanel(view, window);
            return 0;
        }
        if (message == WM_LBUTTONUP)
        {
            const auto point = getPointer();
            if (const auto target = findSlot(view.m_slots, point.x, point.y))
            {
                view.m_state.swapPanels(slot, *target);
            }
            finishDrag(view);
            return 0;
        }
        if (message == WM_CAPTURECHANGED || message == WM_CANCELMODE ||
            (message == WM_KEYDOWN && key == VK_ESCAPE))
        {
            finishDrag(view);
            return 0;
        }
    }
    if (!view.m_drag && message == WM_KEYDOWN && !(data & (1L << 30)))
    {
        if (key == VK_TAB)
        {
            showPage(view, 1 - view.m_state.m_selected);
            return 0;
        }
        if (key == 'L')
        {
            view.m_direction = view.m_direction == Arrangement::MainLeft ? Arrangement::MainRight
                                                                         : Arrangement::MainLeft;
            updateWorkArea(view);
            return 0;
        }
        if (key == 'R')
        {
            view.m_state = {};
            view.m_direction = Arrangement::MainLeft;
            updateWorkArea(view);
            showPage(view, 0);
            return 0;
        }
    }
    return DefWindowProcW(window, message, key, data);
}

LRESULT CALLBACK handleSplit(HWND window, UINT message, WPARAM key, LPARAM data)
{
    if (message == WM_NCCREATE)
    {
        const auto* info = std::bit_cast<const CREATESTRUCTW*>(data);
        SetLastError(ERROR_SUCCESS);
        if (!SetWindowLongPtrW(window, GWLP_USERDATA,
                               std::bit_cast<LONG_PTR>(info->lpCreateParams)) &&
            GetLastError() != ERROR_SUCCESS)
        {
            return FALSE;
        }
    }
    auto* view = std::bit_cast<View*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (!view)
    {
        return DefWindowProcW(window, message, key, data);
    }
    try
    {
        return handleInput(*view, window, message, key, data);
    }
    catch (const std::exception& error)
    {
        OutputDebugStringA(error.what());
        PostQuitMessage(1);
        return 0;
    }
}
} // namespace

void runSplitView(HINSTANCE instance, HANDLE host)
{
    WNDCLASSW type{};
    type.hInstance = instance;
    type.lpfnWndProc = handleSplit;
    type.lpszClassName = CLASS_NAME;
    type.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    if (!type.hCursor || !RegisterClassW(&type))
    {
        throw std::runtime_error("Could not register Split View");
    }
    View view;
    for (std::size_t i = 0; i < view.m_windows.size(); ++i)
    {
        view.m_windows[i] = CreateWindowExW(0, CLASS_NAME, TITLES[i], WS_POPUP, 0, 0, 1, 1, nullptr,
                                            nullptr, instance, &view);
        if (!view.m_windows[i])
        {
            throw std::runtime_error("Could not create a split panel");
        }
    }
    updateWorkArea(view);
    showPage(view, 0);
    // Fail the guest startup check if Windows did not apply the requested split.
    if (IsWindowVisible(view.m_windows[view.m_state.m_stack[1]]))
    {
        throw std::runtime_error("The inactive page must start hidden");
    }
    const auto visible = view.m_state.getVisiblePanels();
    for (std::size_t i = 0; i < visible.size(); ++i)
    {
        const auto window = view.m_windows[visible[i]];
        const auto& slot = view.m_slots[i];
        const RECT expected{slot.m_left, slot.m_top, slot.m_right, slot.m_bottom};
        RECT actual{};
        if (!IsWindowVisible(window) || !GetWindowRect(window, &actual) ||
            !EqualRect(&actual, &expected))
        {
            throw std::runtime_error("Unexpected initial split geometry");
        }
    }
    for (;;)
    {
        const auto result =
            MsgWaitForMultipleObjectsEx(1, &host, INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        if (result == WAIT_OBJECT_0)
        {
            return;
        }
        if (result == WAIT_FAILED)
        {
            throw std::runtime_error("Split View wait failed");
        }
        MSG message{};
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
        {
            if (message.message == WM_QUIT)
            {
                if (message.wParam)
                {
                    throw std::runtime_error("Split View failed");
                }
                return;
            }
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    }
}
} // namespace Kawai::Tests::WindowLab
