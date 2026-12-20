#include "Plugin/LivePlugin.h"

#include "Core/Logger.h"

#include <exception>
#include <fstream>
#include <utility>

namespace Kawai::Plugin
{
LivePlugin::LivePlugin(Compiler compile, std::span<const Service::Binding> bindings,
                       const Core::Logger& logger, std::filesystem::path watchDirectory)
    : m_compile(std::move(compile)), m_bindings(bindings), m_logger(logger),
      m_directory(std::move(watchDirectory)),
      m_active(std::make_unique<Runtime>(m_compile(), m_bindings, m_logger))
{
}

void LivePlugin::reportResult(const std::string& result) const
{
    const auto temporary = m_directory / "Reload.tmp";
    std::ofstream output(temporary, std::ios::binary);
    output << m_revision << ' ' << result.substr(0, 2048);
    output.close();
    std::error_code error;
    if (output)
    {
        std::filesystem::rename(temporary, m_directory / "Reload.status", error);
    }
    if (error || !output)
    {
        m_logger.write(Core::Level::Error, "Could not publish reload status");
    }
}

bool LivePlugin::tryReload()
{
    using Clock = std::chrono::steady_clock;
    if (m_directory.empty())
    {
        return false;
    }
    try
    {
        if (!m_pending.valid())
        {
            if (Clock::now() < m_nextPoll)
            {
                return false;
            }
            m_nextPoll = Clock::now() + std::chrono::milliseconds(150);
            // A writer publishes a new token only after the whole package is in place.
            std::ifstream request(m_directory / "Reload.request");
            std::string revision;
            request.width(33);
            if (!(request >> revision) || revision.size() != 32 || revision == m_revision ||
                revision.find_first_not_of("0123456789abcdef") != std::string::npos)
            {
                return false;
            }
            m_revision = revision;
            m_pending = std::async(std::launch::async, m_compile);
            return false;
        }
        if (m_pending.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
        {
            return false;
        }

        auto candidate = std::make_unique<Runtime>(m_pending.get(), m_bindings, m_logger);
        candidate->update();
        m_active.swap(candidate);
    }
    catch (const std::exception& error)
    {
        m_logger.write(Core::Level::Error, std::string("Plugin reload rejected: ") + error.what());
        reportResult(std::string("error ") + error.what());
        return false;
    }
    m_logger.write(Core::Level::Info, "Plugin reloaded: " + m_revision);
    reportResult("ok");
    return true;
}

void LivePlugin::update()
{
    if (!tryReload())
    {
        m_active->update();
    }
}
} // namespace Kawai::Plugin
