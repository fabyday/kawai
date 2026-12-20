#pragma once

#include <filesystem>
#include <string>

namespace Kawai::Core
{
class Logger;
}

namespace Kawai::Plugin
{
// Compile a trusted, installed package before entering the message loop.
std::string loadBundle(const std::filesystem::path& root, const std::filesystem::path& cache,
                       const std::string& plugin, const Core::Logger& logger);
} // namespace Kawai::Plugin
