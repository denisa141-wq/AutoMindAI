#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
namespace automind::learning {
inline constexpr std::uint32_t kTrainingTrajectorySchemaVersion = 1U;
inline constexpr std::uint64_t kMaxTrainingArtifactBytes = 8U * 1024U * 1024U;
inline constexpr std::uint32_t kMaxTrainingTrajectoryRecords = 10'000U;
enum class TrainingGatewayError : std::uint8_t { None, Disabled, InvalidArgument, Unavailable, Unauthorized, ProtocolMismatch, NotFound, Internal };
template <typename T> struct TrainingGatewayReply final {
    std::optional<T> value;
    TrainingGatewayError error{TrainingGatewayError::None};
    std::string message;
    [[nodiscard]] bool ok() const noexcept { return value.has_value() && error == TrainingGatewayError::None; }
    [[nodiscard]] static TrainingGatewayReply success(T result) { return {std::move(result), TrainingGatewayError::None, {}}; }
    [[nodiscard]] static TrainingGatewayReply failure(TrainingGatewayError code, std::string reason) { return {std::nullopt, code, std::move(reason)}; }
};
enum class TrajectoryClassification : std::uint8_t { Synthetic, CreatorApproved, Unknown };
struct SyntheticTrajectoryDescriptor final {
    std::string artifact_id;
    std::string sha256;
    std::uint32_t schema_version{kTrainingTrajectorySchemaVersion};
    std::uint32_t record_count{0U};
    std::uint64_t byte_size{0U};
    TrajectoryClassification classification{TrajectoryClassification::Unknown};
};
enum class TrainingRunState : std::uint8_t { Queued, Running, Completed, Failed, Cancelled, Unknown };
struct TrainingRunSnapshot final { std::string run_id; TrainingRunState state{TrainingRunState::Unknown}; std::uint8_t progress_percent{0U}; std::string status_message; };
struct CandidateArtifactManifest final {
    std::string run_id; std::string artifact_id; std::string sha256;
    std::string model_family; std::string base_model_id; std::string format;
    std::uint64_t byte_size{0U}; std::uint32_t schema_version{0U};
};
struct TrainingMetric final { std::string name; double value{0.0}; };
struct TrainingEvaluationReport final {
    std::string run_id; std::string holdout_dataset_sha256;
    std::vector<TrainingMetric> metrics;
    bool holdout_passed{false}; bool safety_checks_passed{false}; bool regressions_detected{true};
};
class ITrainingGateway {
public:
    virtual ~ITrainingGateway() = default;
    [[nodiscard]] virtual TrainingGatewayReply<TrainingRunSnapshot> health() = 0;
    [[nodiscard]] virtual TrainingGatewayReply<TrainingRunSnapshot> submit_synthetic_trajectory(const SyntheticTrajectoryDescriptor& artifact) = 0;
    [[nodiscard]] virtual TrainingGatewayReply<TrainingRunSnapshot> get_run_status(std::string_view run_id) = 0;
    [[nodiscard]] virtual TrainingGatewayReply<CandidateArtifactManifest> get_candidate_manifest(std::string_view run_id) = 0;
    [[nodiscard]] virtual TrainingGatewayReply<TrainingEvaluationReport> get_evaluation_report(std::string_view run_id) = 0;
};
// Default adapter has no socket, HTTP client, credentials, or upload path.
class DisabledTrainingGateway final : public ITrainingGateway {
public:
    [[nodiscard]] TrainingGatewayReply<TrainingRunSnapshot> health() override;
    [[nodiscard]] TrainingGatewayReply<TrainingRunSnapshot> submit_synthetic_trajectory(const SyntheticTrajectoryDescriptor& artifact) override;
    [[nodiscard]] TrainingGatewayReply<TrainingRunSnapshot> get_run_status(std::string_view run_id) override;
    [[nodiscard]] TrainingGatewayReply<CandidateArtifactManifest> get_candidate_manifest(std::string_view run_id) override;
    [[nodiscard]] TrainingGatewayReply<TrainingEvaluationReport> get_evaluation_report(std::string_view run_id) override;
};
[[nodiscard]] bool validate_synthetic_trajectory_descriptor(const SyntheticTrajectoryDescriptor& artifact, std::string* error = nullptr);
[[nodiscard]] bool validate_training_run_id(std::string_view run_id, std::string* error = nullptr);
} // namespace automind::learning
