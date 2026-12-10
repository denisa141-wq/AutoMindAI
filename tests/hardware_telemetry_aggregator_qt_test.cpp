#include "runtime/hardware_telemetry_aggregator.hpp"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonObject>

#include <cassert>

using namespace automind::runtime;

static QJsonObject sensor(
    const QString& hardwareType,
    const QString& sensorName,
    double value,
    const QString& sensorType = QStringLiteral("Load")) {
    return {
        {QStringLiteral("hardwareType"), hardwareType},
        {QStringLiteral("sensorName"), sensorName},
        {QStringLiteral("sensorType"), sensorType},
        {QStringLiteral("value"), value}
    };
}

static QJsonObject snapshot(const QDateTime& timestamp, double cpu, double gpu,
                            double ram, double vram) {
    return {
        {QStringLiteral("schemaVersion"), 1},
        {QStringLiteral("timestampUtc"), timestamp.toString(Qt::ISODateWithMs)},
        {QStringLiteral("status"), QStringLiteral("ok")},
        {QStringLiteral("sensors"), QJsonArray{
            sensor(QStringLiteral("Cpu"), QStringLiteral("CPU Total"), cpu),
            sensor(QStringLiteral("GpuNvidia"), QStringLiteral("GPU Core"), gpu),
            sensor(QStringLiteral("Memory"), QStringLiteral("Memory"), ram),
            sensor(QStringLiteral("GpuNvidia"), QStringLiteral("GPU Memory"), vram),
            sensor(QStringLiteral("Cpu"), QStringLiteral("CPU Package"), 72.0, QStringLiteral("Temperature")),
            sensor(QStringLiteral("GpuNvidia"), QStringLiteral("GPU Hot Spot"), 81.0, QStringLiteral("Temperature")),
            sensor(QStringLiteral("Storage"), QStringLiteral("Drive Temperature"), 44.0, QStringLiteral("Temperature")),
            sensor(QStringLiteral("Storage"), QStringLiteral("Remaining Life"), 93.0, QStringLiteral("Level")),
            sensor(QStringLiteral("Storage"), QStringLiteral("Total Activity"), 67.5)
        }}
    };
}

int main() {
    HardwareTelemetryAggregator aggregator;
    auto now = QDateTime::currentDateTimeUtc();

    ResourceTelemetry telemetry;
    for (int i = 0; i < 10; ++i) {
        telemetry = aggregator.ingest(snapshot(
            now.addSecs(i), 92.0, 40.0, 55.0, 20.0));
    }

    assert(telemetry.cpu_utilization_pct == 92.0);
    assert(telemetry.gpu_utilization_pct == 40.0);
    assert(telemetry.ram_used_pct == 55.0);
    assert(telemetry.vram_used_pct == 20.0);
    assert(telemetry.cpu_temperature_c == 72.0);
    assert(telemetry.gpu_temperature_c == 81.0);
    assert(telemetry.storage_temperature_c == 44.0);
    assert(telemetry.storage_health_pct == 93.0);
    assert(telemetry.storage_busy_pct == 67.5);
    assert(telemetry.sustained_pressure);
    const auto assessment = assess_hardware_upgrades(telemetry, {});
    assert(assessment.telemetry_sufficient);
    assert(assessment.primary_bottleneck == ResourceBottleneck::Cpu);

    aggregator.reset();
    telemetry = aggregator.ingest(snapshot(now, 99.0, 30.0, 20.0, 10.0));
    assert(!telemetry.sustained_pressure);

    // Repeated or out-of-order snapshots are ignored and cannot inflate history.
    telemetry = aggregator.ingest(snapshot(now, 99.0, 30.0, 20.0, 10.0));
    assert(telemetry.cpu_utilization_pct == -1.0);
    assert(!telemetry.sustained_pressure);

    aggregator.reset();
    for (int i = 0; i < 10; ++i) {
        telemetry = aggregator.ingest(snapshot(
            now.addSecs(i), i < 7 ? 98.0 : 20.0, 20.0, 20.0, 20.0));
    }
    assert(!telemetry.sustained_pressure);

    // A long gap breaks the continuous window even if previous samples were high.
    aggregator.reset();
    for (int i = 0; i < 9; ++i) {
        telemetry = aggregator.ingest(snapshot(
            now.addSecs(i), 96.0, 20.0, 20.0, 20.0));
    }
    telemetry = aggregator.ingest(snapshot(
        now.addSecs(20), 96.0, 20.0, 20.0, 20.0));
    assert(!telemetry.sustained_pressure);

    return 0;
}
