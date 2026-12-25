#pragma once

#include <string_view>

namespace automind::installer {

// Rejects absolute paths, traversal, drive/ADS syntax and control characters.
// This is a path policy only; archive format and link metadata need separate checks.
[[nodiscard]] bool is_safe_archive_entry(std::string_view entry) noexcept;

} // namespace automind::installer
