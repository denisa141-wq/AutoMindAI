#pragma once

#include "avatar/avatar_controller.hpp"

#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace automind::avatar {

enum class GlbMorphBindStatus {
    NotReady,
    Ready,
    InvalidTargetName,
    DuplicateTargetNames,
    MissingRequiredTargets
};

struct GlbMorphBindReport {
    GlbMorphBindStatus status{GlbMorphBindStatus::NotReady};
    std::vector<std::string> missing;
    std::vector<std::string> duplicates;

    [[nodiscard]] bool ready() const noexcept {
        return status == GlbMorphBindStatus::Ready;
    }
};

// Resolves the normalized avatar channels against names supplied by a GLB
// importer. It deliberately does not depend on target array order or Qt types.
class GlbMorphAdapter final {
public:
    using Weights = std::unordered_map<std::string, float>;

    [[nodiscard]] GlbMorphBindReport bind(
        const std::vector<std::string>& imported_target_names);

    [[nodiscard]] bool ready() const noexcept { return report_.ready(); }
    [[nodiscard]] const GlbMorphBindReport& report() const noexcept { return report_; }
    [[nodiscard]] Weights map_weights(const FacialMorphWeights& weights) const;

    [[nodiscard]] static const std::vector<std::string_view>& required_target_names();

private:
    GlbMorphBindReport report_{};
    bool bound_{false};
};

} // namespace automind::avatar
