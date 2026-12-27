#pragma once

#include <chrono>
#include <optional>
#include <string_view>

namespace automindai {

class SystemdNotifier final {
public:
    // Returns true when systemd notification is not configured or delivery succeeds.
    [[nodiscard]] static bool notify(std::string_view state) noexcept;

    // Returns half WATCHDOG_USEC when this process is the configured watchdog target.
    [[nodiscard]] static std::optional<std::chrono::microseconds>
    watchdog_interval() noexcept;
};

} // namespace automindai
