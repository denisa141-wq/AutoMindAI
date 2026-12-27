#pragma once

#include "automindai/rust_evolution_audit.hpp"

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>

namespace automindai::rust_evolution {

struct QaVerificationResult {
    std::string snapshot_id;
    std::size_t report_bytes{0};
    std::size_t verified_sections{0};
};

// Independently validates the persisted audit artifact's structure and exact
// bytes against the in-memory producer result. This is artifact QA only:
// FNV-1a remains a freshness marker, not a cryptographic trust mechanism.
[[nodiscard]] std::optional<QaVerificationResult> verify_audit_artifact(
    const std::filesystem::path& report_directory,
    const AuditResult& expected,
    const RuntimeService::CancellationProbe& cancelled,
    const RuntimeService::PauseCheckpoint& pause_checkpoint,
    std::string& error);

} // namespace automindai::rust_evolution
