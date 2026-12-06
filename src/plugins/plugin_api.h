#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define AUTOMINDAI_PLUGIN_ABI_V1 1u

/* Stable C ABI: do not pass STL objects, exceptions, or C++ ownership across it. */
typedef struct AutomindaiPluginApiV1 {
    uint32_t abi_version;
    void* (*create)(void);
    void (*destroy)(void* instance);
    const char* (*id)(void* instance);
    size_t (*dependency_count)(void* instance);
    const char* (*dependency_at)(void* instance, size_t index);
    int (*initialize)(void* instance, char* error_buffer, size_t error_buffer_size);
    void (*shutdown)(void* instance);
} AutomindaiPluginApiV1;

typedef const AutomindaiPluginApiV1* (*AutomindaiGetPluginApiV1)(void);

#if defined(_WIN32)
#define AUTOMINDAI_PLUGIN_EXPORT __declspec(dllexport)
#else
#define AUTOMINDAI_PLUGIN_EXPORT __attribute__((visibility("default")))
#endif

#ifdef __cplusplus
}
#endif
