#include "Adapter.h"
#include "Platform/UpdateRequest.h"

#include <Windows.h>
#include <dwmapi.h>

#include <iterator>
#include <memory>
#include <optional>
#include <string_view>
#include <type_traits>

namespace Kawai::Services
{
namespace
{
void CALLBACK onWindowChange(HWINEVENTHOOK, DWORD event, HWND window, LONG object, LONG child,
                             DWORD, DWORD) noexcept
{
    if (event == EVENT_SYSTEM_FOREGROUND ||
        (window && object == OBJID_WINDOW && child == CHILDID_SELF &&
         window == GetForegroundWindow()))
    {
        Platform::requestUpdate();
    }
}

struct HookCloser
{
    void operator()(HWINEVENTHOOK hook) const noexcept
    {
        if (!UnhookWinEvent(hook))
        {
            OutputDebugStringW(L"Could not release Kawai window hook.\n");
        }
    }
};

using Hook = std::unique_ptr<std::remove_pointer_t<HWINEVENTHOOK>, HookCloser>;

Hook watchEvent(DWORD event)
{
    // Out-of-context delivery runs on the registering message-loop thread.
    Hook hook(SetWinEventHook(event, event, nullptr, onWindowChange, 0, 0,
                              WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS));
    if (!hook)
    {
        OutputDebugStringW(L"Window event hook unavailable. Using periodic refresh.\n");
    }
    return hook;
}

struct WindowEvents
{
    Hook m_foreground = watchEvent(EVENT_SYSTEM_FOREGROUND);
    Hook m_location = watchEvent(EVENT_OBJECT_LOCATIONCHANGE);
    Hook m_moveEnd = watchEvent(EVENT_SYSTEM_MOVESIZEEND);
};

using Window = std::optional<WindowEvents>;

void getForeground(Window& events, const int32_t*, KawaiResult& result)
{
    // Headless package checks never call getForeground or install hooks.
    if (!events)
    {
        events.emplace();
    }
    const HWND window = GetForegroundWindow();
    if (!window || !IsWindowVisible(window))
    {
        return;
    }
    wchar_t name[256]{};
    DWORD cloaked = 0;
    RECT bounds{};
    // Foreground handles can disappear between queries. Return an empty
    // snapshot in that case. Never expose a transient HWND to a plugin.
    if (!GetClassNameW(window, name, static_cast<int>(std::size(name))) ||
        FAILED(DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) ||
        FAILED(DwmGetWindowAttribute(window, DWMWA_EXTENDED_FRAME_BOUNDS, &bounds, sizeof(bounds))))
    {
        return;
    }
    const std::wstring_view className(name);
    const bool shell = window == GetShellWindow() || className == L"Progman" ||
                       className == L"WorkerW" || className == L"Shell_TrayWnd" ||
                       className == L"Shell_SecondaryTrayWnd";
    SetLastError(ERROR_SUCCESS);
    const auto style = GetWindowLongPtrW(window, GWL_EXSTYLE);
    if (!style && GetLastError() != ERROR_SUCCESS)
    {
        return;
    }
    const bool minimized = IsIconic(window) != FALSE;
    const bool maximized = IsZoomed(window) != FALSE;
    if (window == GetForegroundWindow())
    {
        result = {10,
                  {{"visible", 1},
                   {"minimized", minimized},
                   {"cloaked", cloaked != 0},
                   {"shell", shell},
                   {"tool", (style & WS_EX_TOOLWINDOW) != 0},
                   {"maximized", maximized},
                   {"left", bounds.left},
                   {"top", bounds.top},
                   {"right", bounds.right},
                   {"bottom", bounds.bottom}}};
    }
}

constexpr KawaiMethod METHODS[] = {{"getForeground", 0, invokeMethod<Window, getForeground>}};
constexpr KawaiService SERVICE{
    KAWAI_SERVICE_ABI,      {"Window", 1, 0},       0, nullptr, 1, METHODS,
    createInstance<Window>, destroyInstance<Window>};
} // namespace
} // namespace Kawai::Services

extern "C" __declspec(dllexport) const KawaiService* __cdecl getKawaiService(uint32_t abi) noexcept
{
    return abi == KAWAI_SERVICE_ABI ? &Kawai::Services::SERVICE : nullptr;
}
