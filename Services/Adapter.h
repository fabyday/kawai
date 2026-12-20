#pragma once

#include "Native/KawaiService.h"

#include <exception>
#include <memory>

namespace Kawai::Services
{
template <typename State> void* __cdecl createInstance() noexcept
{
    try
    {
        return std::make_unique<State>().release();
    }
    catch (...)
    {
        return nullptr;
    }
}

template <typename State> void __cdecl destroyInstance(void* instance) noexcept
{
    const std::unique_ptr<State> owner(static_cast<State*>(instance));
}

template <typename State, auto Function>
int32_t __cdecl invokeMethod(void* instance, const int32_t* args, KawaiResult* result) noexcept
{
    try
    {
        Function(*static_cast<State*>(instance), args, *result);
        return 0;
    }
    catch (...)
    {
        return -1;
    }
}
} // namespace Kawai::Services
