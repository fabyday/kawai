#include "Plugin/Compiler.h"

#include "Core/Logger.h"

#include <Windows.h>
#include <bcrypt.h>

#include <array>
#include <filesystem>
#include <fstream>
#include <memory>
#include <set>
#include <stdexcept>
#include <string_view>
#include <system_error>

namespace Kawai::Plugin
{
namespace
{
namespace Fs = std::filesystem;
constexpr std::string_view OPTIONS =
    " --bundle --packages=external --format=iife --global-name=KawaiPlugin"
    " --platform=neutral --target=es2020 --tsconfig-raw={} --log-level=warning";
constexpr size_t MAX_BYTES = size_t{8} * 1024 * 1024;

std::string readFile(const Fs::path& path)
{
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    const std::streamoff size = input.tellg();
    if (size < 0 || static_cast<size_t>(size) > MAX_BYTES)
    {
        throw std::runtime_error("Plugin file too large");
    }
    std::string data(static_cast<size_t>(size), '\0');
    input.seekg(0);
    if (!input.read(data.data(), static_cast<std::streamsize>(size)))
    {
        throw std::runtime_error("Could not read plugin file");
    }
    return data;
}

std::string calculateDigest(std::string& data)
{
    std::array<UCHAR, 32> hash{};
    if (!BCRYPT_SUCCESS(BCryptHash(
            BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, reinterpret_cast<PUCHAR>(data.data()),
            static_cast<ULONG>(data.size()), hash.data(), static_cast<ULONG>(hash.size()))))
    {
        throw std::runtime_error("Could not hash plugin source");
    }
    constexpr std::string_view HEX = "0123456789abcdef";
    std::string result;
    for (auto byte : hash)
    {
        result += HEX[byte >> 4];
        result += HEX[byte & 15];
    }
    return result;
}

std::string calculateKey(const Fs::path& directory)
{
    if (Fs::canonical(directory) != directory)
    {
        throw std::runtime_error("Unexpected plugin path");
    }
    std::set<Fs::path> files;
    for (const auto& file : Fs::recursive_directory_iterator(directory))
    {
        if (Fs::canonical(file.path()) != file.path())
        {
            throw std::runtime_error("Plugin links are unsupported");
        }
        if (file.is_regular_file())
        {
            files.insert(file.path());
        }
    }
    std::string inputs = "esbuild-0.28.2" + std::string(OPTIONS);
    for (const auto& path : files)
    {
        const auto name = path.lexically_relative(directory).generic_u8string();
        inputs.append(reinterpret_cast<const char*>(name.data()), name.size());
        inputs += '\0';
        auto source = readFile(path);
        inputs += calculateDigest(source);
    }
    return calculateDigest(inputs);
}

struct HandleCloser
{
    void operator()(HANDLE handle) const noexcept
    {
        if (!CloseHandle(handle))
        {
            OutputDebugStringW(L"Could not close esbuild handle\n");
        }
    }
};

void runCompiler(const Fs::path& compiler, const Fs::path& entry, const Fs::path& output)
{
    if (Fs::canonical(compiler) != compiler || Fs::canonical(entry) != entry)
    {
        throw std::runtime_error("Unexpected compiler or entry path");
    }
    auto command = L"\"" + compiler.wstring() + L"\" \"" + entry.filename().wstring() + L"\"" +
                   std::wstring(OPTIONS.begin(), OPTIONS.end()) + L" --outfile=\"" +
                   output.wstring() + L"\"";
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(compiler.c_str(), command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
                        nullptr, entry.parent_path().c_str(), &startup, &process))
    {
        throw std::system_error(static_cast<int>(GetLastError()), std::system_category(),
                                "esbuild");
    }
    const std::unique_ptr<void, HandleCloser> child(process.hProcess);
    const std::unique_ptr<void, HandleCloser> thread(process.hThread);
    if (WaitForSingleObject(child.get(), 15000) != WAIT_OBJECT_0)
    {
        if (!TerminateProcess(child.get(), 1))
        {
            OutputDebugStringW(L"Could not stop esbuild\n");
        }
        throw std::runtime_error("esbuild did not complete in time");
    }
    DWORD status = 0;
    if (!GetExitCodeProcess(child.get(), &status) || status != 0)
    {
        throw std::runtime_error("esbuild failed to compile plugin");
    }
}

struct TemporaryFile
{
    Fs::path m_path;
    ~TemporaryFile()
    {
        std::error_code error;
        Fs::remove(m_path, error);
        if (error)
        {
            OutputDebugStringW(L"Could not remove temporary bundle\n");
        }
    }
};
} // namespace

std::string loadBundle(const Fs::path& root, const Fs::path& cache, const std::string& plugin,
                       const Core::Logger& logger)
{
    const auto directory = root / "Plugins" / plugin;
    const auto key = calculateKey(directory);
    Fs::create_directories(cache);
    const auto saved = cache / (plugin + ".js");
    const auto prefix = "// " + key + " ";
    if (Fs::is_regular_file(saved))
    {
        const auto content = readFile(saved);
        if (content.starts_with(prefix) && content.size() > prefix.size() + 65)
        {
            auto source = content.substr(prefix.size() + 65);
            if (content.substr(prefix.size(), 64) == calculateDigest(source))
            {
                logger.write(Core::Level::Debug, "Plugin cache hit: " + plugin);
                return source;
            }
        }
    }
    logger.write(Core::Level::Debug, "Compiling plugin: " + plugin);
    const TemporaryFile temporary{cache /
                                  (plugin + "." + std::to_string(GetCurrentProcessId()) + ".js")};
    auto entry = directory / (plugin + ".ts");
    if (!Fs::is_regular_file(entry))
    {
        entry.replace_extension(".js");
    }
    runCompiler(root / "esbuild.exe", entry, temporary.m_path);
    auto source = readFile(temporary.m_path);
    if (source.empty() || source.size() + prefix.size() + 65 > MAX_BYTES ||
        calculateKey(directory) != key)
    {
        throw std::runtime_error("Plugin changed during compilation or has no output");
    }
    std::ofstream output(temporary.m_path, std::ios::binary);
    output << prefix << calculateDigest(source) << '\n' << source;
    output.close();
    if (!output || !MoveFileExW(temporary.m_path.c_str(), saved.c_str(), MOVEFILE_REPLACE_EXISTING))
    {
        throw std::runtime_error("Could not publish plugin cache");
    }
    return source;
}
} // namespace Kawai::Plugin
