#include "Layout.h"
#include "SplitView.h"

#include <Windows.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cwchar>
#include <exception>
#include <filesystem>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>

namespace
{
using Kawai::Tests::WindowLab::Arrangement;
using Kawai::Tests::WindowLab::Rect;

constexpr wchar_t CLASS_NAME[] = L"Kawai.Test.WindowLab";

struct HandleCloser
{
    void operator()(HANDLE handle) const noexcept
    {
        if (!CloseHandle(handle))
        {
            OutputDebugStringW(L"Window Lab could not close the host handle\n");
        }
    }
};
using Handle = std::unique_ptr<void, HandleCloser>;

Handle openGuestHost(const wchar_t* argument)
{
    wchar_t name[256]{};
    DWORD bytes = sizeof(name);
    wchar_t* end = nullptr;
    const DWORD id = std::wcstoul(argument, &end, 10);
    // Windows PowerShell may leave whitespace after the final argument.
    if (!id || std::wstring_view(end).find_first_not_of(L" \t") != std::wstring_view::npos)
    {
        throw std::runtime_error("Invalid Window Lab host PID");
    }
    const auto status =
        RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Virtual Machine\\Guest\\Parameters",
                     L"VirtualMachineName", RRF_RT_REG_SZ, nullptr, name, &bytes);
    if (status != ERROR_SUCCESS)
    {
        throw std::runtime_error("Cannot read guest identity, Win32 error " +
                                 std::to_string(status));
    }
    if (!std::wstring_view(name).starts_with(L"Kawai-"))
    {
        throw std::runtime_error("Window Lab requires a Kawai test VM");
    }
    Handle host(OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, id));
    DWORD session = 0;
    DWORD current = 0;
    wchar_t path[MAX_PATH]{};
    DWORD length = MAX_PATH;
    if (!host || !ProcessIdToSessionId(id, &session) || !session ||
        !ProcessIdToSessionId(GetCurrentProcessId(), &current) || session != current ||
        !QueryFullProcessImageNameW(host.get(), 0, path, &length) ||
        !std::filesystem::equivalent(path, L"Kawai.exe"))
    {
        throw std::runtime_error("Expected the demo host on this guest desktop");
    }
    return host;
}

struct Panel
{
    const wchar_t* m_title;
    const wchar_t* m_hint;
    COLORREF m_color;
    DWORD m_style;
    HWND m_window = nullptr;

    ~Panel()
    {
        if (m_window && !DestroyWindow(m_window))
        {
            OutputDebugStringW(L"Window Lab could not release a window\n");
        }
    }
};

