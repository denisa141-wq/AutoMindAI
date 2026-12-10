#pragma once

#include <string>
#include <vector>

namespace automind::runtime {

enum class ResourceBottleneck {
    Unknown,
    Cpu,
    Gpu,
    Ram,
    Vram,
    Storage
};

enum class UpgradeKind {
    Cpu,
    Gpu,
    Ram,
    Vram,
    Storage
};

// Percentages must be in [0, 100]. A negative value means unavailable.
struct ResourceTelemetry {
    double cpu_utilization_pct{-1.0};
    double gpu_utilization_pct{-1.0};
    double ram_used_pct{-1.0};
    double vram_used_pct{-1.0};
    double storage_busy_pct{-1.0};
    // Raw hardware-sensor telemetry. Negative values mean unavailable.
    double cpu_temperature_c{-1.0};
    double gpu_temperature_c{-1.0};
    double storage_temperature_c{-1.0};
    // Vendor-reported remaining-life/health percentage; never inferred from capacity.
    double storage_health_pct{-1.0};
    bool sustained_pressure{false};
};

struct UpgradeCandidate {
    UpgradeKind kind{UpgradeKind::Gpu};
    std::string name;
    double estimated_performance_gain_pct{0.0};
    double estimated_cost{0.0};
    bool compatibility_verified{false};
    std::string compatibility_notes;
};

struct UpgradeRecommendation {
    UpgradeCandidate candidate;
    double value_per_cost{0.0};
    double relevance{0.0};
};

struct HardwareUpgradeAssessment {
    ResourceBottleneck primary_bottleneck{ResourceBottleneck::Unknown};
    std::vector<UpgradeRecommendation> recommendations;
    bool telemetry_sufficient{false};
    std::string explanation;
};

// Ranks only supplied, compatibility-verified candidates. It does not invent
// market prices, compatibility, benchmark results or expected gains.
[[nodiscard]] HardwareUpgradeAssessment assess_hardware_upgrades(
    const ResourceTelemetry& telemetry,
    const std::vector<UpgradeCandidate>& candidates);

} // namespace automind::runtime
