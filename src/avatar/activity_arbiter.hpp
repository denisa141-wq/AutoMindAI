#pragma once

#include "avatar/avatar_controller.hpp"

namespace automind::avatar {

// Combines independent activity producers without allowing late lower-priority
// notifications (for example chat completion) to mask active TTS playback.
[[nodiscard]] constexpr Activity resolve_activity(bool speaking,
                                                   bool synthesizing,
                                                   bool thinking,
                                                   bool listening) noexcept {
    if (speaking) return Activity::Speaking;
    if (synthesizing || thinking) return Activity::Thinking;
    if (listening) return Activity::Listening;
    return Activity::Idle;
}

} // namespace automind::avatar
