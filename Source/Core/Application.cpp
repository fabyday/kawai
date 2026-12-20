#include "Core/Application.h"

#include "Core/Logger.h"
#include "Platform/MessageLoop.h"
#include "Plugin/Compiler.h"
#include "Plugin/LivePlugin.h"
#include "Service/NativeServices.h"
#include "Service/ServiceManager.h"

#include <Windows.h>

#include <array>
#include <chrono>
#include <exception>
#include <filesystem>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>

namespace Kawai::Core
{
namespace
{
std::filesystem::path getHostDirectory()
{
    std::array<wchar_t, 32768> path{};
    const auto size = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
    if (!size || size >= path.size())
    {
        throw std::runtime_error("Could not locate Kawai");
    }
    return std::filesystem::canonical(path.data()).parent_path();
}

std::filesystem::path getDataDirectory()
{
    std::array<wchar_t, 32768> path{};
    const auto size =
        GetEnvironmentVariableW(L"LOCALAPPDATA", path.data(), static_cast<DWORD>(path.size()));
    if (!size || size >= path.size() || !std::filesystem::path(path.data()).is_absolute())
    {
        throw std::runtime_error("LOCALAPPDATA is unavailable");
    }
    return std::filesystem::path(path.data()) / "Kawai";
}
} // namespace

int Application::run(std::wstring_view commandLine) noexcept
{
    std::optional<Logger> logger;
    try
    {
        constexpr wchar_t STOP_EVENT_NAME[] = L"Local\\Kawai.Host.Stop";
        std::wistringstream arguments{std::wstring(commandLine)};
        std::wstring option;
        arguments >> option;
        if (option == L"--stop")
        {
            if (arguments >> option)
            {
                return 2;
            }
            Platform::MessageLoop::requestStop(STOP_EVENT_NAME);
            return 0;
        }
        const bool check = option == L"--check";
        if (check)
        {
            option.clear();
            arguments >> option;
        }
        std::wstring name;
        bool watch = false;
        if (!option.empty() &&
            (option != L"--plugin" || !(arguments >> name) || name.size() > 64 ||
             name.find_first_not_of(
                 L"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_") !=
                 std::wstring::npos))
        {
            return 2;
        }
        if (arguments >> option)
        {
            if (check || name.empty() || option != L"--watch" || arguments >> option)
            {
                return 2;
            }
            watch = true;
        }

        std::optional<Platform::MessageLoop> loop;
        if (!check)
        {
            loop.emplace(STOP_EVENT_NAME);
        }
        const auto data = getDataDirectory();
        logger.emplace(data);
        logger->write(Level::Info, check ? "Host check" : "Host started");

        if (name.empty())
        {
            Service::ServiceManager services;
            services.initialize();
            if (loop)
            {
                loop->run([&] { logger->refresh(); }, 1000);
            }
        }
        else
        {
            if (loop && !SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2))
            {
                throw std::runtime_error("Could not enable per-monitor DPI awareness");
            }
            const auto root = getHostDirectory();
            std::string plugin;
            for (const wchar_t character : name)
            {
                plugin.push_back(static_cast<char>(character));
            }
            const Service::NativeServices services(root / "Services", plugin);
            for (const auto& binding : services.getBindings())
            {
                logger->write(Level::Verbose,
                              std::string("Service ready: ") + binding.m_service->m_api.m_id);
            }
            Plugin::LivePlugin runtime(
                [&] { return Plugin::loadBundle(root, data / "Cache", plugin, *logger); },
                services.getBindings(), *logger, watch ? root : std::filesystem::path{});
            logger->write(Level::Info, "Plugin ready: " + plugin);
            if (loop)
            {
                using Clock = std::chrono::steady_clock;
                auto refresh = Clock::now();
                loop->run([&] {
                    if (Clock::now() >= refresh)
                    {
                        logger->refresh();
                        logger->write(Level::Verbose, "Updating plugin: " + plugin);
                        refresh = Clock::now() + std::chrono::seconds(1);
                    }
                    runtime.update();
                });
            }
        }
        logger->write(Level::Info, "Host stopped");
        return 0;
    }
    catch (const std::exception& error)
    {
        if (logger)
        {
            logger->write(Level::Error, error.what());
        }
        OutputDebugStringA(error.what());
    }
    catch (...)
    {
        OutputDebugStringW(L"Unexpected host failure\n");
    }
    return 1;
}
} // namespace Kawai::Core
