#include "Desktop.h"

#include <dwmapi.h>
#include <objbase.h>
#include <shellapi.h>

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <limits>
#include <stdexcept>
#include <string_view>

namespace Kawai::Services
{
namespace
{
int loadIconIndex(DWORD process)
{
    const auto handle = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, process);
    if (!handle)
    {
        return -1;
    }
    std::array<wchar_t, 32768> path{};
    DWORD count = static_cast<DWORD>(path.size());
    const bool found = QueryFullProcessImageNameW(handle, 0, path.data(), &count) != FALSE;
    if (!CloseHandle(handle))
    {
        OutputDebugStringW(L"Window could not close process handle\n");
    }
    if (!found || FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)))
    {
        return -1;
    }
    SHFILEINFOW info{};
    const auto icons = SHGetFileInfoW(path.data(), 0, &info, sizeof(info), SHGFI_SYSICONINDEX);
    CoUninitialize();
    return icons ? info.iIcon : -1;
}

bool isMoving(DWORD thread)
{
    GUITHREADINFO info{};
    info.cbSize = sizeof(info);
    return GetGUIThreadInfo(thread, &info) && (info.flags & GUI_INMOVESIZE);
}

bool canPlace(HWND window, RECT& frame)
{
    const auto style = GetWindowLongPtrW(window, GWL_STYLE);
    const auto extra = GetWindowLongPtrW(window, GWL_EXSTYLE);
    if (!IsWindowVisible(window) || IsIconic(window) || IsZoomed(window) ||
        !(style & WS_THICKFRAME) || (style & WS_CHILD) ||
        (extra & (WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST)) ||
        GetWindow(window, GW_OWNER) || window == GetShellWindow() || !IsWindowEnabled(window))
    {
        return false;
    }
    wchar_t name[256]{};
    DWORD cloaked = 0;
    if (!GetClassNameW(window, name, 256) ||
        FAILED(DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) ||
        cloaked ||
        FAILED(DwmGetWindowAttribute(window, DWMWA_EXTENDED_FRAME_BOUNDS, &frame, sizeof(frame))) ||
        IsRectEmpty(&frame))
    {
        return false;
    }
    const std::wstring_view type(name);
    if (type == L"Progman" || type == L"WorkerW" || type == L"Shell_TrayWnd" ||
        type == L"Shell_SecondaryTrayWnd" || type == L"#32770")
    {
        return false;
    }
    MONITORINFO monitor{};
    monitor.cbSize = sizeof(monitor);
    if (!GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &monitor))
    {
        return false;
    }
    const auto& screen = monitor.rcMonitor;
    return frame.left > screen.left || frame.top > screen.top || frame.right < screen.right ||
           frame.bottom < screen.bottom;
}

bool applyBounds(HWND window, const RECT& bounds)
{
    return SetWindowPos(window, nullptr, bounds.left, bounds.top, bounds.right - bounds.left,
                        bounds.bottom - bounds.top,
                        SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_ASYNCWINDOWPOS) !=
           FALSE;
}
} // namespace

Desktop::~Desktop()
{
    // Releasing the last launch::async future joins its worker before DLL unload.
    m_iconJob = {};
    for (auto& [window, entry] : m_entries)
    {
        RECT frame{};
        if (entry.m_original && findWindow(entry.m_id) && canPlace(window, frame) &&
            !isMoving(entry.m_thread) && !applyBounds(window, *entry.m_original))
        {
            OutputDebugStringW(L"Could not restore an application window\n");
        }
    }
}

BOOL CALLBACK Desktop::collectWindow(HWND window, LPARAM context) noexcept
{
    try
    {
        std::bit_cast<Desktop*>(context)->recordWindow(window);
        return TRUE;
    }
    catch (...)
    {
        return FALSE;
    }
}

void Desktop::recordWindow(HWND window)
{
    DWORD process = 0;
    const DWORD thread = GetWindowThreadProcessId(window, &process);
    RECT frame{};
    if (!thread || process == GetCurrentProcessId() || !canPlace(window, frame))
    {
        return;
    }
    auto& entry = m_entries[window];
    const auto type = GetClassLongPtrW(window, GCW_ATOM);
    if (entry.m_process != process || entry.m_thread != thread || entry.m_class != type)
    {
        if (m_nextId == std::numeric_limits<int>::max())
        {
            throw std::overflow_error("Window identifiers exhausted");
        }
        entry = {};
        entry.m_window = window;
        entry.m_thread = thread;
        entry.m_process = process;
        entry.m_class = type;
        entry.m_id = m_nextId++;
    }
    entry.m_present = true;
    m_snapshot.push_back(window);
    if (entry.m_icon == -2 && !m_iconJob.valid())
    {
        m_pendingId = entry.m_id;
        m_iconJob = std::async(std::launch::async, loadIconIndex, process);
    }
}

