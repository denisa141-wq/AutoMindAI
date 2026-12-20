#include "learning/training_gateway.hpp"
#include <algorithm>
#include <cctype>
namespace automind::learning {
namespace {
void set_error(std::string* target, const char* message) { if (target != nullptr) *target = message; }
bool valid_opaque_id(std::string_view value) {
    if (value.empty() || value.size() > 96U || value == "." || value == "..") return false;
    return std::all_of(value.begin(), value.end(), [](unsigned char ch) {
        return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
               (ch >= '0' && ch <= '9') || ch == '-' || ch == '_' || ch == '.';
    });
}
bool valid_sha256(std::string_view value) {
    return value.size() == 64U && std::all_of(value.begin(), value.end(), [](unsigned char ch) { return std::isxdigit(ch) != 0; });
}
template <typename T> TrainingGatewayReply<T> disabled_reply() {
    return TrainingGatewayReply<T>::failure(TrainingGatewayError::Disabled, "Training Gateway is disabled; no network request was made.");
}
}
bool validate_synthetic_trajectory_descriptor(const SyntheticTrajectoryDescriptor& artifact, std::string* error) {
    if (!valid_opaque_id(artifact.artifact_id)) { set_error(error, "artifact_id must be an opaque identifier, not a path or URL"); return false; }
    if (!valid_sha256(artifact.sha256)) { set_error(error, "sha256 must contain exactly 64 hexadecimal characters"); return false; }
    if (artifact.schema_version != kTrainingTrajectorySchemaVersion) { set_error(error, "unsupported trajectory schema version"); return false; }
    if (artifact.record_count == 0U || artifact.record_count > kMaxTrainingTrajectoryRecords) { set_error(error, "record_count is outside the permitted range"); return false; }
    if (artifact.byte_size == 0U || artifact.byte_size > kMaxTrainingArtifactBytes) { set_error(error, "artifact byte_size is outside the permitted range"); return false; }
    if (artifact.classification != TrajectoryClassification::Synthetic) { set_error(error, "only synthetic trajectories are accepted by gateway v1"); return false; }
    if (error != nullptr) error->clear();
    return true;
}
bool validate_training_run_id(std::string_view run_id, std::string* error) {
    if (!valid_opaque_id(run_id)) { set_error(error, "run_id must be a non-empty opaque identifier"); return false; }
    if (error != nullptr) error->clear();
    return true;
}
TrainingGatewayReply<TrainingRunSnapshot> DisabledTrainingGateway::health() { return disabled_reply<TrainingRunSnapshot>(); }
TrainingGatewayReply<TrainingRunSnapshot> DisabledTrainingGateway::submit_synthetic_trajectory(const SyntheticTrajectoryDescriptor& artifact) {
    (void)artifact; return disabled_reply<TrainingRunSnapshot>();
}
TrainingGatewayReply<TrainingRunSnapshot> DisabledTrainingGateway::get_run_status(std::string_view run_id) {
    (void)run_id; return disabled_reply<TrainingRunSnapshot>();
}
TrainingGatewayReply<CandidateArtifactManifest> DisabledTrainingGateway::get_candidate_manifest(std::string_view run_id) {
    (void)run_id; return disabled_reply<CandidateArtifactManifest>();
}
TrainingGatewayReply<TrainingEvaluationReport> DisabledTrainingGateway::get_evaluation_report(std::string_view run_id) {
    (void)run_id; return disabled_reply<TrainingEvaluationReport>();
}
} // namespace automind::learning
