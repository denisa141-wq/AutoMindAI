#include "ai/conflict_detection.hpp"

#include <cassert>
#include <filesystem>
#include <iostream>

#include "test_temp_directory.hpp"
using namespace automind::ai;

int main() {
    ConflictDetector detector;
    std::vector<FactClaim> claims{
        {"r1", "Engine", "fuel", "diesel", false, 0.95},
        {"r2", " engine ", "FUEL", "petrol", false, 0.90},
        {"r3", "Engine", "starts", "cold", false, 0.99},
        {"r4", "Engine", "starts", "cold", true, 0.80},
        {"r5", "Engine", "fuel", "gasoline", false, 0.20},
        {"r6", "Engine", "fuel", "diesel", false, 0.99}
    };
    auto conflicts = detector.detect(claims);
    assert(conflicts.size() == 3);
    assert(conflicts[0].kind == ConflictKind::DifferentValues);
    assert(conflicts[0].confidence == 0.90);
    assert(conflicts[1].kind == ConflictKind::DifferentValues);
    assert(conflicts[2].kind == ConflictKind::OppositePolarity);

    ConflictScanOptions strict;
    strict.minimum_claim_confidence = 0.85;
    auto filtered = detector.detect(claims, strict);
    assert(filtered.size() == 2);

    ConflictScanOptions none;
    none.max_conflicts = 0;
    assert(detector.detect(claims, none).empty());

    auto invalid = claims;
    invalid.push_back({"bad", "", "fuel", "diesel", false, 1.0});
    assert(detector.detect(invalid).size() == 3);

    const auto path = automindai::test_support::unique_temp_path("automindai_021_store.bin");
    std::error_code ec;
    std::filesystem::remove(path, ec);
    LocalKnowledgeStore store(path);
    assert(store.upsert({"r1", RecordKind::Knowledge, "one", "first", {}, "", ""}).success);
    const auto in_store = detector.detect_for_store(store, claims);
    assert(in_store.empty()); // only r1 is stored; no valid pair remains
    std::filesystem::remove(path, ec);

    std::cout << "All conflict detection tests passed\n";
}
