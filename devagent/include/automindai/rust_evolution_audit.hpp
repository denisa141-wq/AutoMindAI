#pragma once

#include "automindai/task_handler_registry.hpp"

#include <filesystem>
#include <optional>
#include <string>

namespace automindai::rust_evolution {

struct AuditResult {
    std::string snapshot_id;
    std::string markdown;
};

// Deterministic FNV-1a fingerprint is for snapshot freshness only, not trust.
[[nodiscard]] std::optional<AuditResult> inspect_workspace(
    const std::filesystem::path& workspace,
    const RuntimeService::CancellationProbe& cancelled,
    const RuntimeService::PauseCheckpoint& pause_checkpoint,
    std::string& error);

[[nodiscard]] bool write_audit_report(
    const std::filesystem::path& report_directory,
    const AuditResult& report,
    std::string& error);

// Read-only handler: no process execution and no source-tree mutation.
[[nodiscard]] TaskHandlerRegistry::Handler make_audit_handler(
    std::filesystem::path workspace,
    std::filesystem::path report_directory);

} // namespace automindai::rust_evolution
