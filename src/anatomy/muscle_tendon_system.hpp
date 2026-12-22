#pragma once

#include <string>
#include <unordered_map>

namespace automind::anatomy {

struct MuscleDefinition final {
    std::string id;
    double maximumForceN{};
};

struct TendonDefinition final {
    std::string id;
    double stiffnessNPerCm{};
    double referenceLengthCm{};
    double maximumStrain{};
};

struct SoftTissueDefinition final {
    std::string id;
    double stiffnessNPerCm{};
    double maximumDisplacementCm{};
};

struct MuscleTendonAttachment final {
    std::string id;
    std::string muscleId;
    std::string tendonId;
    std::string softTissueId;
};

struct MuscleTendonState final {
    double activation{};
};

struct MuscleTendonResult final {
    double muscleForceN{};
    double tendonElongationCm{};
    double tendonStrain{};
    double softTissueDisplacementCm{};
};

// Deterministic engineering prototype; parameters require calibration against real anatomy.
// Instances are not thread-safe: configure them before sharing read-only evaluation.
class MuscleTendonSystem final {
public:
    [[nodiscard]] bool addMuscle(const MuscleDefinition& definition, std::string& error);
    [[nodiscard]] bool addTendon(const TendonDefinition& definition, std::string& error);
    [[nodiscard]] bool addSoftTissue(const SoftTissueDefinition& definition, std::string& error);
    [[nodiscard]] bool addAttachment(const MuscleTendonAttachment& attachment, std::string& error);
    [[nodiscard]] bool evaluate(
        const std::string& attachmentId,
        const MuscleTendonState& state,
        MuscleTendonResult& result,
        std::string& error) const;

private:
    std::unordered_map<std::string, MuscleDefinition> muscles_;
    std::unordered_map<std::string, TendonDefinition> tendons_;
    std::unordered_map<std::string, SoftTissueDefinition> softTissues_;
    std::unordered_map<std::string, MuscleTendonAttachment> attachments_;
};

} // namespace automind::anatomy
