#include "Core/Logger.h"
#include "Plugin/LivePlugin.h"

#include <Windows.h>

#include <array>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <thread>

namespace
{
int32_t __cdecl recordValue(void* instance, const int32_t* args, KawaiResult*) noexcept
{
    *static_cast<int*>(instance) = args[0];
    return 0;
}
} // namespace

void testLivePlugin()
{
    namespace Fs = std::filesystem;
    const auto directory = Fs::path("LivePluginTest") / std::to_string(GetCurrentProcessId());
    const Kawai::Core::Logger logger(directory);
    constexpr KawaiMethod METHODS[] = {{"record", 1, recordValue}};
    const KawaiService api{1, {"Probe", 1, 0}, 0, nullptr, 1, METHODS, nullptr, nullptr};
    int observed = 0;
    const std::array bindings{Kawai::Service::Binding{&api, &observed}};
    const auto input = directory / "input.js";
    const auto request = directory / "Reload.request";
    std::ofstream(request) << "invalid";
    std::ofstream(input) << "var KawaiPlugin={update(){kawai.services.Probe.record(1)}}";
    Kawai::Plugin::LivePlugin plugin(
        [&] {
            std::ifstream file(input);
            std::string source;
            if (!std::getline(file, source))
            {
                throw std::runtime_error("Compile error");
            }
            return source;
        },
        bindings, logger, directory);
    plugin.update();
    if (observed != 1)
    {
        throw std::runtime_error("Initial plugin did not run");
    }

    const auto verify = [&](char token, const std::string& source, int expected) {
        const std::string revision(32, token);
        std::ofstream(input) << source;
        std::ofstream(request) << revision;
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
        do
        {
            observed = 0;
            plugin.update();
            std::ifstream result(directory / "Reload.status");
            std::string current;
            std::string status;
            if (result >> current >> status && current == revision)
            {
                if (observed != expected || status != (expected == 1 ? "error" : "ok"))
                {
                    throw std::runtime_error("Unexpected runtime after reload");
                }
                return;
            }
            if (observed != 1)
            {
                throw std::runtime_error("Active plugin paused during compilation");
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        } while (std::chrono::steady_clock::now() < deadline);
        throw std::runtime_error("Missing reload acknowledgement");
    };
    verify('a', "", 1);
    verify('b', "throw new Error('bad module')", 1);
    verify('c', "var KawaiPlugin={update(){throw new Error('bad update')}}", 1);
    verify('d', "var KawaiPlugin={update(){kawai.services.Probe.record(2)}}", 2);
    observed = 0;
    plugin.update();
    if (observed != 2)
    {
        throw std::runtime_error("New runtime was not retained");
    }
}
