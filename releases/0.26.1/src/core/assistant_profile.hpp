#pragma once
#include "common/result.hpp"
#include "core/config.hpp"
#include <string>

namespace automind::core {

struct AssistantProfile {
    std::string name{"AutoMind"};
    std::string language{"ru-RU"};
    std::string avatar_gender{"female"};
    std::string avatar_style{"realistic-3d"};
    std::string voice_id{"ru-RU-female-1"};
    std::string voice_style{"calm"};
    std::string communication_style{"technical"};
    bool speech_enabled{true};

    static common::Result<AssistantProfile> from_config(const Config& config);
    [[nodiscard]] common::Result<void> validate() const;
};

} // namespace automind::core
