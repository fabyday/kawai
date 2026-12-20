#include "Adapter.h"

#include <Windows.h>
#include <shellscalingapi.h>

namespace Kawai::Services
{
namespace
{
struct Display
{
};

void findDisplay(Display&, const int32_t* args, KawaiResult& result)
{
    const RECT bounds{args[0], args[1], args[2], args[3]};
    if (bounds.left >= bounds.right || bounds.top >= bounds.bottom)
    {
        return;
    }
    const HMONITOR monitor = MonitorFromRect(&bounds, MONITOR_DEFAULTTONULL);
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    UINT dpi = 0;
    UINT vertical = 0;
    if (!monitor || !GetMonitorInfoW(monitor, &info) ||
        FAILED(GetDpiForMonitor(monitor, MDT_EFFECTIVE_DPI, &dpi, &vertical)))
    {
        return;
    }
    const auto& area = info.rcMonitor;
    const auto& work = info.rcWork;
    result = {9,
              {{"left", area.left},
               {"top", area.top},
               {"right", area.right},
               {"bottom", area.bottom},
               {"workLeft", work.left},
               {"workTop", work.top},
               {"workRight", work.right},
               {"workBottom", work.bottom},
               {"dpi", static_cast<int32_t>(dpi)}}};
}

constexpr KawaiMethod METHODS[] = {{"findDisplay", 4, invokeMethod<Display, findDisplay>}};
constexpr KawaiService SERVICE{
    KAWAI_SERVICE_ABI,       {"Display", 1, 0},       0, nullptr, 1, METHODS,
    createInstance<Display>, destroyInstance<Display>};
} // namespace
} // namespace Kawai::Services

extern "C" __declspec(dllexport) const KawaiService* __cdecl getKawaiService(uint32_t abi) noexcept
{
    return abi == KAWAI_SERVICE_ABI ? &Kawai::Services::SERVICE : nullptr;
}
