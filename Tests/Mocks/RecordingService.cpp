#include "Mocks/RecordingService.h"

#include <cctype>
#include <cstdlib>
#include <memory>
#include <string>
#include <utility>

namespace Kawai::Tests
{
void Trace::recordEvent(char event) noexcept
{
    if (m_count == m_events.size())
    {
        std::abort();
    }
    m_events[m_count++] = event;
}

std::string_view Trace::getEvents() const noexcept
{
    return {m_events.data(), m_count};
}

RecordingService::RecordingService(char name, Trace& trace, std::function<void()> onStart)
    : m_name(name), m_trace(trace), m_onStart(std::move(onStart))
{
}

void RecordingService::initialize()
{
    m_trace.recordEvent(m_name);
    if (m_onStart)
    {
        m_onStart();
    }
}

void RecordingService::shutdown() noexcept
{
    m_trace.recordEvent(static_cast<char>(std::tolower(static_cast<unsigned char>(m_name))));
}

Service::ServiceRegistration createService(char name, Trace& trace,
                                           std::vector<Service::ServiceDependency> dependencies,
                                           std::function<void()> onStart)
{
    return {std::string(1, name),
            {1, 2},
            std::move(dependencies),
            std::make_unique<RecordingService>(name, trace, std::move(onStart))};
}
} // namespace Kawai::Tests
