#include "plugins/plugin_api.h"

namespace {
const AutomindaiPluginApiV1 incompatible_api{
    999u, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr
};
}

extern "C" AUTOMINDAI_PLUGIN_EXPORT
const AutomindaiPluginApiV1* automindai_get_plugin_api_v1(void) {
    return &incompatible_api;
}
