#include "Core/Logger.h"

#include <spdlog/logger.h>
#include <spdlog/sinks/msvc_sink.h>
#include <spdlog/sinks/rotating_file_sink.h>

#include <Windows.h>

#include <algorithm>
#include <array>
#include <fstream>
#include <string>

namespace Kawai::Core
{
namespace
{
constexpr std::array LEVELS{spdlog::level::trace, spdlog::level::debug, spdlog::level::info,
                            spdlog::level::warn, spdlog::level::err};
constexpr std::array<std::string_view, 5> NAMES{"VERBOSE", "DEBUG", "INFO", "WARN", "ERROR"};
} // namespace

Logger::Logger(const std::filesystem::path& directory) : m_setting(directory / "LogLevel.txt")
{
    const auto logs = directory / "Logs";
    std::filesystem::create_directories(logs);
    const auto file = std::make_shared<spdlog::sinks::rotating_file_sink_mt>(
        (logs / "Kawai.log").wstring(), 2 * 1024 * 1024, 3);
    const auto debug = std::make_shared<spdlog::sinks::msvc_sink_mt>();
    m_logger = std::make_unique<spdlog::logger>("Kawai", spdlog::sinks_init_list{file, debug});
    m_logger->set_pattern("[%Y-%m-%d %T.%e] [%P] %v");
    m_logger->flush_on(spdlog::level::trace);
    refresh();
}

Logger::~Logger() = default;

void Logger::refresh()
{
    std::ifstream input(m_setting);
    std::string name;
    input >> name;
    const auto level = std::ranges::find(NAMES, name);
    const auto next = level == NAMES.end() ? spdlog::level::info : LEVELS[level - NAMES.begin()];
    if (m_logger->level() != next)
    {
        m_logger->set_level(next);
        m_logger->log(next, "[{}] Log level changed", level == NAMES.end() ? "INFO" : name);
    }
}

void Logger::write(Level level, std::string_view message) const noexcept
{
    try
    {
        const auto index = static_cast<size_t>(level);
        m_logger->log(LEVELS.at(index), "[{}] {}", NAMES.at(index), message);
    }
    catch (...)
    {
        OutputDebugStringW(L"Kawai logging failed\n");
    }
}
} // namespace Kawai::Core
