#pragma once

#include <Windows.h>

namespace Kawai::Platform
{
// Internal thread message. Never run JS inside a potentially reentrant WinEvent callback.
inline constexpr UINT UPDATE_REQUEST = WM_APP + 1;

inline void requestUpdate() noexcept
{
    if (!PostThreadMessageW(GetCurrentThreadId(), UPDATE_REQUEST, 0, 0))
    {
        OutputDebugStringW(L"Could not schedule a Kawai update. Using the periodic refresh.\n");
    }
}
} // namespace Kawai::Platform
