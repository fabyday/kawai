#pragma once

#include "Service/Service.h"

#include <cstddef>
#include <span>
#include <vector>

namespace Kawai::Service
{
// Returns indices in startup order. Throws std::invalid_argument for an invalid
// graph without invoking any service. The input must remain stable during the call.
[[nodiscard]] std::vector<std::size_t> resolveDependencies(
    std::span<const ServiceRegistration> registrations);
} // namespace Kawai::Service
