#pragma once

#include "runtime/hardware_upgrade_advisor.hpp"

#include <QDateTime>
#include <QJsonObject>

#include <array>
#include <deque>
#include <optional>

namespace automind::runtime {

// Converts documented LibreHardwareMonitor sensor identities into the small,
// stable set of percentages consumed by HardwareUpgradeAdvisor. Unknown sensor
// labels are ignored rather than guessed.
class HardwareTelemetryAggregator final {
public:
    [[nodiscard]] ResourceTelemetry ingest(const QJsonObject& snapshot);
    void reset() noexcept;

private:
    using Sample = std::array<std::optional<double>, 4>;

    std::deque<Sample> history_;
    QDateTime lastTimestamp_;
};

} // namespace automind::runtime
