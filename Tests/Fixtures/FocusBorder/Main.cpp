#include "Overlay.h"
#include "Policy.h"

#include <Windows.h>

#include <charconv>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <memory>
#include <stdexcept>
#include <string_view>
#include <system_error>

namespace
{
using Kawai::Demo::Foreground;
using Kawai::Demo::Policy;

void checkPolicy(const Policy& policy)
{
    const Foreground normal{.m_visible = true};
    const auto style = policy.resolveBorder(normal);
    if (!style || style->m_width < 1 || policy.resolveBorder({}) ||
        policy.resolveBorder({.m_visible = true, .m_minimized = true}) ||
        policy.resolveBorder({.m_visible = true, .m_cloaked = true}) ||
        policy.resolveBorder({.m_visible = true, .m_shell = true}) ||
        policy.resolveBorder({.m_visible = true, .m_tool = true}) ||
        policy.resolveBorder({.m_visible = true, .m_fullscreen = true}))
    {
        throw std::runtime_error("Unexpected FocusBorder policy result");
    }
}

void requireTestGuest()
{
    wchar_t name[256]{};
    DWORD size = sizeof(name);
    const LSTATUS status =
        RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Virtual Machine\\Guest\\Parameters",
                     L"VirtualMachineName", RRF_RT_REG_SZ, nullptr, name, &size);
    if (status != ERROR_SUCCESS || !std::wstring_view(name).starts_with(L"Kawai-"))
    {
        throw std::runtime_error("Interactive mode requires a Kawai Hyper-V test guest");
    }
}

struct HandleCloser
{
    void operator()(HANDLE handle) const noexcept
    {
        if (!CloseHandle(handle))
        {
            OutputDebugStringW(L"Could not release demo handle.\n");
        }
    }
};
using Handle = std::unique_ptr<void, HandleCloser>;

Handle openHost(std::string_view argument)
{
    DWORD id = 0;
    const auto begin = argument.data();
    const auto end = begin + argument.size();
    const auto parsed = std::from_chars(begin, end, id);
    if (parsed.ec != std::errc{} || parsed.ptr != end || !id)
    {
        throw std::invalid_argument("Invalid host PID");
    }
    Handle host(OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, id));
    DWORD session = 0;
    DWORD current = 0;
    wchar_t path[MAX_PATH]{};
    DWORD length = MAX_PATH;
    if (!host || !ProcessIdToSessionId(id, &session) ||
        !ProcessIdToSessionId(GetCurrentProcessId(), &current) || !session || session != current ||
        !QueryFullProcessImageNameW(host.get(), 0, path, &length) ||
        !std::filesystem::equivalent(path, L"Kawai.exe"))
    {
        throw std::runtime_error("Expected the demo's Kawai.exe on this desktop");
    }
    return host;
}

void runDemo(std::string_view argument)
{
    requireTestGuest();
    const Handle host = openHost(argument);
    if (!SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2))
    {
        throw std::runtime_error("Cannot enable per-monitor DPI awareness");
    }
    const Policy policy;
    Kawai::Demo::Overlay overlay;
    overlay.updateBorder(policy);
    const HANDLE process = host.get();
    constexpr DWORD REFRESH_MS = 33;
    for (;;)
    {
        const DWORD result =
            MsgWaitForMultipleObjectsEx(1, &process, REFRESH_MS, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        if (result == WAIT_OBJECT_0)
        {
            return;
        }
        if (result != WAIT_TIMEOUT && result != WAIT_OBJECT_0 + 1)
        {
            throw std::system_error(static_cast<int>(GetLastError()), std::system_category(),
                                    "Waiting for Kawai");
        }
        MSG message{};
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
        {
            if (message.message == WM_QUIT)
            {
                return;
            }
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        overlay.updateBorder(policy);
    }
}
} // namespace

int main(int argc, char** argv)
{
    try
    {
        if (argc == 2 && std::string_view(argv[1]) == "--check")
        {
            checkPolicy(Policy{});
            return 0;
        }
        if (argc != 3 || std::string_view(argv[1]) != "--demo")
        {
            return 2;
        }
        runDemo(argv[2]);
        return 0;
    }
    catch (const std::exception& error)
    {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
    catch (...)
    {
        std::fputs("Unknown FocusBorder demo failure\n", stderr);
        return 1;
    }
}
