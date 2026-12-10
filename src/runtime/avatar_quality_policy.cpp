#include "runtime/avatar_quality_policy.hpp"

#include <algorithm>

namespace automind::runtime {
namespace {

PerformanceTier requestedTier(AvatarQualityOverride value, PerformanceTier automatic) {
    switch (value) {
    case AvatarQualityOverride::Minimal: return PerformanceTier::Minimal;
    case AvatarQualityOverride::Balanced: return PerformanceTier::Balanced;
    case AvatarQualityOverride::High: return PerformanceTier::High;
    case AvatarQualityOverride::Automatic: return automatic;
    }
    return automatic;
}

PerformanceTier clampToCapability(PerformanceTier requested, PerformanceTier capability) {
    return static_cast<PerformanceTier>(
        std::min(static_cast<unsigned>(requested), static_cast<unsigned>(capability)));
}

AvatarQualitySettings settingsFor(PerformanceTier tier, bool threeDimensional) {
    AvatarQualitySettings result;
    result.tier = tier;
    result.enable_three_dimensional_avatar = threeDimensional;

    switch (tier) {
    case PerformanceTier::Minimal:
        result.screen_percentage = 60;
        result.texture_pool_mb = 512;
        result.shadow_quality = 0;
        result.effects_quality = 0;
        result.animation_update_hz = 15;
        result.hair_quality = AvatarHairQuality::Cards;
        result.enable_post_processing = false;
        break;
    case PerformanceTier::Balanced:
        result.screen_percentage = 80;
        result.texture_pool_mb = 1024;
        result.shadow_quality = 1;
        result.effects_quality = 1;
        result.animation_update_hz = 30;
        result.hair_quality = AvatarHairQuality::Cards;
        result.enable_post_processing = true;
        break;
    case PerformanceTier::High:
        result.screen_percentage = 100;
        result.texture_pool_mb = 2048;
        result.shadow_quality = 2;
        result.effects_quality = 2;
        result.animation_update_hz = 60;
        result.hair_quality = AvatarHairQuality::Strands;
        result.enable_post_processing = true;
        break;
    }
    return result;
}

} // namespace

AvatarQualitySettings select_avatar_quality(const HardwareSnapshot& hardware,
                                             AvatarQualityOverride user_override,
                                             bool diagnostic_transaction_active) {
    const RuntimeProfile runtime = select_runtime_profile(hardware);
    const PerformanceTier requested = requestedTier(user_override, runtime.tier);
    const PerformanceTier selected = clampToCapability(requested, runtime.tier);

    AvatarQualitySettings result = settingsFor(
        selected, runtime.avatar_mode == AvatarMode::ThreeDimensional);

    result.safety_limited = selected != requested ||
        hardware.thermal_state == ThermalState::Hot ||
        hardware.thermal_state == ThermalState::Critical ||
        hardware.battery_saver_enabled || hardware.on_battery;

    if (hardware.thermal_state == ThermalState::Critical) {
        result = settingsFor(PerformanceTier::Minimal, false);
        result.safety_limited = true;
    }

    // ECU/diagnostic transactions take precedence over presentation. The
    // current rendering state is left untouched until the transaction ends.
    if (diagnostic_transaction_active) {
        result.apply_changes = false;
        result.allow_background_rendering = false;
        result.safety_limited = true;
    } else {
        result.allow_background_rendering = runtime.allow_background_heavy_tasks &&
            selected == PerformanceTier::High && !result.safety_limited;
    }

    if (runtime.reduce_animation_rate && selected != PerformanceTier::Minimal) {
        result.animation_update_hz = std::min<std::uint8_t>(
            result.animation_update_hz, 20);
    }

    return result;
}

} // namespace automind::runtime
