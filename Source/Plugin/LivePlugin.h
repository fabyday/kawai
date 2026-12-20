#pragma once

#include "Plugin/Runtime.h"

#include <chrono>
#include <filesystem>
#include <functional>
#include <future>
#include <memory>
#include <span>
#include <string>

namespace Kawai::Plugin
{
// Host-thread owner. Only bundle compilation may run on a worker. Captured
// inputs, service instances and the logger must outlive this object.
class LivePlugin
{
  public:
    using Compiler = std::function<std::string()>;
    LivePlugin(Compiler compile, std::span<const Service::Binding> bindings,
               const Core::Logger& logger, std::filesystem::path watchDirectory = {});
    void update();

  private:
    bool tryReload();
    void reportResult(const std::string& result) const;

    Compiler m_compile;
    std::span<const Service::Binding> m_bindings;
    const Core::Logger& m_logger;
    std::filesystem::path m_directory;
    std::unique_ptr<Runtime> m_active;
    std::chrono::steady_clock::time_point m_nextPoll{};
    std::string m_revision;
    // Destruction joins the worker before disposing the runtime and its dependencies.
    std::future<std::string> m_pending;
};
} // namespace Kawai::Plugin
