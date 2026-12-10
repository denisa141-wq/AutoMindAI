#include "runtime/hardware_upgrade_advisor.hpp"

#include <cassert>
#include <limits>
#include <vector>

using namespace automind::runtime;

int main() {
    ResourceTelemetry telemetry;
    telemetry.cpu_utilization_pct = 42.0;
    telemetry.gpu_utilization_pct = 96.0;
    telemetry.ram_used_pct = 68.0;
    telemetry.vram_used_pct = 94.0;
    telemetry.storage_busy_pct = 12.0;
    telemetry.sustained_pressure = true;

    const std::vector<UpgradeCandidate> candidates{
        {UpgradeKind::Gpu, "GPU upgrade", 35.0, 700.0, true, "PCIe and PSU verified"},
        {UpgradeKind::Ram, "RAM upgrade", 8.0, 100.0, true, "Capacity verified"},
        {UpgradeKind::Cpu, "CPU upgrade", 20.0, 400.0, true, "Socket and BIOS verified"},
        {UpgradeKind::Gpu, "Unverified GPU", 70.0, 500.0, false, "Compatibility unknown"},
        {UpgradeKind::Vram, "Unknown price", 25.0, 0.0, true, "No quote"}
    };

    const auto assessment = assess_hardware_upgrades(telemetry, candidates);
    assert(assessment.telemetry_sufficient);
    assert(assessment.primary_bottleneck == ResourceBottleneck::Gpu);
    assert(assessment.recommendations.size() == 3U);
    assert(assessment.recommendations.front().candidate.name == "GPU upgrade");
    assert(assessment.recommendations.front().relevance == 1.0);

    ResourceTelemetry unknown;
    const auto insufficient = assess_hardware_upgrades(unknown, candidates);
    assert(!insufficient.telemetry_sufficient);
    assert(insufficient.primary_bottleneck == ResourceBottleneck::Unknown);
    assert(insufficient.recommendations.empty());

    telemetry.sustained_pressure = true;
    telemetry.cpu_utilization_pct = 45.0;
    telemetry.gpu_utilization_pct = 52.0;
    telemetry.ram_used_pct = 60.0;
    telemetry.vram_used_pct = 55.0;
    const auto low_pressure = assess_hardware_upgrades(telemetry, candidates);
    assert(low_pressure.primary_bottleneck == ResourceBottleneck::Unknown);
    assert(low_pressure.recommendations.empty());

    telemetry.sustained_pressure = false;
    const auto transient = assess_hardware_upgrades(telemetry, candidates);
    assert(transient.primary_bottleneck == ResourceBottleneck::Unknown);
    assert(transient.recommendations.empty());


    // Invalid telemetry values must be treated as unknown, never as pressure.
    ResourceTelemetry invalid_metrics;
    invalid_metrics.cpu_utilization_pct = std::numeric_limits<double>::quiet_NaN();
    invalid_metrics.gpu_utilization_pct = 140.0;
    invalid_metrics.ram_used_pct = -5.0;
    invalid_metrics.vram_used_pct = 30.0;
    invalid_metrics.storage_busy_pct = std::numeric_limits<double>::infinity();
    invalid_metrics.sustained_pressure = true;
    const auto invalid_assessment =
        assess_hardware_upgrades(invalid_metrics, candidates);
    assert(!invalid_assessment.telemetry_sufficient);
    assert(invalid_assessment.primary_bottleneck == ResourceBottleneck::Unknown);
    assert(invalid_assessment.recommendations.empty());

    // Invalid candidate estimates must be filtered even with valid telemetry.
    const std::vector<UpgradeCandidate> invalid_candidates{
        {UpgradeKind::Gpu, "NaN gain", std::numeric_limits<double>::quiet_NaN(),
         500.0, true, "Invalid benchmark"},
        {UpgradeKind::Gpu, "Infinite cost", 20.0,
         std::numeric_limits<double>::infinity(), true, "Invalid quote"},
        {UpgradeKind::Gpu, "Negative gain", -5.0, 100.0, true, "Invalid estimate"}
    };
    telemetry.gpu_utilization_pct = 96.0;
    telemetry.ram_used_pct = 68.0;
    telemetry.sustained_pressure = true;
    const auto invalid_candidates_assessment =
        assess_hardware_upgrades(telemetry, invalid_candidates);
    assert(invalid_candidates_assessment.telemetry_sufficient);
    assert(invalid_candidates_assessment.recommendations.empty());

    return 0;
}
