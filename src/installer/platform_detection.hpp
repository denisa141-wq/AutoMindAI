#pragma once

#include "installer/dependency_policy.hpp"

#include <string>

namespace automind::installer {

[[nodiscard]] Platform detect_platform() noexcept;
[[nodiscard]] std::string detect_architecture();

} // namespace automind::installer
