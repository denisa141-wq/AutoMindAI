#include "learning/goal_discovery.hpp"

#include <cassert>
#include <string>
#include <stdexcept>
#include <utility>
#include <vector>

using namespace automind::learning::apsds;

namespace {
DiscoverySignal signal(std::string id, std::string source, std::string group,
                       std::int64_t observed = 1000) {
    return {std::move(id), std::move(source), std::move(group),
            "internal-maintenance", "semantic-index-drift",
            "Local index differs from canonical knowledge records", observed, 2U, 80};
}
}

int main() {
    DiscoveryPolicy policy{{"local-a", "local-b", "local-c"},
                           {"internal-maintenance"}, 2U, 16U, 300, 10, 4U};
    GoalDiscoveryEngine engine(policy);
    const auto verifier = [](const DiscoverySignal& item, std::string& error) {
        error.clear();
        return item.summary.find("Local") == 0U;
    };

    auto report = engine.discover(
        {signal("s1", "local-a", "storage-a"),
         signal("s2", "local-b", "runtime-b")}, 1100, verifier);
    assert(report.candidates.size() == 1U);
    assert(report.candidates.front().evidence.size() == 2U);
    assert(report.candidates.front().resource_units == 2U);

    // One source, or two aliases in the same independence group, is not
    // sufficient evidence for autonomous goal discovery.
    report = engine.discover(
        {signal("s1", "local-a", "shared-origin"),
         signal("s2", "local-b", "shared-origin")}, 1100, verifier);
    assert(report.candidates.empty());

    // Stale, future-dated, untrusted, and out-of-policy signals are rejected.
    report = engine.discover(
        {signal("stale", "local-a", "a", 1),
         signal("future", "local-b", "b", 2000),
         signal("untrusted", "remote", "c", 1100)}, 1100, verifier);
    assert(report.candidates.empty());
    assert(report.rejected_signals == 3U);

    // Signal identifiers are globally unique: the same observation cannot be
    // replayed under another goal to manufacture independent evidence.
    report = engine.discover(
        {signal("replayed", "local-a", "origin-a"),
         signal("replayed", "local-b", "origin-b"),
         signal("fresh", "local-c", "origin-c")}, 1100, verifier);
    assert(report.candidates.empty());
    assert(report.rejected_signals == 1U);

    // A throwing provenance verifier fails closed rather than escaping discovery.
    report = engine.discover(
        {signal("throw-a", "local-a", "a"), signal("throw-b", "local-b", "b")},
        1100, [](const DiscoverySignal&, std::string&) -> bool {
            throw std::runtime_error("verifier failure");
        });
    assert(report.candidates.empty());
    assert(report.rejected_signals == 2U);

    // A verifier failure cannot contribute evidence.
    report = engine.discover(
        {signal("s1", "local-a", "a"),
         signal("s2", "local-b", "b")}, 1100,
        [](const DiscoverySignal&, std::string&) { return false; });
    assert(report.candidates.empty());
    assert(report.rejected_signals == 2U);

    // Bounded input and invalid configuration fail closed.
    auto oversized = std::vector<DiscoverySignal>(17U, signal("x", "local-a", "a"));
    report = engine.discover(oversized, 1100, verifier);
    assert(report.candidates.empty());
    assert(report.rejected_signals == oversized.size());

    policy.minimum_independent_sources = 1U;
    GoalDiscoveryEngine invalid_policy(policy);
    report = invalid_policy.discover({signal("s1", "local-a", "a")}, 1100, verifier);
    assert(report.candidates.empty());
    assert(report.rejected_signals == 1U);
    return 0;
}
