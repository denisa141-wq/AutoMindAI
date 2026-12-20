#include "learning/training_gateway.hpp"
#include <cassert>
#include <string>
using namespace automind::learning;
namespace {
SyntheticTrajectoryDescriptor valid_artifact() {
    return {"synthetic-dataset-v1-0001",
        "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef",
        kTrainingTrajectorySchemaVersion, 5U, 4096U, TrajectoryClassification::Synthetic};
}
}
int main() {
    std::string error;
    auto artifact = valid_artifact();
    assert(validate_synthetic_trajectory_descriptor(artifact, &error));
    assert(error.empty());
    auto invalid = artifact;
    invalid.classification = TrajectoryClassification::CreatorApproved;
    assert(!validate_synthetic_trajectory_descriptor(invalid, &error));
    assert(error.find("only synthetic") != std::string::npos);
    invalid = artifact; invalid.artifact_id = "../secrets.jsonl";
    assert(!validate_synthetic_trajectory_descriptor(invalid, &error));
    invalid = artifact; invalid.sha256 = "not-a-hash";
    assert(!validate_synthetic_trajectory_descriptor(invalid, &error));
    invalid = artifact; invalid.record_count = 0U;
    assert(!validate_synthetic_trajectory_descriptor(invalid, &error));
    invalid = artifact; invalid.record_count = kMaxTrainingTrajectoryRecords + 1U;
    assert(!validate_synthetic_trajectory_descriptor(invalid, &error));
    invalid = artifact; invalid.byte_size = kMaxTrainingArtifactBytes + 1U;
    assert(!validate_synthetic_trajectory_descriptor(invalid, &error));
    invalid = artifact; invalid.schema_version = kTrainingTrajectorySchemaVersion + 1U;
    assert(!validate_synthetic_trajectory_descriptor(invalid, &error));
    assert(validate_training_run_id("run-2026-0001", &error));
    assert(!validate_training_run_id("", &error));
    assert(!validate_training_run_id("https://example.invalid/run", &error));
    assert(!validate_training_run_id("../run", &error));
    DisabledTrainingGateway gateway;
    const auto health = gateway.health();
    assert(!health.ok() && health.error == TrainingGatewayError::Disabled);
    assert(!gateway.submit_synthetic_trajectory(artifact).ok());
    assert(!gateway.get_run_status("run-1").ok());
    assert(!gateway.get_candidate_manifest("run-1").ok());
    assert(!gateway.get_evaluation_report("run-1").ok());
    return 0;
}
