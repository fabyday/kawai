#include "Policy.h"

#include "PolicySource.h"

#include <Windows.h>
#include <jsrt.h>

#include <cstddef>
#include <stdexcept>
#include <string>

namespace Kawai::Demo
{
namespace
{
void checkResult(JsErrorCode code)
{
    if (code != JsNoError)
    {
        throw std::runtime_error("FocusBorder JSRT error " + std::to_string(code));
    }
}

void disposeRuntime(JsRuntimeHandle runtime) noexcept
{
    if (JsSetCurrentContext(nullptr) != JsNoError || JsDisposeRuntime(runtime) != JsNoError)
    {
        OutputDebugStringW(L"Could not release the demo JS runtime.\n");
    }
}

JsPropertyIdRef getPropertyId(const wchar_t* name)
{
    JsPropertyIdRef id = nullptr;
    checkResult(JsGetPropertyIdFromName(name, &id));
    return id;
}

void setFlag(JsValueRef object, const wchar_t* name, bool flag)
{
    JsValueRef value = nullptr;
    checkResult(JsBoolToBoolean(flag, &value));
    checkResult(JsSetProperty(object, getPropertyId(name), value, true));
}
} // namespace

Policy::Policy()
{
    checkResult(
        JsCreateRuntime(JsRuntimeAttributeDisableNativeCodeGeneration, nullptr, &m_runtime));
    try
    {
        JsContextRef context = nullptr;
        checkResult(JsCreateContext(m_runtime, &context));
        checkResult(JsSetCurrentContext(context));
        checkResult(JsRunScript(POLICY_SOURCE, 0, L"FocusBorder/index.js", &m_resolver));
        checkResult(JsAddRef(m_resolver, nullptr));
    }
    catch (...)
    {
        disposeRuntime(m_runtime);
        throw;
    }
}

Policy::~Policy()
{
    if (JsRelease(m_resolver, nullptr) != JsNoError)
    {
        OutputDebugStringW(L"Could not release the demo resolver.\n");
    }
    disposeRuntime(m_runtime);
}

std::optional<Border> Policy::resolveBorder(const Foreground& foreground) const
{
    JsValueRef object = nullptr;
    checkResult(JsCreateObject(&object));
    setFlag(object, L"visible", foreground.m_visible);
    setFlag(object, L"minimized", foreground.m_minimized);
    setFlag(object, L"cloaked", foreground.m_cloaked);
    setFlag(object, L"shell", foreground.m_shell);
    setFlag(object, L"tool", foreground.m_tool);
    setFlag(object, L"fullscreen", foreground.m_fullscreen);

    JsValueRef receiver = nullptr;
    checkResult(JsGetUndefinedValue(&receiver));
    JsValueRef arguments[] = {receiver, object};
    JsValueRef result = nullptr;
    checkResult(JsCallFunction(m_resolver, arguments, 2, &result));
    JsValueType type{};
    checkResult(JsGetValueType(result, &type));
    if (type == JsNull)
    {
        return std::nullopt;
    }

    JsValueRef color = nullptr;
    JsValueRef width = nullptr;
    checkResult(JsGetProperty(result, getPropertyId(L"color"), &color));
    checkResult(JsGetProperty(result, getPropertyId(L"width"), &width));
    const wchar_t* text = nullptr;
    std::size_t length = 0;
    checkResult(JsStringToPointer(color, &text, &length));
    int dips = 0;
    checkResult(JsNumberToInt(width, &dips));
    if (length != 7 || text[0] != L'#' || dips < 1 || dips > 12)
    {
        throw std::runtime_error("Invalid border style");
    }
    return Border{std::stoul(std::wstring(text + 1, 6), nullptr, 16), dips};
}
} // namespace Kawai::Demo
