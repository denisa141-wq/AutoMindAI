#include "automindai/system_resource_sampler.hpp"

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <chrono>
#include <thread>

int main() {
    automindai::SystemResourceSampler sampler;
    assert(!sampler.sample());

    std::optional<automindai::ResourceTelemetry> telemetry;
    for (int attempt = 0; attempt < 5 && !telemetry; ++attempt) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        telemetry = sampler.sample(attempt == 4);
    }

    assert(telemetry.has_value());
    assert(telemetry->cpu_usage_percent >= 0.0 &&
           telemetry->cpu_usage_percent <= 100.0);
    assert(telemetry->memory_usage_percent >= 0.0 &&
           telemetry->memory_usage_percent <= 100.0);
    assert(telemetry->disk_free_percent >= 0.0 &&
           telemetry->disk_free_percent <= 100.0);
    return 0;
}
