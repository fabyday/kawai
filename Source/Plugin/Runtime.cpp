#include "Plugin/Runtime.h"

#include "Core/Logger.h"

#include <quickjs.h>

#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace Kawai::Plugin
{
namespace
{
using Clock = std::chrono::steady_clock;

struct Method
{
    void* m_instance;
    const KawaiMethod* m_method;
};

struct Value
{
    JSContext* m_context;
    JSValue m_value;

    ~Value()
    {
        JS_FreeValue(m_context, m_value);
    }
};

void setProperty(JSContext* context, JSValue object, const char* name, JSValue value)
{
    if (JS_IsException(value) ||
        JS_DefinePropertyValueStr(context, object, name, value, JS_PROP_ENUMERABLE) < 0)
    {
        throw std::runtime_error("Could not bind plugin property");
    }
}

[[noreturn]] void throwScriptError(JSContext* context)
{
    const Value exception{context, JS_GetException(context)};
    const char* message = JS_ToCString(context, exception.m_value);
    const std::runtime_error failure(message ? message : "Plugin execution failed");
    if (message)
    {
        JS_FreeCString(context, message);
    }
    throw failure;
}
} // namespace

struct Runtime::State
{
    explicit State(const Core::Logger& logger) : m_logger(logger)
    {
        if (!m_runtime)
        {
            throw std::runtime_error("Could not create QuickJS runtime");
        }
        JS_SetMemoryLimit(m_runtime.get(), size_t{32} * 1024 * 1024);
        JS_SetMaxStackSize(m_runtime.get(), size_t{512} * 1024);
        m_context.reset(JS_NewContext(m_runtime.get()));
        if (!m_context)
        {
            throw std::runtime_error("Could not create QuickJS context");
        }
        JS_SetContextOpaque(m_context.get(), this);
        JS_SetInterruptHandler(m_runtime.get(), checkDeadline, this);
    }

    ~State()
    {
        JS_FreeValue(m_context.get(), m_update);
    }

    static int checkDeadline(JSContext*, void* opaque) noexcept
    {
        return Clock::now() >= static_cast<State*>(opaque)->m_deadline;
    }

    static JSValue writeLog(JSContext* context, JSValueConst, int count, JSValueConst* args,
                            int level) noexcept
    {
        if (count != 1 || !JS_IsString(args[0]))
        {
            return JS_ThrowTypeError(context, "Expected one string");
        }
        size_t size = 0;
        const char* message = JS_ToCStringLen(context, &size, args[0]);
        if (!message)
        {
            return JS_EXCEPTION;
        }
        const auto& state = *static_cast<State*>(JS_GetContextOpaque(context));
        state.m_logger.write(static_cast<Core::Level>(level), std::string_view(message, size));
        JS_FreeCString(context, message);
        return JS_UNDEFINED;
    }

    static JSValue invokeMethod(JSContext* context, JSValueConst, int count, JSValueConst* args,
                                int index) noexcept
    {
        const auto& state = *static_cast<State*>(JS_GetContextOpaque(context));
        if (!state.m_active)
        {
            return JS_ThrowTypeError(context, "Services are available only during update()");
        }
        const auto& binding = state.m_methods[static_cast<size_t>(index)];
        const auto& method = *binding.m_method;
        if (count != static_cast<int>(method.m_arity))
        {
            return JS_ThrowTypeError(context, "Invalid argument count for %s", method.m_name);
        }
        std::array<int32_t, KAWAI_MAX_ARGUMENTS> numbers{};
        for (uint32_t offset = 0; offset < method.m_arity; ++offset)
        {
            double value = 0;
            if (!JS_IsNumber(args[offset]) || JS_ToFloat64(context, &value, args[offset]) < 0 ||
                !std::isfinite(value) || std::trunc(value) != value || value < INT32_MIN ||
                value > INT32_MAX)
            {
                return JS_ThrowTypeError(context, "Expected int32 for %s", method.m_name);
            }
            numbers[offset] = static_cast<int32_t>(value);
        }
        KawaiResult result{};
        if (method.m_invoke(binding.m_instance, numbers.data(), &result) != 0 ||
            result.m_count > KAWAI_MAX_FIELDS)
        {
            return JS_ThrowInternalError(context, "Service call failed: %s", method.m_name);
        }
        if (result.m_count == 0)
        {
            return JS_NULL;
        }
        const auto object = JS_NewObjectProto(context, JS_NULL);
        if (JS_IsException(object))
        {
            return JS_EXCEPTION;
        }
        for (uint32_t offset = 0; offset < result.m_count; ++offset)
        {
            const auto& field = result.m_fields[offset];
            if (!field.m_name)
            {
                JS_FreeValue(context, object);
                return JS_ThrowInternalError(context, "Missing result field name");
            }
            if (JS_DefinePropertyValueStr(context, object, field.m_name,
                                          JS_NewInt32(context, field.m_value),
                                          JS_PROP_ENUMERABLE) < 0)
            {
                JS_FreeValue(context, object);
                return JS_EXCEPTION;
            }
        }
        return object;
    }

    void bindServices(std::span<const Service::Binding> bindings)
    {
        auto* context = m_context.get();
        const Value global{context, JS_GetGlobalObject(context)};
        const auto root = JS_NewObjectProto(context, JS_NULL);
        setProperty(context, global.m_value, "kawai", root);
        const auto log = JS_NewObjectProto(context, JS_NULL);
        setProperty(context, root, "log", log);
        constexpr std::array NAMES{"verbose", "debug", "info", "warn", "error"};
        int level = 0;
        for (const auto* name : NAMES)
        {
            setProperty(
                context, log, name,
                JS_NewCFunctionMagic(context, writeLog, name, 1, JS_CFUNC_generic_magic, level++));
        }
        const auto services = JS_NewObjectProto(context, JS_NULL);
        setProperty(context, root, "services", services);
        for (const auto& binding : bindings)
        {
            const auto& api = *binding.m_service;
            const auto object = JS_NewObjectProto(context, JS_NULL);
            setProperty(context, services, api.m_api.m_id, object);
            for (uint32_t offset = 0; offset < api.m_methodCount; ++offset)
            {
                if (m_methods.size() >= INT16_MAX)
                {
                    throw std::runtime_error("Too many service methods");
                }
                const auto& method = api.m_methods[offset];
                const auto index = static_cast<int>(m_methods.size());
                m_methods.push_back({binding.m_instance, &method});
                setProperty(context, object, method.m_name,
                            JS_NewCFunctionMagic(context, invokeMethod, method.m_name,
                                                 static_cast<int>(method.m_arity),
                                                 JS_CFUNC_generic_magic, index));
            }
        }
    }

    const Core::Logger& m_logger;
    std::vector<Method> m_methods;
    Clock::time_point m_deadline = Clock::time_point::max();
    bool m_active = false;
    std::unique_ptr<JSRuntime, decltype(&JS_FreeRuntime)> m_runtime{JS_NewRuntime(),
                                                                    JS_FreeRuntime};
    std::unique_ptr<JSContext, decltype(&JS_FreeContext)> m_context{nullptr, JS_FreeContext};
    JSValue m_update = JS_UNDEFINED;
};

Runtime::Runtime(const std::string& bundle, std::span<const Service::Binding> bindings,
                 const Core::Logger& logger)
    : m_state(std::make_unique<State>(logger))
{
    m_state->bindServices(bindings);
    auto* context = m_state->m_context.get();
    const auto script = bundle + "\n;KawaiPlugin.update";
    m_state->m_deadline = Clock::now() + std::chrono::seconds(1);
    m_state->m_update =
        JS_Eval(context, script.c_str(), script.size(), "plugin.js", JS_EVAL_TYPE_GLOBAL);
    if (JS_IsException(m_state->m_update))
    {
        throwScriptError(context);
    }
    if (!JS_IsFunction(context, m_state->m_update))
    {
        throw std::runtime_error("Plugin must export update()");
    }
}

Runtime::~Runtime() = default;

void Runtime::update()
{
    auto* context = m_state->m_context.get();
    m_state->m_deadline = Clock::now() + std::chrono::milliseconds(100);
    m_state->m_active = true;
    const Value result{context, JS_Call(context, m_state->m_update, JS_UNDEFINED, 0, nullptr)};
    m_state->m_active = false;
    if (JS_IsException(result.m_value))
    {
        throwScriptError(context);
    }
    if (JS_IsPromise(result.m_value))
    {
        throw std::runtime_error("Async plugins are not supported");
    }
}
} // namespace Kawai::Plugin
