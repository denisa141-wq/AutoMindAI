#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace automindai {

struct AdaptiveWorkspaceConfig {
    std::filesystem::path state_directory;
    double reserve_free_percent{15.0};
    double max_capacity_percent{25.0};
    std::uint64_t minimum_budget_bytes{128ULL * 1024ULL * 1024ULL};
    std::uint64_t maximum_budget_bytes{10ULL * 1024ULL * 1024ULL * 1024ULL};
};

struct VerificationEvidence {
    bool build_passed{false};
    bool tests_passed{false};
    bool independent_review_passed{false};
    std::string source_snapshot_id;
};

struct AdaptiveWorkspaceStatus {
    std::filesystem::path root;
    std::uint64_t filesystem_capacity_bytes{0};
    std::uint64_t filesystem_available_bytes{0};
    std::uint64_t reserved_free_bytes{0};
    std::uint64_t budget_bytes{0};
    std::uint64_t current_usage_bytes{0};
    std::uint64_t remaining_budget_bytes{0};
    bool growth_allowed{false};
};

class AdaptiveWorkspace final {
public:
    explicit AdaptiveWorkspace(AdaptiveWorkspaceConfig config);
    [[nodiscard]] AdaptiveWorkspaceStatus initialize();
    [[nodiscard]] AdaptiveWorkspaceStatus refresh() const;
    [[nodiscard]] bool can_allocate(std::uint64_t requested_bytes) const;
    [[nodiscard]] std::filesystem::path verified_directory() const;
    [[nodiscard]] std::filesystem::path in_progress_directory() const;
    [[nodiscard]] std::filesystem::path review_directory() const;
    [[nodiscard]] std::filesystem::path rejected_directory() const;
    [[nodiscard]] std::filesystem::path archive_directory() const;
    [[nodiscard]] bool promote_verified(
        const std::filesystem::path& relative_artifact,
        const VerificationEvidence& evidence,
        std::string& error);
    [[nodiscard]] const std::vector<std::string>& areas() const noexcept;

private:
    AdaptiveWorkspaceConfig config_;
    std::filesystem::path root_;
    std::vector<std::string> areas_;
};

} // namespace automindai
