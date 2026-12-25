#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace automind::installer {

enum class Platform {
    Unknown,
    Windows,
    Linux,
    MacOS,
    Android,
    IOS
};

enum class Decision {
    Install,
    Update,
    Keep,
    KeepNewerInstalled,
    KeepUserManaged,
    SkipFeatureDisabled,
    SkipUnsupportedPlatform,
    SkipUnsupportedArchitecture,
    RejectInvalidCandidate,
    RejectPrerelease,
    RejectUnverifiedArtifact,
    RejectInsufficientMemory,
    RejectInsufficientDisk,
    ManualReview
};

struct Environment {
    Platform platform{Platform::Unknown};
    std::string architecture;
    std::uint64_t available_ram_mb{0};
    bool memory_known{false};
    std::uint64_t free_disk_mb{0};
    bool disk_known{false};
};

struct Candidate {
    std::string id;
    std::string version;
    std::string artifact_url;
    std::string sha256;
    std::vector<std::string> allowed_hosts;
    std::vector<Platform> platforms;
    std::vector<std::string> architectures;
    std::uint64_t minimum_ram_mb{0};
    std::uint64_t minimum_free_disk_mb{0};
    bool feature_enabled{false};
    bool required{false};
    bool prerelease{false};
    bool digest_verified{false};
    bool signature_required{false};
    bool signature_verified{false};
};

struct InstalledComponent {
    bool present{false};
    std::string version;
    bool managed_by_automindai{false};
};

struct Plan {
    Decision decision{Decision::RejectInvalidCandidate};
    std::string reason;
};

[[nodiscard]] Plan evaluate_dependency(
    const Candidate& candidate,
    const Environment& environment,
    const InstalledComponent& installed = {});

} // namespace automind::installer
