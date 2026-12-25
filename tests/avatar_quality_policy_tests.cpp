#include "runtime/avatar_quality_policy.hpp"

#include <cassert>

using namespace automind::runtime;

int main() {
    HardwareSnapshot low;
    low.logical_cpu_cores = 2;
    low.total_ram_mb = 2048;
    low.available_ram_mb = 512;
    const auto minimal = select_avatar_quality(low);
    assert(minimal.tier == PerformanceTier::Minimal);
    assert(minimal.screen_percentage == 60);
    assert(!minimal.enable_three_dimensional_avatar);
    assert(!minimal.enable_post_processing);

    HardwareSnapshot balanced;
    balanced.logical_cpu_cores = 6;
    balanced.total_ram_mb = 16384;
    balanced.available_ram_mb = 8192;
    balanced.graphics_adapter_available = true;
    const auto middle = select_avatar_quality(balanced);
    assert(middle.tier == PerformanceTier::Balanced);
    assert(middle.screen_percentage == 80);
    assert(middle.animation_update_hz == 30);
    assert(middle.enable_three_dimensional_avatar);

    HardwareSnapshot capable;
    capable.logical_cpu_cores = 12;
    capable.total_ram_mb = 32768;
    capable.available_ram_mb = 16384;
    capable.dedicated_gpu_memory_mb = 8192;
    capable.graphics_adapter_available = true;
    capable.gpu_compute_available = true;
    capable.power_state_known = true;
    capable.battery_saver_state_known = true;
    capable.cpu_usage_known = true;
    capable.cpu_usage_percent = 10.0;
    capable.thermal_state = ThermalState::Normal;
    capable.available_dedicated_gpu_memory_mb = 4096U;
    const auto high = select_avatar_quality(capable);
    assert(high.tier == PerformanceTier::High);
    assert(high.screen_percentage == 100);
    assert(high.hair_quality == AvatarHairQuality::Strands);
    assert(high.animation_update_hz == 60);
    assert(high.allow_background_rendering);

    const auto userLimited = select_avatar_quality(
        capable, AvatarQualityOverride::Minimal);
    assert(userLimited.tier == PerformanceTier::Minimal);
    assert(!userLimited.safety_limited);

    const auto overRequested = select_avatar_quality(
        balanced, AvatarQualityOverride::High);
    assert(overRequested.tier == PerformanceTier::Balanced);
    assert(overRequested.safety_limited);

    const auto diagnosticBusy = select_avatar_quality(
        capable, AvatarQualityOverride::Automatic, true);
    assert(!diagnosticBusy.apply_changes);
    assert(!diagnosticBusy.allow_background_rendering);
    assert(diagnosticBusy.safety_limited);
    assert(diagnosticBusy.tier == PerformanceTier::High);

    capable.thermal_state = ThermalState::Critical;
    const auto critical = select_avatar_quality(
        capable, AvatarQualityOverride::High);
    assert(critical.tier == PerformanceTier::Minimal);
    assert(critical.safety_limited);
    assert(!critical.enable_three_dimensional_avatar);
    assert(critical.apply_changes);

    return 0;
}
