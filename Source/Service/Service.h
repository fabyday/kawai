#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace Kawai::Service
{
struct ApiVersion
{
    std::uint32_t m_major;
    std::uint32_t m_minor;
};

struct ServiceDependency
{
    std::string m_id;
    ApiVersion m_minimumVersion;
};

// Internal host interface. A native DLL must never exchange these C++ types.
class IService
{
  public:
    virtual ~IService() = default;

    // Throw on failure. The manager calls shutdown even after a partial start.
    virtual void initialize() = 0;
    virtual void shutdown() noexcept = 0;
};

struct ServiceRegistration
{
    std::string m_id;
    ApiVersion m_version;
    std::vector<ServiceDependency> m_dependencies;
    std::unique_ptr<IService> m_instance;
};
} // namespace Kawai::Service
