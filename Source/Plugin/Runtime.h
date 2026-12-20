#pragma once

#include "Service/NativeServices.h"

#include <memory>
#include <span>
#include <string>

namespace Kawai::Core
{
class Logger;
}

namespace Kawai::Plugin
{
// One synchronous plugin per context. Keep services and logger alive until
// destruction. Construction evaluates the module with service calls disabled.
class Runtime
{
  public:
    Runtime(const std::string& bundle, std::span<const Service::Binding> bindings,
            const Core::Logger& logger);
    ~Runtime();
    void update();

  private:
    struct State;
    std::unique_ptr<State> m_state;
};
} // namespace Kawai::Plugin
