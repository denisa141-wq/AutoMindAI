#include "anatomy/muscle_tendon_system.hpp"

#include <cmath>

namespace automind::anatomy {
namespace {

[[nodiscard]] bool validId(const std::string& id) {
    return !id.empty() && id.find_first_not_of(" \t\r\n") != std::string::npos;
}

[[nodiscard]] bool finitePositive(double value) {
    return std::isfinite(value) && value > 0.0;
}

[[nodiscard]] bool fail(std::string& error, const char* message) {
    error = message;
    return false;
}

} // namespace

bool MuscleTendonSystem::addMuscle(
    const MuscleTendonForceProfile& definition, std::string& error) {
    error.clear();
    if (!validId(definition.id) || !finitePositive(definition.maximumForceN))
        return fail(error, "Muscle id and maximum force must be valid and positive");
    if (muscles_.contains(definition.id)) return fail(error, "Duplicate muscle id");
    muscles_.emplace(definition.id, definition);
    return true;
}

bool MuscleTendonSystem::addTendon(const TendonDefinition& definition, std::string& error) {
    error.clear();
    if (!validId(definition.id) || !finitePositive(definition.stiffnessNPerCm) ||
        !finitePositive(definition.referenceLengthCm) || !std::isfinite(definition.maximumStrain) ||
        definition.maximumStrain <= 0.0 || definition.maximumStrain > 1.0)
        return fail(error, "Tendon parameters are outside supported finite ranges");
    if (tendons_.contains(definition.id)) return fail(error, "Duplicate tendon id");
    tendons_.emplace(definition.id, definition);
    return true;
}

bool MuscleTendonSystem::addSoftTissue(
    const SoftTissueDefinition& definition, std::string& error) {
    error.clear();
    if (!validId(definition.id) || !finitePositive(definition.stiffnessNPerCm) ||
        !std::isfinite(definition.maximumDisplacementCm) || definition.maximumDisplacementCm < 0.0)
        return fail(error, "Soft-tissue parameters are invalid");
    if (softTissues_.contains(definition.id)) return fail(error, "Duplicate soft-tissue id");
    softTissues_.emplace(definition.id, definition);
    return true;
}

bool MuscleTendonSystem::addAttachment(
    const MuscleTendonAttachment& attachment, std::string& error) {
    error.clear();
    if (!validId(attachment.id) || !validId(attachment.muscleId) ||
        !validId(attachment.tendonId) || !validId(attachment.softTissueId))
        return fail(error, "Attachment identifiers must not be empty");
    if (attachments_.contains(attachment.id)) return fail(error, "Duplicate attachment id");
    if (!muscles_.contains(attachment.muscleId) || !tendons_.contains(attachment.tendonId) ||
        !softTissues_.contains(attachment.softTissueId))
        return fail(error, "Attachment references an unknown muscle, tendon, or soft tissue");
    attachments_.emplace(attachment.id, attachment);
    return true;
}

bool MuscleTendonSystem::evaluate(
    const std::string& attachmentId,
    const MuscleTendonState& state,
    MuscleTendonResult& result,
    std::string& error) const {
    result = {};
    error.clear();
    if (!std::isfinite(state.activation) || state.activation < 0.0 || state.activation > 1.0)
        return fail(error, "Activation must be finite and normalized to [0, 1]");
    const auto link = attachments_.find(attachmentId);
    if (link == attachments_.end()) return fail(error, "Unknown attachment id");

    const auto& muscle = muscles_.at(link->second.muscleId);
    const auto& tendon = tendons_.at(link->second.tendonId);
    const auto& tissue = softTissues_.at(link->second.softTissueId);
    const double force = muscle.maximumForceN * state.activation;
    const double elongation = force / tendon.stiffnessNPerCm;
    const double strain = elongation / tendon.referenceLengthCm;
    const double displacement = force / tissue.stiffnessNPerCm;
    if (!std::isfinite(force) || !std::isfinite(elongation) || !std::isfinite(strain) ||
        !std::isfinite(displacement))
        return fail(error, "Evaluation produced a non-finite result");
    if (strain > tendon.maximumStrain)
        return fail(error, "Requested activation exceeds the tendon strain limit");

    result.muscleForceN = force;
    result.tendonElongationCm = elongation;
    result.tendonStrain = strain;
    result.softTissueDisplacementCm = displacement < tissue.maximumDisplacementCm
        ? displacement : tissue.maximumDisplacementCm;
    return true;
}

bool MuscleTendonSystem::evaluateForMuscle(
    const std::string& attachmentId,
    const MuscleDefinition& muscle,
    MuscleTendonResult& result,
    std::string& error) const {
    result = {};
    error.clear();
    if (!validId(muscle.id))
        return fail(error, "Existing MuscleSystem muscle id is invalid");
    const auto link = attachments_.find(attachmentId);
    if (link == attachments_.end())
        return fail(error, "Unknown attachment id");
    if (link->second.muscleId != muscle.id)
        return fail(error, "Muscle id does not match the requested M10 attachment");
    return evaluate(attachmentId, {muscle.activation}, result, error);
}

} // namespace automind::anatomy
