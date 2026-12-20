#pragma once

#include "Service/Service.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace Kawai::Service
{
// Use from the owning host thread only. Registrations survive shutdown and
// failed starts so that the same instances can be initialized again.
class ServiceManager
{
  public:
    ServiceManager() = default;
    ~ServiceManager();
    ServiceManager(const ServiceManager&) = delete;
    ServiceManager& operator=(const ServiceManager&) = delete;

    // Takes ownership while idle. Registration and initialization throw
    // std::logic_error during startup, normal operation, or shutdown.
    void registerService(ServiceRegistration registration);
    void initialize();
    // No effect while idle or inside a lifecycle callback.
    void shutdown() noexcept;

  private:
    enum class State : std::uint8_t
    {
        Idle,
        Starting,
        Running,
        Stopping
    };

    void stopServices() noexcept;

    State m_state = State::Idle;
    std::vector<ServiceRegistration> m_registrations;
    std::vector<std::size_t> m_order;
    std::size_t m_started = 0;
};
} // namespace Kawai::Service
