#include "plugins/plugin_api.h"

#include <stdexcept>

namespace {
void* create_instance() { return new int(7); }
void destroy_instance(void* instance) {
    delete static_cast<int*>(instance);
    throw std::runtime_error("intentional destroy exception");
}
const char* plugin_id(void*) { return "throwing-destroy-test"; }
size_t dependency_count(void*) { return 257; }
const char* dependency_at(void*, size_t) { return nullptr; }
int initialize(void*, char*, size_t) { return 0; }
void shutdown(void*) {}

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