Desktop::Entry* Desktop::findWindow(int id)
{
    for (auto& [window, entry] : m_entries)
    {
        if (entry.m_id != id || !entry.m_present)
        {
            continue;
        }
        DWORD process = 0;
        if (GetWindowThreadProcessId(window, &process) == entry.m_thread &&
            process == entry.m_process && GetClassLongPtrW(window, GCW_ATOM) == entry.m_class)
        {
            return &entry;
        }
    }
    return nullptr;
}

void Desktop::enumerateWindows(KawaiResult& result)
{
    if (m_iconJob.valid() &&
        m_iconJob.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
    {
        const auto icon = m_iconJob.get();
        if (auto* entry = findWindow(m_pendingId))
        {
            entry->m_icon = icon;
        }
    }
    m_snapshot.clear();
    for (auto& item : m_entries)
    {
        item.second.m_present = false;
    }
    if (!EnumWindows(collectWindow, std::bit_cast<LPARAM>(this)))
    {
        throw std::runtime_error("Window enumeration failed");
    }
    std::erase_if(m_entries, [](const auto& item) { return !item.second.m_present; });
    result = {1, {{"count", static_cast<int>(m_snapshot.size())}}};
}

void Desktop::readWindow(int index, KawaiResult& result)
{
    if (index < 0 || static_cast<size_t>(index) >= m_snapshot.size())
    {
        return;
    }
    const auto window = m_snapshot[static_cast<size_t>(index)];
    const auto& entry = m_entries.at(window);
    RECT frame{};
    POINT point{};
    if (!findWindow(entry.m_id) || !canPlace(window, frame) || !GetCursorPos(&point))
    {
        return;
    }
    const bool active = window == GetForegroundWindow();
    const bool moving = isMoving(entry.m_thread);
    const auto isHeld = [active, moving](int key) {
        return active && moving && (GetAsyncKeyState(key) & 0x8000) != 0;
    };
    result = {13,
              {{"id", entry.m_id},
               {"icon", std::max(-1, entry.m_icon)},
               {"active", active},
               {"moving", moving},
               {"shift", isHeld(VK_SHIFT)},
               {"ctrl", isHeld(VK_CONTROL)},
               {"alt", isHeld(VK_MENU)},
               {"x", point.x},
               {"y", point.y},
               {"left", frame.left},
               {"top", frame.top},
               {"right", frame.right},
               {"bottom", frame.bottom}}};
}

bool Desktop::setFrame(int id, RECT frame)
{
    auto* entry = findWindow(id);
    RECT visible{};
    RECT outer{};
    if (!entry || frame.left < -1000000 || frame.top < -1000000 || frame.right > 1000000 ||
        frame.bottom > 1000000 || IsRectEmpty(&frame) ||
        !MonitorFromRect(&frame, MONITOR_DEFAULTTONULL) || isMoving(entry->m_thread) ||
        !canPlace(entry->m_window, visible) || !GetWindowRect(entry->m_window, &outer))
    {
        return false;
    }
    if (EqualRect(&visible, &frame))
    {
        return true;
    }
    // Do not fight minimum sizes or an asynchronous DWM transition every frame.
    const auto now = GetTickCount64();
    if (EqualRect(&entry->m_target, &frame) && now - entry->m_lastMove < 750)
    {
        return false;
    }
    entry->m_target = frame;
    entry->m_lastMove = now;
    frame.left += outer.left - visible.left;
    frame.top += outer.top - visible.top;
    frame.right += outer.right - visible.right;
    frame.bottom += outer.bottom - visible.bottom;
    if (!applyBounds(entry->m_window, frame))
    {
        return false;
    }
    if (!entry->m_original)
    {
        entry->m_original = outer;
    }
    return true;
}

bool Desktop::activateWindow(int id)
{
    const auto* entry = findWindow(id);
    RECT frame{};
    return entry && canPlace(entry->m_window, frame) && SetForegroundWindow(entry->m_window);
}
} // namespace Kawai::Services
