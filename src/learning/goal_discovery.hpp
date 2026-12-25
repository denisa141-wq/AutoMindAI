#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace automind::learning::apsds {

struct DiscoverySignal {
    std::string signal_id;
    std::string source_id;
    std::string independence_group;
    std::string domain;
    std::string subject_key;
    std::string summary;
    std::int64_t observed_at_unix_seconds{0};
    unsigned resource_units{1};
    int confidence{0};
};

struct DiscoveryPolicy {
    std::vector<std::string> allowed_sources;
    std::vector<std::string> allowed_domains;
    std::size_t minimum_independent_sources{2};
    std::size_t maximum_signals{256};
    std::int64_t maximum_age_seconds{900};
    std::int64_t maximum_future_skew_seconds{30};
    unsigned maximum_resource_units{10};
};

struct DiscoveredGoal {
    std::string domain;
    std::string subject_key;
    std::vector<DiscoverySignal> evidence;
    int confidence{0};
    unsigned resource_units{0};
};

struct DiscoveryReport {
    std::vector<DiscoveredGoal> candidates;
    std::size_t rejected_signals{0};
};

// Discovery is deliberately side-effect free. The verifier must independently
// authenticate each signal's provenance; this class never submits planner goals,
// starts jobs, invokes tools, or executes generated steps.
class GoalDiscoveryEngine final {
public:
    using EvidenceVerifier = std::function<bool(const DiscoverySignal&, std::string&)>;

    explicit GoalDiscoveryEngine(DiscoveryPolicy policy);
    [[nodiscard]] DiscoveryReport discover(
        const std::vector<DiscoverySignal>& signals,
        std::int64_t now_unix_seconds,
        const EvidenceVerifier& verifier) const;

private:
    DiscoveryPolicy policy_;
};

} // namespace automind::learning::apsds
