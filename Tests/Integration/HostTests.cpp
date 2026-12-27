#include "Core/Application.h"
#include "Overlay/BorderRegion.h"
#include "Platform/MessageLoop.h"
#include "Platform/UpdateRequest.h"

#include <Windows.h>

#include <cstdio>
#include <exception>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>

void testPlugin();
void testLivePlugin();
void testLabLayout();

namespace
{
void testBorderRegion()
{
    using Kawai::Services::createBorderRegion;
    const auto square = createBorderRegion({100, 80, 3, 0});
    const auto rounded = createBorderRegion({100, 80, 3, 10});
    const auto outside = createBorderRegion({106, 86, 3, 10});
    const auto clamped = createBorderRegion({100, 80, 3, 200});
    const auto maximum = createBorderRegion({100, 80, 3, 40});
    const auto tiny = createBorderRegion({9, 9, 3, 2});
    RECT bounds{};
    const RECT expected{0, 0, 100, 80};
    if (!PtInRegion(outside.get(), 3, 3) || !PtInRegion(outside.get(), 102, 3) ||
        !PtInRegion(outside.get(), 3, 82) || !PtInRegion(outside.get(), 102, 82) ||
        !PtInRegion(square.get(), 0, 0) || PtInRegion(rounded.get(), 0, 0) ||
        !PtInRegion(rounded.get(), 50, 2) || PtInRegion(rounded.get(), 50, 3) ||
        !PtInRegion(rounded.get(), 97, 40) || PtInRegion(rounded.get(), 96, 40) ||
        !GetRgnBox(rounded.get(), &bounds) || !EqualRect(&bounds, &expected) ||
        !EqualRgn(clamped.get(), maximum.get()) || PtInRegion(tiny.get(), 4, 4))
    {
        throw std::runtime_error("Incorrect border geometry");
    }
}

void testMessageLoop()
{
    using Kawai::Platform::MessageLoop;
    const auto name = L"Local\\Kawai.Tests.Stop." + std::to_wstring(GetCurrentProcessId());
    {
        const MessageLoop loop(name.c_str());
        try
        {
            const MessageLoop duplicate(name.c_str());
            throw std::runtime_error("Duplicate stop event was accepted");
        }
        catch (const std::system_error& error)
        {
            if (error.code().value() != ERROR_ALREADY_EXISTS)
            {
                throw;
            }
        }
        MessageLoop::requestStop(name.c_str());
        loop.run();
    }

    {
        const MessageLoop ticking(name.c_str());
        int ticks = 0;
        ticking.run(
            [&] {
                if (++ticks == 2)
                {
                    MessageLoop::requestStop(name.c_str());
                }
            },
            1);
        if (ticks != 2)
        {
            throw std::runtime_error("Unexpected tick after stop");
        }
    }
    {
        const MessageLoop notified(name.c_str());
        int updates = 0;
        notified.run(
            [&] {
                if (++updates == 1)
                {
                    Kawai::Platform::requestUpdate();
                    Kawai::Platform::requestUpdate();
                    PostQuitMessage(0);
                }
            },
            60000);
        if (updates != 1)
        {
            throw std::runtime_error("Update dispatched after quit");
        }
    }
    {
        const MessageLoop notified(name.c_str());
        int updates = 0;
        notified.run(
            [&] {
                if (++updates == 1)
                {
                    Kawai::Platform::requestUpdate();
                    Kawai::Platform::requestUpdate();
                }
                else
                {
                    PostQuitMessage(0);
                }
            },
            60000);
        if (updates != 2)
        {
            throw std::runtime_error("Expected one update for a notification burst");
        }
    }
    // Recreating the event proves that both handles were released.
    const MessageLoop next(name.c_str());
    PostQuitMessage(0);
    next.run();
}
} // namespace

int main(int argc, char** argv)
{
    if (argc != 2)
    {
        return 2;
    }
    try
    {
        const std::string_view scenario = argv[1];
        if (scenario == "labLayout")
        {
            testLabLayout();
            return 0;
        }
        if (scenario == "livePlugin")
        {
            testLivePlugin();
            return 0;
        }
        if (scenario == "borderRegion")
        {
            testBorderRegion();
            return 0;
        }
        if (scenario == "invalidArgument")
        {
            Kawai::Core::Application application;
            return application.run(L"--invalid") == 2 ? 0 : 1;
        }
        if (scenario == "plugin")
        {
            testPlugin();
            return 0;
        }
        if (scenario != "messageLoop")
        {
            return 2;
        }
        testMessageLoop();
        return 0;
    }
    catch (const std::exception& error)
    {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
    catch (...)
    {
        std::fputs("Unexpected exception in host test\n", stderr);
        return 1;
    }
}
