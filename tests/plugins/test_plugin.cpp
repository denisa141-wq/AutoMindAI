#include "plugins/plugin_api.h"

#include <new>

namespace {
void* create_instance() { return new (std::nothrow) int(0); }
void destroy_instance(void* instance) { delete static_cast<int*>(instance); }
const char* plugin_id(void*) { return "test.plugin"; }
size_t dependency_count(void*) { return 0; }
const char* dependency_at(void*, size_t) { return nullptr; }
int initialize(void* instance, char* error, size_t error_size) {
    if (instance == nullptr) return 1;
    *static_cast<int*>(instance) = 1;
    if (error != nullptr && error_size > 0) error[0] = '\0';
    return 0;
}
void shutdown(void* instance) {
    if (instance != nullptr) *static_cast<int*>(instance) = 0;
}

const AutomindaiPluginApiV1 api{
    AUTOMINDAI_PLUGIN_ABI_V1,
    &create_instance,
    &destroy_instance,
    &plugin_id,
    &dependency_count,
    &dependency_at,
    &initialize,
    &shutdown
};
}

extern "C" AUTOMINDAI_PLUGIN_EXPORT
const AutomindaiPluginApiV1* automindai_get_plugin_api_v1(void) {
    return &api;
}
