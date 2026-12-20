#include "Service/ServiceManager.h"

#include "Service/DependencyResolver.h"

#include <stdexcept>
#include <utility>

namespace Kawai::Service
{
ServiceManager::~ServiceManager()
{
    shutdown();
}

void ServiceManager::registerService(ServiceRegistration registration)
{
    if (m_state != State::Idle)
    {
        throw std::logic_error("Service registration requires an idle manager");
    }
    m_registrations.push_back(std::move(registration));
}

void ServiceManager::initialize()
{
    if (m_state != State::Idle)
    {
        throw std::logic_error("Service manager is already active");
    }

    m_order = resolveDependencies(m_registrations);
    m_state = State::Starting;
    try
    {
        for (const auto index : m_order)
        {
            // Include the current service in rollback if it acquires resources then fails.
            ++m_started;
            m_registrations[index].m_instance->initialize();
        }
        m_state = State::Running;
    }
    catch (...)
    {
        stopServices();
        throw;
    }
}

void ServiceManager::shutdown() noexcept
{
    if (m_state == State::Running)
    {
        stopServices();
    }
}

void ServiceManager::stopServices() noexcept
{
    m_state = State::Stopping;
    while (m_started > 0)
    {
        const auto index = m_order[--m_started];
        m_registrations[index].m_instance->shutdown();
    }
    m_state = State::Idle;
}
} // namespace Kawai::Service
