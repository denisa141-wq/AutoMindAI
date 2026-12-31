#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace automindai {

struct GnuCppToolchain {
    std::filesystem::path compiler;
    std::vector<std::filesystem::path> helper_executables;
};

// Resolve the exact GCC driver helpers without invoking a shell. Returned paths
// are canonical, executable files beneath /usr. Failure is explicit so callers
// can keep the build/test handler disabled rather than guessing tool locations.
[[nodiscard]] std::optional<GnuCppToolchain> discover_gnu_cpp_toolchain(
    const std::filesystem::path& compiler, std::string& error);

} // namespace automindai
