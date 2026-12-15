#include "runtime/hardware_telemetry_aggregator.hpp"

#include <QJsonArray>
#include <QJsonValue>

#include <algorithm>
#include <cmath>

namespace automind::runtime {
namespace {
constexpr std::size_t kHistoryLength = 10;
constexpr std::size_t kMinimumValidSamples = 8;
constexpr double kPressureThresholdPct = 85.0;
constexpr int kMaximumSnapshotAgeMs = 30'000;
constexpr int kMaximumFutureSkewMs = 30'000;

bool validPercent(double value) {
    return std::isfinite(value) && value >= 0.0 && value <= 100.0;
}

void keepMaximum(std::optional<double>& target, double value) {
    if (!validPercent(value))
        return;
    if (!target.has_value() || value > *target)
        target = value;
}

std::optional<double> findLoad(
    const QJsonArray& sensors,
    const QString& requiredHardware,
    const QString& requiredName,
    bool gpuFamily = false) {
    std::optional<double> result;
    for (const QJsonValue& value : sensors) {
        if (!value.isObject())
            continue;
        const QJsonObject sensor = value.toObject();
        if (sensor.value(QStringLiteral("sensorType")).toString() != QStringLiteral("Load") ||
            sensor.value(QStringLiteral("sensorName")).toString() != requiredName)
            continue;

        const QString hardwareType = sensor.value(QStringLiteral("hardwareType")).toString();
        if (gpuFamily) {
            if (!hardwareType.startsWith(QStringLiteral("Gpu"), Qt::CaseInsensitive))
                continue;
        } else if (hardwareType.compare(requiredHardware, Qt::CaseInsensitive) != 0) {
            continue;
        }

        keepMaximum(result, sensor.value(QStringLiteral("value")).toDouble(-1.0));
    }
    return result;
}


std::optional<double> findTemperature(const QJsonArray& sensors, const QString& hardwareType,
                                      bool gpuFamily = false) {
    std::optional<double> result;
    for (const QJsonValue& value : sensors) {
        if (!value.isObject()) continue;
        const QJsonObject sensor = value.toObject();
        if (sensor.value(QStringLiteral("sensorType")).toString() != QStringLiteral("Temperature")) continue;
        const QString actual = sensor.value(QStringLiteral("hardwareType")).toString();
        if (gpuFamily) {
            if (!actual.startsWith(QStringLiteral("Gpu"), Qt::CaseInsensitive)) continue;
        } else if (actual.compare(hardwareType, Qt::CaseInsensitive) != 0) continue;
        const double reading = sensor.value(QStringLiteral("value")).toDouble(-1.0);
        if (!std::isfinite(reading) || reading < -20.0 || reading > 200.0) continue;
        if (!result || reading > *result) result = reading;
    }
    return result;
}

std::optional<double> findStorageHealth(const QJsonArray& sensors) {
    std::optional<double> result;
    for (const QJsonValue& value : sensors) {
        if (!value.isObject()) continue;
        const QJsonObject sensor = value.toObject();
        if (sensor.value(QStringLiteral("hardwareType")).toString().compare(
                QStringLiteral("Storage"), Qt::CaseInsensitive) != 0 ||
            sensor.value(QStringLiteral("sensorType")).toString() != QStringLiteral("Level")) continue;
        const QString name = sensor.value(QStringLiteral("sensorName")).toString();
        double reading = sensor.value(QStringLiteral("value")).toDouble(-1.0);
        if (name.compare(QStringLiteral("Percentage Used"), Qt::CaseInsensitive) == 0)
            reading = 100.0 - reading;
        else if (name.compare(QStringLiteral("Remaining Life"), Qt::CaseInsensitive) != 0 &&
                 name.compare(QStringLiteral("Health"), Qt::CaseInsensitive) != 0) continue;
        if (!validPercent(reading)) continue;
        if (!result || reading < *result) result = reading;
    }
    return result;
}

std::optional<double> findStorageActivity(const QJsonArray& sensors) {
    std::optional<double> result;
    for (const QJsonValue& value : sensors) {
        if (!value.isObject()) continue;
        const QJsonObject sensor = value.toObject();
        if (sensor.value(QStringLiteral("hardwareType")).toString().compare(
                QStringLiteral("Storage"), Qt::CaseInsensitive) != 0 ||
            sensor.value(QStringLiteral("sensorType")).toString() != QStringLiteral("Load")) continue;
        const QString name = sensor.value(QStringLiteral("sensorName")).toString();
        if (name.compare(QStringLiteral("Total Activity"), Qt::CaseInsensitive) != 0 &&
            name.compare(QStringLiteral("Activity"), Qt::CaseInsensitive) != 0 &&
            name.compare(QStringLiteral("Disk Activity"), Qt::CaseInsensitive) != 0) continue;
        const double reading = sensor.value(QStringLiteral("value")).toDouble(-1.0);
        if (!validPercent(reading)) continue;
        if (!result || reading > *result) result = reading;
    }
    return result;
}

template <typename History>
bool sustained(const History& history, std::size_t metricIndex) {
    std::size_t valid = 0;
    std::size_t pressured = 0;
    for (const auto& sample : history) {
        if (!sample[metricIndex].has_value())
            continue;
        ++valid;
        if (*sample[metricIndex] >= kPressureThresholdPct)
            ++pressured;
    }
    return valid >= kMinimumValidSamples && pressured >= kMinimumValidSamples;
}
} // namespace

ResourceTelemetry HardwareTelemetryAggregator::ingest(const QJsonObject& snapshot) {
    ResourceTelemetry telemetry;
    const QDateTime timestamp = QDateTime::fromString(
        snapshot.value(QStringLiteral("timestampUtc")).toString(), Qt::ISODateWithMs);
    if (!timestamp.isValid() || timestamp.timeSpec() == Qt::LocalTime)
        return telemetry;

    const qint64 ageMs = timestamp.msecsTo(QDateTime::currentDateTimeUtc());
    if (ageMs < -kMaximumFutureSkewMs ||
        (!lastTimestamp_.isNull() && timestamp <= lastTimestamp_)) {
        return telemetry;
    }
    if (ageMs > kMaximumSnapshotAgeMs) {
        reset();
        return telemetry;
    }
    if (!lastTimestamp_.isNull() &&
        lastTimestamp_.msecsTo(timestamp) > 3'000) {
        // A long sampling gap breaks the continuous-pressure window.
        history_.clear();
    }

    const QJsonArray sensors = snapshot.value(QStringLiteral("sensors")).toArray();
    const auto cpu = findLoad(sensors, QStringLiteral("Cpu"), QStringLiteral("CPU Total"));
    const auto gpu = findLoad(sensors, {}, QStringLiteral("GPU Core"), true);
    const auto ram = findLoad(sensors, QStringLiteral("Memory"), QStringLiteral("Memory"));
    const auto vram = findLoad(sensors, {}, QStringLiteral("GPU Memory"), true);

    telemetry.cpu_utilization_pct = cpu.value_or(-1.0);
    telemetry.gpu_utilization_pct = gpu.value_or(-1.0);
    telemetry.ram_used_pct = ram.value_or(-1.0);
    telemetry.vram_used_pct = vram.value_or(-1.0);
    telemetry.cpu_temperature_c = findTemperature(sensors, QStringLiteral("Cpu")).value_or(-1.0);
    telemetry.gpu_temperature_c = findTemperature(sensors, {}, true).value_or(-1.0);
    telemetry.storage_temperature_c = findTemperature(sensors, QStringLiteral("Storage")).value_or(-1.0);
    telemetry.storage_health_pct = findStorageHealth(sensors).value_or(-1.0);
    telemetry.storage_busy_pct = findStorageActivity(sensors).value_or(-1.0);

    Sample sample{
        cpu,
        gpu,
        ram,
        vram
    };
    history_.push_back(sample);
    if (history_.size() > kHistoryLength)
        history_.pop_front();

    telemetry.sustained_pressure =
        sustained(history_, 0) || sustained(history_, 1) ||
        sustained(history_, 2) || sustained(history_, 3);
    lastTimestamp_ = timestamp;
    return telemetry;
}

void HardwareTelemetryAggregator::reset() noexcept {
    history_.clear();
    lastTimestamp_ = {};
}

} // namespace automind::runtime
