#include "Service/DependencyResolver.h"

#include <stdexcept>
#include <string_view>
#include <unordered_map>
#include <unordered_set>

namespace Kawai::Service
{
std::vector<std::size_t> resolveDependencies(std::span<const ServiceRegistration> registrations)
{
    std::unordered_map<std::string_view, std::size_t> indices;
    for (std::size_t index = 0; index < registrations.size(); ++index)
    {
        const auto& entry = registrations[index];
        if (entry.m_id.empty() || !entry.m_instance)
        {
            throw std::invalid_argument("Each service needs an ID and an instance");
        }
        if (!indices.emplace(entry.m_id, index).second)
        {
            throw std::invalid_argument("Duplicate service: " + entry.m_id);
        }
    }

    std::vector<std::vector<std::size_t>> consumers(registrations.size());
    std::vector<std::size_t> remaining(registrations.size());
    std::vector<std::size_t> order;
    order.reserve(registrations.size());

    for (std::size_t index = 0; index < registrations.size(); ++index)
    {
        const auto& entry = registrations[index];
        std::unordered_set<std::string_view> required;
        for (const auto& dependency : entry.m_dependencies)
        {
            const auto provider = indices.find(dependency.m_id);
            if (provider == indices.end())
            {
                throw std::invalid_argument(entry.m_id +
                                            " requires missing service: " + dependency.m_id);
            }
            if (!required.insert(dependency.m_id).second)
            {
                throw std::invalid_argument(entry.m_id + " repeats dependency: " + dependency.m_id);
            }
            const auto version = registrations[provider->second].m_version;
            const auto minimum = dependency.m_minimumVersion;
            if (version.m_major != minimum.m_major || version.m_minor < minimum.m_minor)
            {
                throw std::invalid_argument(entry.m_id + " requires a different API version of " +
                                            dependency.m_id);
            }
            consumers[provider->second].push_back(index);
            ++remaining[index];
        }
        if (remaining[index] == 0)
        {
            order.push_back(index);
        }
    }

    // The growing output also serves as a FIFO of providers ready for startup.
    for (std::size_t next = 0; next < order.size(); ++next)
    {
        for (const auto consumer : consumers[order[next]])
        {
            if (--remaining[consumer] == 0)
            {
                order.push_back(consumer);
            }
        }
    }
    if (order.size() != registrations.size())
    {
        throw std::invalid_argument("Service dependency cycle detected");
    }
    return order;
}
} // namespace Kawai::Service
