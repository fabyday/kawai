#include "Service/NativeServices.h"

#include <Windows.h>

#include <bit>
#include <fstream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <system_error>
#include <type_traits>
#include <unordered_set>
#include <utility>

namespace Kawai::Service
{
namespace
{
bool isIdentifier(const std::string& id)
{
    return !id.empty() && id.size() <= 64 &&
           id.find_first_not_of(
               "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_") ==
               std::string::npos;
}

struct ModuleCloser
{
    void operator()(HMODULE module) const noexcept
    {
        if (!FreeLibrary(module))
        {
            OutputDebugStringW(L"Could not release service DLL\n");
        }
    }
};

class NativeService final : public IService
{
  public:
    NativeService(const std::filesystem::path& path, const ServiceDependency& requirement,
                  Binding& binding)
        : m_binding(binding)
    {
        if (!path.is_absolute() || std::filesystem::canonical(path) != path)
        {
            throw std::runtime_error("Unexpected DLL location: " + requirement.m_id);
        }
        m_module.reset(
            LoadLibraryExW(path.c_str(), nullptr,
                           LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32));
        if (!m_module)
        {
            throw std::system_error(static_cast<int>(GetLastError()), std::system_category(),
                                    "LoadLibraryEx: " + requirement.m_id);
        }
        const auto query =
            std::bit_cast<KawaiQuery>(GetProcAddress(m_module.get(), "getKawaiService"));
        const auto* api = query ? query(KAWAI_SERVICE_ABI) : nullptr;
        const auto version = requirement.m_minimumVersion;
        if (!api || api->m_abi != KAWAI_SERVICE_ABI || !api->m_api.m_id ||
            api->m_api.m_id != requirement.m_id || api->m_api.m_major != version.m_major ||
            api->m_api.m_minor < version.m_minor || !api->m_create || !api->m_destroy ||
            (api->m_methodCount && !api->m_methods) ||
            (api->m_dependencyCount && !api->m_dependencies))
        {
            throw std::runtime_error("Incompatible service: " + requirement.m_id);
        }
        std::unordered_set<std::string> names;
        for (uint32_t index = 0; index < api->m_methodCount; ++index)
        {
            const auto& method = api->m_methods[index];
            if (!method.m_name || !isIdentifier(method.m_name) || !method.m_invoke ||
                method.m_arity > KAWAI_MAX_ARGUMENTS || !names.emplace(method.m_name).second)
            {
                throw std::runtime_error("Invalid method in " + requirement.m_id);
            }
        }
        m_binding.m_service = api;
    }

    void initialize() override
    {
        m_binding.m_instance = m_binding.m_service->m_create();
        if (!m_binding.m_instance)
        {
            throw std::runtime_error(std::string("Cannot initialize ") +
                                     m_binding.m_service->m_api.m_id);
        }
    }

    void shutdown() noexcept override
    {
        if (m_binding.m_instance)
        {
            m_binding.m_service->m_destroy(std::exchange(m_binding.m_instance, nullptr));
        }
    }

  private:
    Binding& m_binding;
    std::unique_ptr<std::remove_pointer_t<HMODULE>, ModuleCloser> m_module;
};

std::vector<ServiceDependency> readRequirements(const std::filesystem::path& path)
{
    std::ifstream input(path);
    if (!input || std::filesystem::canonical(path) != path)
    {
        throw std::runtime_error("Missing or invalid plugin grant file");
    }
    std::vector<ServiceDependency> requirements;
    std::string line;
    while (std::getline(input, line))
    {
        std::istringstream fields(line);
        ServiceDependency entry{};
        std::string extra;
        auto& version = entry.m_minimumVersion;
        if (!(fields >> entry.m_id >> version.m_major >> version.m_minor) || fields >> extra ||
            !isIdentifier(entry.m_id) || !version.m_major || line.find('-') != std::string::npos)
        {
            throw std::runtime_error("Invalid service requirement: " + line);
        }
        requirements.push_back(std::move(entry));
    }
    if (!input.eof())
    {
        throw std::runtime_error("Failed to read plugin grants");
    }
    return requirements;
}
} // namespace

NativeServices::NativeServices(const std::filesystem::path& directory, const std::string& plugin)
{
    if (!isIdentifier(plugin))
    {
        throw std::invalid_argument("Invalid plugin ID");
    }
    const auto requirements = readRequirements(directory / (plugin + ".services"));
    // Registration adapters retain references into this fixed-size array.
    m_bindings.resize(requirements.size());
    for (size_t index = 0; index < requirements.size(); ++index)
    {
        const auto& requirement = requirements[index];
        auto& binding = m_bindings[index];
        auto instance = std::make_unique<NativeService>(directory / (requirement.m_id + ".dll"),
                                                        requirement, binding);
        const auto& api = *binding.m_service;
        ServiceRegistration registration{
            requirement.m_id, {api.m_api.m_major, api.m_api.m_minor}, {}, std::move(instance)};
        for (uint32_t offset = 0; offset < api.m_dependencyCount; ++offset)
        {
            const auto& dep = api.m_dependencies[offset];
            if (!dep.m_id || !isIdentifier(dep.m_id))
            {
                throw std::runtime_error("Invalid dependency in " + requirement.m_id);
            }
            registration.m_dependencies.push_back({dep.m_id, {dep.m_major, dep.m_minor}});
        }
        m_manager.registerService(std::move(registration));
    }
    m_manager.initialize();
}

std::span<const Binding> NativeServices::getBindings() const
{
    return m_bindings;
}
} // namespace Kawai::Service
