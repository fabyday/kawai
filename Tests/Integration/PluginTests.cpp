#include "Core/Logger.h"
#include "Plugin/Runtime.h"

#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>

namespace
{
struct Desktop
{
    int m_dpi = 144;
    int m_minimized = 0;
    int m_maximized = 0;
    int m_bottom = 800;
    int m_calls = 0;
    std::array<int32_t, 7> m_border{};
};

int32_t __cdecl getForeground(void* instance, const int32_t*, KawaiResult* output) noexcept
{
    const auto& desktop = *static_cast<Desktop*>(instance);
    *output = {7,
               {{"visible", 1},
                {"minimized", desktop.m_minimized},
                {"maximized", desktop.m_maximized},
                {"left", -1920},
                {"right", 0},
                {"top", 0},
                {"bottom", desktop.m_bottom}}};
    return 0;
}

int32_t __cdecl findDisplay(void* instance, const int32_t* args, KawaiResult* output) noexcept
{
    const auto& desktop = *static_cast<Desktop*>(instance);
    if (args[0] != -1920 || args[1] || args[2] || args[3] != desktop.m_bottom)
    {
        return -1;
    }
    *output = {
        5, {{"left", -1920}, {"right", 0}, {"top", 0}, {"bottom", 1080}, {"dpi", desktop.m_dpi}}};
    return 0;
}

int32_t __cdecl showRoundedBorder(void* instance, const int32_t* args, KawaiResult*) noexcept
{
    auto& desktop = *static_cast<Desktop*>(instance);
    ++desktop.m_calls;
    std::copy_n(args, desktop.m_border.size(), desktop.m_border.begin());
    return 0;
}

int32_t __cdecl hideBorder(void* instance, const int32_t*, KawaiResult*) noexcept
{
    auto& desktop = *static_cast<Desktop*>(instance);
    ++desktop.m_calls;
    desktop.m_border.fill(0);
    return 0;
}

void requireResult(bool condition)
{
    if (!condition)
    {
        throw std::runtime_error("Unexpected managed service result");
    }
}
} // namespace

void testPlugin()
{
    using Kawai::Plugin::Runtime;
    using Kawai::Service::Binding;
    constexpr KawaiMethod WINDOW[] = {{"getForeground", 0, getForeground}};
    constexpr KawaiMethod DISPLAY[] = {{"findDisplay", 4, findDisplay}};
    constexpr KawaiMethod OVERLAY[] = {{"showRoundedBorder", 7, showRoundedBorder},
                                       {"hideBorder", 0, hideBorder}};
    const KawaiService window{1, {"Window", 1, 0}, 0, nullptr, 1, WINDOW, nullptr, nullptr};
    const KawaiService display{1, {"Display", 1, 0}, 0, nullptr, 1, DISPLAY, nullptr, nullptr};
    const KawaiService overlay{1, {"Overlay", 1, 0}, 0, nullptr, 2, OVERLAY, nullptr, nullptr};
    Desktop desktop;
    const std::array bindings{Binding{&window, &desktop}, Binding{&display, &desktop},
                              Binding{&overlay, &desktop}};
    const auto directory = std::filesystem::path("PluginTest");
    std::filesystem::create_directories(directory);
    const auto setting = directory / "LogLevel.txt";
    std::ofstream(setting) << "INFO";
    Kawai::Core::Logger logger(directory);
    logger.write(Kawai::Core::Level::Debug, "filtered-debug");
    std::ofstream(setting) << "DEBUG";
    logger.refresh();
    logger.write(Kawai::Core::Level::Verbose, "filtered-verbose");
    std::ofstream(setting) << "VERBOSE";
    logger.refresh();
    logger.write(Kawai::Core::Level::Verbose, "enabled-verbose");
    std::ifstream file("FocusBorder.test.js");
    const std::string bundle(std::istreambuf_iterator<char>{file}, {});
    requireResult(!bundle.empty());
    Runtime plugin(bundle, bindings, logger);
    std::ifstream logs(directory / "Logs" / "Kawai.log");
    const std::string messages(std::istreambuf_iterator<char>{logs}, {});
    requireResult(messages.find("filtered-") == std::string::npos &&
                  messages.find("[VERBOSE] enabled-verbose") != std::string::npos &&
                  messages.find("[DEBUG] FocusBorder initialized") != std::string::npos);
    requireResult(desktop.m_calls == 0);
    plugin.update();
    requireResult(desktop.m_border == std::array<int32_t, 7>{-1927, -7, 7, 807, 5, 0x24D8FF, 21});
    desktop.m_bottom = 1080;
    plugin.update();
    requireResult(desktop.m_border[4] == 0);
    desktop.m_maximized = 1;
    desktop.m_dpi = 96;
    plugin.update();
    requireResult(desktop.m_border[4] == 3 && desktop.m_border[6] == 14);
    desktop.m_minimized = 1;
    plugin.update();
    requireResult(desktop.m_border[4] == 0 && desktop.m_calls == 4);

    for (const auto* script :
         {"kawai.services.Overlay.hideBorder();",
          "var KawaiPlugin={update(){kawai.services.Overlay.hideBorder(1)}}",
          "var KawaiPlugin={update(){kawai.services.Overlay.showRoundedBorder(1,2,3,4,0.5,6,10)}}",
          "var KawaiPlugin={update(){kawai.services.Undeclared.run()}}",
          "var KawaiPlugin={update(){while(true){}}}"})
    {
        try
        {
            Runtime invalid(script, bindings, logger);
            invalid.update();
        }
        catch (const std::runtime_error&)
        {
            continue;
        }
        throw std::runtime_error("Expected a script error");
    }
    requireResult(desktop.m_calls == 4);
}
