#pragma once

#include <stdint.h>

#define KAWAI_SERVICE_ABI 1U
#define KAWAI_MAX_ARGUMENTS 16U
#define KAWAI_MAX_FIELDS 16U

// Windows x64. All calls are synchronous on the host thread. No exceptions,
// outstanding workers or borrowed pointers may escape a call. Descriptor,
// method, dependency and field names are immutable DLL-owned UTF-8 literals.
// C callers require typedefs. C++ using declarations would break the C SDK.
// NOLINTBEGIN(modernize-use-using)
typedef struct KawaiDependency
{
    const char* m_id;
    uint32_t m_major;
    uint32_t m_minor;
} KawaiDependency;

typedef struct KawaiField
{
    const char* m_name;
    int32_t m_value;
} KawaiField;

typedef struct KawaiResult
{
    uint32_t m_count;
    KawaiField m_fields[KAWAI_MAX_FIELDS];
} KawaiResult;

// The host supplies exactly m_arity signed integers and a zeroed result.
// Return zero on success, nonzero on failure. No native handles in results.
typedef struct KawaiMethod
{
    const char* m_name;
    uint32_t m_arity;
    int32_t(__cdecl* m_invoke)(void* instance, const int32_t* args, KawaiResult* result);
} KawaiMethod;

typedef struct KawaiService
{
    uint32_t m_abi;
    KawaiDependency m_api;
    uint32_t m_dependencyCount;
    const KawaiDependency* m_dependencies;
    uint32_t m_methodCount;
    const KawaiMethod* m_methods;
    // Null means initialization failed and the DLL has cleaned up. Each
    // successful create is paired with exactly one destroy in the same DLL.
    void*(__cdecl* m_create)(void);
    void(__cdecl* m_destroy)(void* instance);
} KawaiService;

// Export getKawaiService with C linkage. Return null for unsupported ABI.
// The host retains the descriptor until shutdown. Reload requires a restart.
typedef const KawaiService*(__cdecl* KawaiQuery)(uint32_t abi);
// NOLINTEND(modernize-use-using)
