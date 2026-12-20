#pragma once

#include <Windows.h>

#include <functional>
#include <memory>

namespace Kawai::Platform
{
// Owns the session-local stop event. Construct and run on the host thread.
// Construction fails if another instance already owns the event.
class MessageLoop
{
  public:
    explicit MessageLoop(const wchar_t* stopEventName);
    // Wait for a stop request or WM_QUIT. Win32 failures throw std::system_error.
    void run(const std::function<void()>& tick = {}, DWORD interval = 33) const;
    // Signal the running host from this session. Throws if no host is listening.
    static void requestStop(const wchar_t* stopEventName);

  private:
    struct HandleCloser
    {
        void operator()(HANDLE handle) const noexcept;
    };
    using EventHandle = std::unique_ptr<void, HandleCloser>;
    EventHandle m_stopEvent;
};
} // namespace Kawai::Platform
