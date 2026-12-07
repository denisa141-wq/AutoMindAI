#pragma once

#include <string>
#include <string_view>

namespace automind::ai {

enum class InteractionMode {
    Diagnostics,
    Programming,
    Social
};

class InteractionModeRouter final {
public:
    InteractionMode update(std::string_view user_text);
    [[nodiscard]] InteractionMode current() const noexcept;
    void set_current(InteractionMode mode) noexcept;
    [[nodiscard]] static std::string_view id(InteractionMode mode) noexcept;
    [[nodiscard]] static std::string_view system_instruction(InteractionMode mode) noexcept;

private:
    InteractionMode current_{InteractionMode::Diagnostics};
};

} // namespace automind::ai
