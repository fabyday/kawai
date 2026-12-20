#pragma once

#include "Native/KawaiService.h"
#include "Service/ServiceManager.h"

#include <filesystem>
#include <span>
#include <string>
#include <vector>

namespace Kawai::Service
{
struct Binding
{
    const KawaiService* m_service;
    void* m_instance;
};

// The host-owned grant file selects DLLs and minimum API versions.
// All bindings are borrowed and expire at destruction on the owning thread.
class NativeServices
{
  public:
    NativeServices(const std::filesystem::path& directory, const std::string& plugin);
    std::span<const Binding> getBindings() const;

  private:
    std::vector<Binding> m_bindings;
    ServiceManager m_manager;
};
} // namespace Kawai::Service