void drawPanel(HWND window, const Panel& panel)
{
    PAINTSTRUCT paint{};
    const HDC dc = BeginPaint(window, &paint);
    if (!dc)
    {
        OutputDebugStringW(L"Window Lab paint failed\n");
        return;
    }
    RECT area{};
    GetClientRect(window, &area);
    SetDCBrushColor(dc, RGB(24, 28, 39));
    const auto brush = static_cast<HBRUSH>(GetStockObject(DC_BRUSH));
    FillRect(dc, &area, brush);
    const int scale = static_cast<int>(GetDpiForWindow(window));
    const int pad = MulDiv(18, scale, 96);
    RECT line{pad, pad, pad + 3 * pad, pad + 4};
    SetDCBrushColor(dc, panel.m_color);
    FillRect(dc, &line, brush);
    SetBkMode(dc, TRANSPARENT);
    const auto draw = [&](int row, const wchar_t* text, COLORREF color) {
        const auto font = CreateFontW(-MulDiv(row == 0 ? 22 : 14, scale, 96), 0, 0, 0,
                                      row == 0 ? FW_SEMIBOLD : FW_NORMAL, FALSE, FALSE, FALSE,
                                      DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                      CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
        const auto old = font ? SelectObject(dc, font) : nullptr;
        SetTextColor(dc, color);
        RECT box{pad, (row + 1) * 2 * pad, area.right - pad, area.bottom};
        DrawTextW(dc, text, -1, &box, DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
        if (font)
        {
            if (old)
            {
                SelectObject(dc, old);
            }
            DeleteObject(font);
        }
    };
    draw(0, panel.m_title, panel.m_color);
    draw(1, panel.m_hint, RGB(239, 242, 248));
    draw(2, L"R  Replay    L  Flip    T  Pin    Space  Stop", RGB(169, 184, 209));
    EndPaint(window, &paint);
}

LRESULT CALLBACK handleWindow(HWND window, UINT message, WPARAM key, LPARAM data)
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
    const auto* panel = std::bit_cast<const Panel*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (panel && message == WM_PAINT)
    {
        drawPanel(window, *panel);
        return 0;
    }
    if (panel && message == WM_NCHITTEST && panel->m_style == WS_POPUP)
    {
        return HTCAPTION;
    }
    if (message == WM_CLOSE)
    {
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window, message, key, data);
}

void positionWindow(HWND window, const Rect& bounds)
{
    if (!SetWindowPos(window, nullptr, bounds.m_left, bounds.m_top, bounds.m_right - bounds.m_left,
                      bounds.m_bottom - bounds.m_top,
                      SWP_NOACTIVATE | SWP_NOZORDER | SWP_SHOWWINDOW))
    {
        throw std::runtime_error("Could not position the lab window");
    }
}

void focusWindow(HWND window)
{
    if (!SetForegroundWindow(window))
    {
        OutputDebugStringW(L"Windows declined the focus request. Click the panel manually.\n");
    }
}

void runLab(HINSTANCE instance, HANDLE host)
{
    std::array<Panel, 3> panels{
        {{L"01   Resizable", L"Drag the title bar or resize a corner.", RGB(101, 227, 208),
          WS_OVERLAPPEDWINDOW},
         {L"02   Fixed size", L"Switch focus or minimize this window.", RGB(253, 194, 116),
          WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX},
         {L"03   Borderless", L"Drag anywhere inside this panel.", RGB(185, 163, 255), WS_POPUP}}};
    RECT work{};
    if (!SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0))
    {
        throw std::runtime_error("Could not read the work area");
    }
    const int width = work.right - work.left;
    const int height = work.bottom - work.top;
    const Rect area{work.left, work.top, work.right, work.bottom};
    auto arrangement = Arrangement::MainLeft;
    Rect primary{};
    for (auto& panel : panels)
    {
        panel.m_window = CreateWindowExW(0, CLASS_NAME, panel.m_title, panel.m_style, 0, 0, 1, 1,
                                         nullptr, nullptr, instance, &panel);
        if (!panel.m_window)
        {
            throw std::runtime_error("Could not create a Window Lab panel");
        }
    }
    const auto first = panels[0].m_window;
    const auto second = panels[1].m_window;
    const auto third = panels[2].m_window;
    ULONGLONG start = 0;
    int step = 0;
    const auto arrange = [&] {
        const auto placements = calculateLayout(area, arrangement);
        primary = placements[0];
        for (const auto& panel : panels)
        {
            ShowWindow(panel.m_window, SW_RESTORE);
        }
        for (std::size_t index = 0; index < panels.size(); ++index)
        {
            positionWindow(panels[index].m_window, placements[index]);
        }
    };
    const auto replay = [&] {
        arrange();
        focusWindow(first);
        start = GetTickCount64();
        step = 1;
    };
    replay();
    for (;;)
    {
        const DWORD result = MsgWaitForMultipleObjectsEx(1, &host, step ? 16 : INFINITE,
                                                         QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        if (result == WAIT_OBJECT_0)
        {
            return;
        }
        if (result == WAIT_FAILED)
        {
            throw std::runtime_error("Window Lab message wait failed");
        }
        MSG message{};
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
        {
            if (message.message == WM_QUIT)
            {
                return;
            }
            if (message.message == WM_KEYDOWN && message.wParam == 'R')
            {
                replay();
                continue;
            }
            if (message.message == WM_KEYDOWN || message.message == WM_LBUTTONDOWN ||
                message.message == WM_NCLBUTTONDOWN)
            {
                step = 0;
            }
            if (message.message == WM_KEYDOWN && message.wParam == 'L')
            {
                arrangement = arrangement == Arrangement::MainLeft ? Arrangement::MainRight
                                                                   : Arrangement::MainLeft;
                arrange();
                continue;
            }
            if (message.message == WM_KEYDOWN && message.wParam == 'T')
            {
                const bool pinned =
                    (GetWindowLongPtrW(message.hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0;
                if (!SetWindowPos(message.hwnd, pinned ? HWND_NOTOPMOST : HWND_TOPMOST, 0, 0, 0, 0,
                                  SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE))
                {
                    OutputDebugStringW(L"Could not toggle topmost\n");
                }
                continue;
            }
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }

        const auto elapsed = GetTickCount64() - start;
        if (step == 1 && elapsed >= 750)
        {
            const double progress =
                static_cast<double>(std::min<ULONGLONG>(elapsed - 750, 2400)) / 2400.0;
            const double phase = std::sin(progress * 3.141592653589793);
            const int offset = static_cast<int>(width * phase / 6) *
                               (arrangement == Arrangement::MainLeft ? 1 : -1);
            const int inset = static_cast<int>(height * phase / 8);
            positionWindow(first, {primary.m_left + offset, primary.m_top + inset,
                                   primary.m_right + offset, primary.m_bottom - inset});
            if (elapsed >= 3150)
            {
                focusWindow(second);
                step = 2;
            }
        }
        else if (step == 2 && elapsed >= 4500)
        {
            ShowWindow(second, SW_MINIMIZE);
            focusWindow(third);
            step = 3;
        }
        else if (step == 3 && elapsed >= 6000)
        {
            ShowWindow(second, SW_SHOWNOACTIVATE);
            focusWindow(first);
            step = 0;
        }
    }
}
} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR command, int)
{
    try
    {
        constexpr std::wstring_view SPLIT_PREFIX = L"--split ";
        const bool split = std::wstring_view(command).starts_with(SPLIT_PREFIX);
        const auto host = openGuestHost(split ? command + SPLIT_PREFIX.size() : command);
        if (!SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2))
        {
            throw std::runtime_error("Cannot set Window Lab DPI awareness");
        }
        if (split)
        {
            Kawai::Tests::WindowLab::runSplitView(instance, host.get());
            return 0;
        }
        WNDCLASSW type{};
        type.hInstance = instance;
        type.lpfnWndProc = handleWindow;
        type.lpszClassName = CLASS_NAME;
        type.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        type.style = CS_HREDRAW | CS_VREDRAW;
        if (!type.hCursor || !RegisterClassW(&type))
        {
            throw std::runtime_error("Cannot register Window Lab");
        }
        runLab(instance, host.get());
        return 0;
    }
    catch (const std::exception& error)
    {
        OutputDebugStringA(error.what());
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
}
