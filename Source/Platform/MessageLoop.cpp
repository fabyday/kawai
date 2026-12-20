#include "Platform/MessageLoop.h"
#include "Platform/UpdateRequest.h"

#include <stdexcept>
#include <system_error>

namespace Kawai::Platform
{
namespace
{
[[noreturn]] void throwWindowsError(const char* operation, DWORD error)
{
    throw std::system_error(static_cast<int>(error), std::system_category(), operation);
}
} // namespace

void MessageLoop::HandleCloser::operator()(HANDLE handle) const noexcept
{
    if (!CloseHandle(handle))
    {
        OutputDebugStringW(L"Could not close the Kawai stop event handle\n");
    }
}

MessageLoop::MessageLoop(const wchar_t* stopEventName)
{
    const HANDLE event = CreateEventW(nullptr, TRUE, FALSE, stopEventName);
    const DWORD error = GetLastError();
    if (event == nullptr)
    {
        throwWindowsError("CreateEventW", error);
    }
    m_stopEvent.reset(event);
    if (error == ERROR_ALREADY_EXISTS)
    {
        throwWindowsError("CreateEventW", error);
    }
}

void MessageLoop::requestStop(const wchar_t* stopEventName)
{
    const EventHandle event(OpenEventW(EVENT_MODIFY_STATE, FALSE, stopEventName));
    if (!event)
    {
        throwWindowsError("OpenEventW", GetLastError());
    }
    if (!SetEvent(event.get()))
    {
        throwWindowsError("SetEvent", GetLastError());
    }
}

void MessageLoop::run(const std::function<void()>& tick, DWORD interval) const
{
    const HANDLE event = m_stopEvent.get();
    auto deadline = GetTickCount64();
    for (;;)
    {
        const auto now = GetTickCount64();
        const DWORD timeout = !tick             ? INFINITE
                              : now >= deadline ? 0
                                                : static_cast<DWORD>(deadline - now);
        const DWORD result =
            MsgWaitForMultipleObjectsEx(1, &event, timeout, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        if (result == WAIT_OBJECT_0)
        {
            return;
        }
        if (result == WAIT_FAILED)
        {
            throwWindowsError("MsgWaitForMultipleObjectsEx", GetLastError());
        }
        if (result != WAIT_TIMEOUT && result != WAIT_OBJECT_0 + 1)
        {
            throw std::runtime_error("Unexpected message wait result");
        }

        // Collapse bursts of move/resize notifications into a single fresh sample.
        // Bound the batch so continuous input cannot starve updates or shutdown.
        constexpr int MAX_BATCH = 64;
        bool requested = false;
        MSG message{};
        for (int count = 0; count < MAX_BATCH && PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE);
             ++count)
        {
            if (message.message == WM_QUIT)
            {
                return;
            }
            if (!message.hwnd && message.message == UPDATE_REQUEST)
            {
                requested = true;
                continue;
            }
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        if (tick && (requested || GetTickCount64() >= deadline))
        {
            tick();
            deadline = GetTickCount64() + interval;
        }
    }
}
} // namespace Kawai::Platform
