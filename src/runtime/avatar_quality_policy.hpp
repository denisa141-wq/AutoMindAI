#pragma once

#include "runtime/hardware_profile.hpp"

#include <cstdint>

namespace automind::runtime {

enum class AvatarQualityOverride {
    Automatic,
    Minimal,
    Balanced,
    High
};

enum class AvatarHairQuality {
    Cards,
    Strands
};

struct AvatarQualitySettings {
    PerformanceTier tier{PerformanceTier::Minimal};
    std::uint16_t screen_percentage{60};
    std::uint32_t texture_pool_mb{512};
    std::uint8_t shadow_quality{0};
    std::uint8_t effects_quality{0};
    std::uint8_t animation_update_hz{15};
    AvatarHairQuality hair_quality{AvatarHairQuality::Cards};
    bool enable_post_processing{false};
    bool enable_three_dimensional_avatar{false};
    bool allow_background_rendering{false};
    bool apply_changes{true};
    bool safety_limited{false};
};

// Produces a reversible rendering recommendation only. It never writes engine
// configuration or changes hardware/driver/power settings.
[[nodiscard]] AvatarQualitySettings select_avatar_quality(
    const HardwareSnapshot& hardware,
    AvatarQualityOverride user_override = AvatarQualityOverride::Automatic,
    bool diagnostic_transaction_active = false);

} // namespace automind::runtime
