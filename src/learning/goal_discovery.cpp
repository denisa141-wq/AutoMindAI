#include "learning/goal_discovery.hpp"

#include <algorithm>
#include <limits>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace automind::learning::apsds {
namespace {
bool valid_text(const std::string& value, std::size_t maximum) {
    return !value.empty() && value.size() <= maximum &&
        std::none_of(value.begin(), value.end(), [](unsigned char ch) {
            return ch < 0x20U || ch == 0x7fU;
        });
}

bool contains(const std::vector<std::string>& values, const std::string& value) {
    return std::find(values.begin(), values.end(), value) != values.end();
}

struct CandidateKey {
    std::string domain;
    std::string subject;
    bool operator==(const CandidateKey&) const = default;
};

struct CandidateKeyHash {
    std::size_t operator()(const CandidateKey& key) const noexcept {
        const auto first = std::hash<std::string>{}(key.domain);
        const auto second = std::hash<std::string>{}(key.subject);
        return first ^ (second + 0x9e3779b9U + (first << 6U) + (first >> 2U));
    }
};
} // namespace

GoalDiscoveryEngine::GoalDiscoveryEngine(DiscoveryPolicy policy)
    : policy_(std::move(policy)) {}

DiscoveryReport GoalDiscoveryEngine::discover(
    const std::vector<DiscoverySignal>& signals,
    std::int64_t now_unix_seconds,
    const EvidenceVerifier& verifier) const {
    DiscoveryReport report;
    if (!verifier || now_unix_seconds <= 0 || policy_.minimum_independent_sources < 2U ||
        policy_.maximum_signals == 0U || policy_.maximum_age_seconds <= 0 ||
        policy_.maximum_future_skew_seconds < 0 || policy_.maximum_resource_units == 0U ||
        signals.size() > policy_.maximum_signals) {
        report.rejected_signals = signals.size();
        return report;
    }

    struct Aggregate {
        DiscoveredGoal goal;
        std::unordered_set<std::string> sources;
        std::unordered_set<std::string> independence_groups;
        std::unordered_set<std::string> signal_ids;
        bool invalid{false};
    };
    std::unordered_map<CandidateKey, Aggregate, CandidateKeyHash> aggregates;
    std::unordered_set<std::string> globally_seen_signal_ids;

    for (const auto& signal : signals) {
        const bool timestamp_valid =
            signal.observed_at_unix_seconds > 0 &&
            signal.observed_at_unix_seconds <= now_unix_seconds +
                std::min(policy_.maximum_future_skew_seconds,
                         std::numeric_limits<std::int64_t>::max() - now_unix_seconds) &&
            now_unix_seconds - signal.observed_at_unix_seconds <= policy_.maximum_age_seconds;
        if (!valid_text(signal.signal_id, 128U) ||
            !valid_text(signal.source_id, 128U) ||
            !valid_text(signal.independence_group, 128U) ||
            !valid_text(signal.domain, 128U) ||
            !valid_text(signal.subject_key, 256U) ||
            !valid_text(signal.summary, 2048U) ||
            !timestamp_valid || signal.confidence < 0 || signal.confidence > 100 ||
            signal.resource_units == 0U ||
            signal.resource_units > policy_.maximum_resource_units ||
            !contains(policy_.allowed_sources, signal.source_id) ||
            !contains(policy_.allowed_domains, signal.domain)) {
            ++report.rejected_signals;
            continue;
        }

        if (!globally_seen_signal_ids.insert(signal.signal_id).second) {
            ++report.rejected_signals;
            continue;
        }
        std::string verification_error;
        bool verified = false;
        try {
            verified = verifier(signal, verification_error);
        } catch (...) {
            verified = false;
        }
        if (!verified) {
            ++report.rejected_signals;
            continue;
        }

        CandidateKey key{signal.domain, signal.subject_key};
        auto& aggregate = aggregates[key];
        if (aggregate.sources.contains(signal.source_id) ||
            aggregate.independence_groups.contains(signal.independence_group)) {
            ++report.rejected_signals;
            continue;
        }
        aggregate.sources.insert(signal.source_id);
        aggregate.independence_groups.insert(signal.independence_group);
        if (aggregate.goal.evidence.empty()) {
            aggregate.goal.domain = signal.domain;
            aggregate.goal.subject_key = signal.subject_key;
            aggregate.goal.resource_units = signal.resource_units;
        } else if (aggregate.goal.resource_units != signal.resource_units) {
            aggregate.invalid = true;
            ++report.rejected_signals;
            continue;
        }
        aggregate.goal.confidence = std::max(aggregate.goal.confidence, signal.confidence);
        aggregate.goal.evidence.push_back(signal);
    }

    report.candidates.reserve(aggregates.size());
    for (auto& entry : aggregates) {
        auto& aggregate = entry.second;
        if (!aggregate.invalid &&
            aggregate.sources.size() >= policy_.minimum_independent_sources) {
            report.candidates.push_back(std::move(aggregate.goal));
        }
    }
    std::sort(report.candidates.begin(), report.candidates.end(),
        [](const DiscoveredGoal& left, const DiscoveredGoal& right) {
            if (left.confidence != right.confidence) return left.confidence > right.confidence;
            if (left.domain != right.domain) return left.domain < right.domain;
            return left.subject_key < right.subject_key;
        });
    return report;
}

} // namespace automind::learning::apsds
