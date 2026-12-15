#include "runtime/hardware_sensor_worker.hpp"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <cassert>

using automind::runtime::HardwareSensorWorker;

static QByteArray makeSnapshot(const QString& timestamp, int schemaVersion = 1) {
    const QJsonObject sensor{
        {QStringLiteral("hardwareName"), QStringLiteral("Test GPU")},
        {QStringLiteral("hardwareType"), QStringLiteral("GpuNvidia")},
        {QStringLiteral("sensorName"), QStringLiteral("GPU Core")},
        {QStringLiteral("sensorType"), QStringLiteral("Load")},
        {QStringLiteral("identifier"), QStringLiteral("/gpu/0/load/0")},
        {QStringLiteral("value"), 87.5},
        {QStringLiteral("unit"), QStringLiteral("%")}
    };
    const QJsonObject snapshot{
        {QStringLiteral("schemaVersion"), schemaVersion},
        {QStringLiteral("timestampUtc"), timestamp},
        {QStringLiteral("status"), QStringLiteral("ok")},
        {QStringLiteral("sensors"), QJsonArray{sensor}},
        {QStringLiteral("errors"), QJsonArray{}}
    };
    return QJsonDocument(snapshot).toJson(QJsonDocument::Compact);
}

int main() {
    QJsonObject parsed;
    QString error;
    const QString now = QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);

    assert(HardwareSensorWorker::parseSnapshotLine(makeSnapshot(now), &parsed, &error));
    assert(parsed.value(QStringLiteral("sensors")).toArray().size() == 1);

    assert(!HardwareSensorWorker::parseSnapshotLine(
        makeSnapshot(now, 2), &parsed, &error));
    assert(!error.isEmpty());

    assert(!HardwareSensorWorker::parseSnapshotLine(
        QByteArrayLiteral("{not-json}"), &parsed, &error));

    const QString stale = QDateTime::currentDateTimeUtc()
        .addSecs(-120).toString(Qt::ISODateWithMs);
    assert(!HardwareSensorWorker::parseSnapshotLine(
        makeSnapshot(stale), &parsed, &error));

    const QString future = QDateTime::currentDateTimeUtc()
        .addSecs(120).toString(Qt::ISODateWithMs);
    assert(!HardwareSensorWorker::parseSnapshotLine(
        makeSnapshot(future), &parsed, &error));

    assert(!HardwareSensorWorker::parseSnapshotLine(
        QByteArray(1024 * 1024 + 1, 'x'), &parsed, &error));

    assert(!HardwareSensorWorker::parseSnapshotLine(now.toUtf8(), nullptr, &error));
    return 0;
}
