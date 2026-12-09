#include "runtime/hardware_upgrade_advisor.hpp"

#include <algorithm>
#include <cmath>

namespace automind::runtime {
namespace {

bool valid_pct(double value) {
    return std::isfinite(value) && value >= 0.0 && value <= 100.0;
}

double value_or_zero(double value) {
    return valid_pct(value) ? value : 0.0;
}

double relevance_for(UpgradeKind kind, ResourceBottleneck bottleneck) {
    if (bottleneck == ResourceBottleneck::Unknown) {
        return 0.25;
    }
    switch (bottleneck) {
    case ResourceBottleneck::Cpu:
        return kind == UpgradeKind::Cpu ? 1.0 : 0.15;
    case ResourceBottleneck::Gpu:
        return kind == UpgradeKind::Gpu ? 1.0 : 0.15;
    case ResourceBottleneck::Ram:
        return kind == UpgradeKind::Ram ? 1.0 : 0.15;
    case ResourceBottleneck::Vram:
        return (kind == UpgradeKind::Gpu || kind == UpgradeKind::Vram) ? 1.0 : 0.1;
    case ResourceBottleneck::Storage:
        return kind == UpgradeKind::Storage ? 1.0 : 0.1;
    case ResourceBottleneck::Unknown:
        break;
    }
    return 0.0;
}

} // namespace

HardwareUpgradeAssessment assess_hardware_upgrades(
    const ResourceTelemetry& telemetry,
    const std::vector<UpgradeCandidate>& candidates) {
    HardwareUpgradeAssessment result;

    const bool cpu_known = valid_pct(telemetry.cpu_utilization_pct);
    const bool gpu_known = valid_pct(telemetry.gpu_utilization_pct);
    const bool ram_known = valid_pct(telemetry.ram_used_pct);
    const bool vram_known = valid_pct(telemetry.vram_used_pct);
    const bool storage_known = valid_pct(telemetry.storage_busy_pct);
    const unsigned known_count = static_cast<unsigned>(cpu_known) +
        static_cast<unsigned>(gpu_known) + static_cast<unsigned>(ram_known) +
        static_cast<unsigned>(vram_known) + static_cast<unsigned>(storage_known);
    result.telemetry_sufficient = known_count >= 2U;

    if (!result.telemetry_sufficient) {
        result.explanation = "Недостаточно данных мониторинга для достоверного определения узкого места.";
        return result;
    }
    if (!telemetry.sustained_pressure) {
        result.explanation = "Устойчивая нагрузка не подтверждена; обновление оборудования не рекомендуется по текущим данным.";
        return result;
    }
    {
        double highest = 0.0;
        const auto consider = [&highest, &result](bool known, double value,
                                                   ResourceBottleneck bottleneck) {
            if (known && value > highest) {
                highest = value;
                result.primary_bottleneck = bottleneck;
            }
        };
        consider(cpu_known, value_or_zero(telemetry.cpu_utilization_pct), ResourceBottleneck::Cpu);
        consider(gpu_known, value_or_zero(telemetry.gpu_utilization_pct), ResourceBottleneck::Gpu);
        consider(ram_known, value_or_zero(telemetry.ram_used_pct), ResourceBottleneck::Ram);
        consider(vram_known, value_or_zero(telemetry.vram_used_pct), ResourceBottleneck::Vram);
        consider(storage_known, value_or_zero(telemetry.storage_busy_pct), ResourceBottleneck::Storage);
        if (highest < 85.0) {
            result.primary_bottleneck = ResourceBottleneck::Unknown;
            result.explanation = "Устойчивое критическое ограничение не подтверждено измерениями.";
        } else {
            result.explanation = "Обнаружена устойчивая нагрузка; рекомендации ранжируются по измеренному ограничению.";
        }
    } else {
        result.explanation = "Собраны данные, но устойчивая нагрузка не подтверждена; вывод об узком месте предварительный.";
    }

    for (const auto& candidate : candidates) {
        if (!candidate.compatibility_verified ||
            !std::isfinite(candidate.estimated_performance_gain_pct) ||
            candidate.estimated_performance_gain_pct <= 0.0 ||
            !std::isfinite(candidate.estimated_cost) ||
            candidate.estimated_cost <= 0.0) {
            continue;
        }
        const double relevance = relevance_for(candidate.kind, result.primary_bottleneck);
        const double score = (candidate.estimated_performance_gain_pct * relevance) /
                             candidate.estimated_cost;
        result.recommendations.push_back({candidate, score, relevance});
    }

    std::sort(result.recommendations.begin(), result.recommendations.end(),
        [](const UpgradeRecommendation& left, const UpgradeRecommendation& right) {
            return left.value_per_cost > right.value_per_cost;
        });

    return result;
}

} // namespace automind::runtime
