#include "ServiceTests.h"

#include "Mocks/RecordingService.h"
#include "Service/ServiceManager.h"

#include <stdexcept>
#include <string>

namespace Kawai::Tests
{
namespace
{
void testRollback()
{
    Trace trace;
    bool shouldFail = true;
    Service::ServiceManager manager;
    manager.registerService(createService('C', trace, {{"B", {1, 0}}}));
    manager.registerService(createService('B', trace, {{"A", {1, 0}}}, [&] {
        if (shouldFail)
        {
            throw std::runtime_error("Partial startup");
        }
    }));
    manager.registerService(createService('A', trace));

    try
    {
        manager.initialize();
        throw std::logic_error("Startup failure did not propagate");
    }
    catch (const std::runtime_error&)
    {
        if (trace.getEvents() != "ABba")
        {
            throw std::runtime_error("Incorrect rollback: " + std::string(trace.getEvents()));
        }
    }
    shouldFail = false;
    manager.initialize();
    manager.shutdown();
    if (trace.getEvents() != "ABbaABCcba")
    {
        throw std::runtime_error("Retry failed: " + std::string(trace.getEvents()));
    }
}

void testReentrancy()
{
    Trace trace;
    bool registrationRejected = false;
    bool initializationRejected = false;
    Service::ServiceManager manager;
    manager.registerService(createService('A', trace, {}, [&] {
        manager.shutdown();
        try
        {
            manager.registerService(createService('B', trace));
        }
        catch (const std::logic_error&)
        {
            registrationRejected = true;
        }
        try
        {
            manager.initialize();
        }
        catch (const std::logic_error&)
        {
            initializationRejected = true;
        }
    }));
    manager.initialize();
    manager.shutdown();
    if (!registrationRejected || !initializationRejected || trace.getEvents() != "Aa")
    {
        throw std::runtime_error("Reentrant call changed lifecycle: " +
                                 std::string(trace.getEvents()));
    }
}
} // namespace

void testLifecycle(std::string_view scenario)
{
    if (scenario == "rollback")
    {
        testRollback();
        return;
    }
    if (scenario == "reentrancy")
    {
        testReentrancy();
        return;
    }

    Trace trace;
    {
        Service::ServiceManager manager;
        manager.registerService(createService('B', trace, {{"A", {1, 0}}}));
        try
        {
            manager.initialize();
            throw std::runtime_error("Missing dependency accepted");
        }
        catch (const std::invalid_argument&)
        {
            if (!trace.getEvents().empty())
            {
                throw std::runtime_error("Invalid graph started a service");
            }
        }
        manager.registerService(createService('A', trace));
        manager.initialize();
        manager.shutdown();
        manager.shutdown();
        manager.initialize();
    }
    if (trace.getEvents() != "ABbaABba")
    {
        throw std::runtime_error("Incorrect shutdown or destructor behavior: " +
                                 std::string(trace.getEvents()));
    }
}
} // namespace Kawai::Tests
