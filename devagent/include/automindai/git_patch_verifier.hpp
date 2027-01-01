#pragma once

#include <filesystem>
#include <string>

namespace automindai {

struct GitPatchVerification {
    bool passed{false};
    int exit_code{-1};
    std::string diagnostic;
};

class GitPatchVerifier final {
public:
    [[nodiscard]] static GitPatchVerification verify(
        const std::filesystem::path& source_workspace,
        const std::filesystem::path& patch_path);
    // These operations are for an isolated, non-Git candidate snapshot only.
    [[nodiscard]] static GitPatchVerification verify_candidate_snapshot(
        const std::filesystem::path& candidate_directory,
        const std::filesystem::path& patch_path);
    [[nodiscard]] static GitPatchVerification apply_to_candidate_snapshot(
        const std::filesystem::path& candidate_directory,
        const std::filesystem::path& patch_path);
};

} // namespace automindai
