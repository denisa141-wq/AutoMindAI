#pragma once

#include "automindai/rust_evolution_audit.hpp"

#include <filesystem>
#include <string>

namespace automindai::rust_evolution {

// Re-enumerates the workspace through a separate QA code path. This verifies
// snapshot freshness/completeness against the producer's bounded fingerprint;
// FNV-1a is not a cryptographic signature or an authorization mechanism.
[[nodiscard]] bool verify_workspace_snapshot(
    const std::filesystem::path& workspace,
    const std::string& expected_snapshot_id,
    const RuntimeService::CancellationProbe& cancelled,
    const RuntimeService::PauseCheckpoint& pause_checkpoint,
    std::string& error);

} // namespace automindai::rust_evolution
