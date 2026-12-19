#include "avatar/glb_morph_adapter.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <iostream>
#include <limits>
#include <string>
#include <vector>

using namespace automind::avatar;

namespace {
std::vector<std::string> all_names() {
    std::vector<std::string> names;
    for (const auto name : GlbMorphAdapter::required_target_names())
        names.emplace_back(name);
    return names;
}

void binds_by_name_not_array_position() {
    assert(GlbMorphAdapter::required_target_names().size() == 18);
    auto names = all_names();
    std::reverse(names.begin(), names.end());
    GlbMorphAdapter adapter;
    const auto report = adapter.bind(names);
    assert(report.ready());
    assert(adapter.ready());
    assert(report.missing.empty());
    assert(report.duplicates.empty());
}

void rejects_missing_targets_and_disables_mapping() {
    auto names = all_names();
    names.erase(names.begin() + 4);
    GlbMorphAdapter adapter;
    const auto report = adapter.bind(names);
    assert(report.status == GlbMorphBindStatus::MissingRequiredTargets);
    assert(report.missing.size() == 1);
    assert(report.missing.front() == "browInnerUpLeft");
    assert(adapter.map_weights(FacialMorphWeights{}).empty());
}

void accepts_unmapped_optional_targets() {
    auto names = all_names();
    names.push_back("cheekSquintLeft");
    names.push_back("mouthStretchLeft");
    GlbMorphAdapter adapter;
    assert(adapter.bind(names).ready());
    assert(adapter.map_weights(FacialMorphWeights{}).size() == 18);
}

void rejects_missing_cheek_puff_targets() {
    for (const std::string missing : {"cheekPuffLeft", "cheekPuffRight"}) {
        auto names = all_names();
        names.erase(std::remove(names.begin(), names.end(), missing), names.end());
        GlbMorphAdapter adapter;
        const auto report = adapter.bind(names);
        assert(report.status == GlbMorphBindStatus::MissingRequiredTargets);
        assert(std::find(report.missing.begin(), report.missing.end(), missing) != report.missing.end());
    }
}

void rejects_duplicate_names_deterministically() {
    auto names = all_names();
    names.push_back("jawOpen");
    GlbMorphAdapter adapter;
    const auto report = adapter.bind(names);
    assert(report.status == GlbMorphBindStatus::DuplicateTargetNames);
    assert(report.duplicates.size() == 1);
    assert(report.duplicates.front() == "jawOpen");
    assert(!adapter.ready());
}

void rejects_empty_imported_names() {
    auto names = all_names();
    names.emplace_back();
    GlbMorphAdapter adapter;
    assert(adapter.bind(names).status == GlbMorphBindStatus::InvalidTargetName);
}

void maps_and_clamps_all_channels() {
    GlbMorphAdapter adapter;
    assert(adapter.bind(all_names()).ready());

    FacialMorphWeights face{};
    face.eye_blink_left = -0.5F;
    face.eye_blink_right = 0.25F;
    face.brow_down_left = 1.5F;
    face.mouth_smile_left = 0.7F;
    face.jaw_open = std::numeric_limits<float>::quiet_NaN();
    face.tongue_curl = 0.9F;
    face.cheek_puff_left = 1.25F;
    face.cheek_puff_right = 0.35F;

    const auto mapped = adapter.map_weights(face);
    assert(mapped.size() == 18);
    assert(mapped.at("eyeBlinkLeft") == 0.0F);
    assert(mapped.at("eyeBlinkRight") == 0.25F);
    assert(mapped.at("browDownLeft") == 1.0F);
    assert(std::abs(mapped.at("mouthSmileLeft") - 0.7F) < 0.0001F);
    assert(mapped.at("jawOpen") == 0.0F);
    assert(mapped.at("tongueCurl") == 0.9F);
    assert(mapped.at("cheekPuffLeft") == 1.0F);
    assert(mapped.at("cheekPuffRight") == 0.35F);
}
} // namespace

int main() {
    binds_by_name_not_array_position();
    rejects_missing_targets_and_disables_mapping();
    accepts_unmapped_optional_targets();
    rejects_missing_cheek_puff_targets();
    rejects_duplicate_names_deterministically();
    rejects_empty_imported_names();
    maps_and_clamps_all_channels();
    std::cout << "GLB named morph adapter tests passed\n";
    return 0;
}
