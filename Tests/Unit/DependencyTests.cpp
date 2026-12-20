#include "ServiceTests.h"

#include "Mocks/RecordingService.h"
#include "Service/DependencyResolver.h"

#include <cstddef>
#include <stdexcept>
#include <string>
#include <vector>

namespace Kawai::Tests
{
void testDependencies(std::string_view scenario)
{
    Trace trace;
    std::vector<Service::ServiceRegistration> entries;
    if (scenario == "empty")
    {
        if (!Service::resolveDependencies(entries).empty())
        {
            throw std::runtime_error("An empty graph must produce an empty order");
        }
        return;
    }
    if (scenario == "diamond")
    {
        entries.push_back(createService('D', trace, {{"B", {1, 2}}, {"C", {1, 0}}}));
        entries.push_back(createService('B', trace, {{"A", {1, 1}}}));
        entries.push_back(createService('C', trace, {{"A", {1, 2}}}));
        entries.push_back(createService('A', trace));
        const std::vector<std::size_t> expected{3, 1, 2, 0};
        if (Service::resolveDependencies(entries) != expected || !trace.getEvents().empty())
        {
            throw std::runtime_error("Expected deterministic provider-first order without startup");
        }
        return;
    }

    entries.push_back(createService('A', trace));
    if (scenario == "invalidRegistration")
    {
        entries.front().m_instance.reset();
    }
    else if (scenario == "duplicateId")
    {
        entries.push_back(createService('A', trace));
    }
    else if (scenario == "missingDependency")
    {
        entries.push_back(createService('B', trace, {{"C", {1, 0}}}));
    }
    else if (scenario == "repeatedDependency")
    {
        entries.push_back(createService('B', trace, {{"A", {1, 0}}, {"A", {1, 1}}}));
    }
    else if (scenario == "incompatibleMajor")
    {
        entries.push_back(createService('B', trace, {{"A", {2, 0}}}));
    }
    else if (scenario == "outdatedMinor")
    {
        entries.push_back(createService('B', trace, {{"A", {1, 3}}}));
    }
    else if (scenario == "selfCycle")
    {
        entries.push_back(createService('B', trace, {{"B", {1, 0}}}));
    }
    else if (scenario == "indirectCycle")
    {
        entries.push_back(createService('B', trace, {{"C", {1, 0}}}));
        entries.push_back(createService('C', trace, {{"B", {1, 0}}}));
    }
    else
    {
        throw std::runtime_error("Unknown dependency test");
    }

    try
    {
        (void)Service::resolveDependencies(entries);
    }
    catch (const std::invalid_argument&)
    {
        if (trace.getEvents().empty())
        {
            return;
        }
    }
    throw std::runtime_error("Expected rejection before startup");
}
} // namespace Kawai::Tests
