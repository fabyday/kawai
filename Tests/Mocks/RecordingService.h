#pragma once

#include "Service/Service.h"

#include <array>
#include <cstddef>
#include <functional>
#include <string_view>
#include <vector>

namespace Kawai::Tests
{
// Recording during noexcept shutdown must not allocate.
class Trace
{
  public:
    void recordEvent(char event) noexcept;
    [[nodiscard]] std::string_view getEvents() const noexcept;

  private:
    std::array<char, 32> m_events{};
    std::size_t m_count = 0;
};

// Uppercase marks startup, lowercase marks shutdown.
class RecordingService final : public Service::IService
{
  public:
    RecordingService(char name, Trace& trace, std::function<void()> onStart);
    void initialize() override;
    void shutdown() noexcept override;

  private:
    char m_name;
    Trace& m_trace;
    std::function<void()> m_onStart;
};

Service::ServiceRegistration createService(
    char name, Trace& trace, std::vector<Service::ServiceDependency> dependencies = {},
    std::function<void()> onStart = {});
} // namespace Kawai::Tests
