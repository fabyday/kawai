#pragma once

#include <string_view>

namespace Kawai::Core
{
class Application
{
  public:
    // Run on the entry thread. Returns 0 on success, 1 on failure, or 2 for invalid arguments.
    int run(std::wstring_view commandLine) noexcept;
};
} // namespace Kawai::Core
