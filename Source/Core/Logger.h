#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string_view>

// Match the upstream library's declarations without leaking its headers.
// NOLINTBEGIN(readability-identifier-naming)
namespace spdlog
{
class logger;
}
// NOLINTEND(readability-identifier-naming)

namespace Kawai::Core
{
enum class Level : std::uint8_t
{
    Verbose,
    Debug,
    Info,
    Warn,
    Error
};

// Host-owned logger. Call refresh on the host thread, write from any thread.
class Logger
{
  public:
    explicit Logger(const std::filesystem::path& directory);
    ~Logger();
    void refresh();
    void write(Level level, std::string_view message) const noexcept;

  private:
    std::filesystem::path m_setting;
    std::unique_ptr<spdlog::logger> m_logger;
};
} // namespace Kawai::Core
