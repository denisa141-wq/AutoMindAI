#pragma once

#include "anatomy/muscle_system.hpp"

#include <string>
#include <unordered_map>

namespace automind::anatomy {

struct MuscleTendonForceProfile final {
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

// Deterministic engineering prototype; parameters require anatomical calibration.
// Configure before sharing for read-only evaluation; concurrent mutation is unsupported.
class MuscleTendonSystem final {
public:
    [[nodiscard]] bool addMuscle(const MuscleTendonForceProfile& definition, std::string& error);
    [[nodiscard]] bool addTendon(const TendonDefinition& definition, std::string& error);
    [[nodiscard]] bool addSoftTissue(const SoftTissueDefinition& definition, std::string& error);
    [[nodiscard]] bool addAttachment(const MuscleTendonAttachment& attachment, std::string& error);
    [[nodiscard]] bool evaluate(
        const std::string& attachmentId,
        const MuscleTendonState& state,
        MuscleTendonResult& result,
        std::string& error) const;

    // Bridge the existing MuscleSystem activation into M10. The muscle id must
    // match the muscle configured on the requested attachment.
    [[nodiscard]] bool evaluateForMuscle(
        const std::string& attachmentId,
        const MuscleDefinition& muscle,
        MuscleTendonResult& result,
        std::string& error) const;

private:
    std::unordered_map<std::string, MuscleTendonForceProfile> muscles_;
    std::unordered_map<std::string, TendonDefinition> tendons_;
    std::unordered_map<std::string, SoftTissueDefinition> softTissues_;
    std::unordered_map<std::string, MuscleTendonAttachment> attachments_;
};

} // namespace automind::anatomy
