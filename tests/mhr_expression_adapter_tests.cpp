#include "avatar/mhr_expression_adapter.hpp"

#include <cassert>
#include <cmath>
#include <iostream>
#include <limits>

using namespace automind::avatar;

int main() {
    MhrExpressionAdapter adapter;
    const auto report = adapter.validate(MhrExpressionAdapter::kCoefficientCount);
    assert(report.has_valid_input());
    assert(report.status == MhrExpressionStatus::Partial);
    assert(report.unsupported_targets.size() == 4);

    assert(!adapter.validate(71).has_valid_input());
    assert(!adapter.validate(73).has_valid_input());

    MhrExpressionAdapter::Coefficients coefficients{};
    coefficients[0] = 0.4F;
    coefficients[1] = 1.5F;   // Upper bound is enforced.
    coefficients[2] = -0.5F;  // Negative MHR deformation must be preserved.
    coefficients[3] = -1.5F;  // Lower bound is enforced.
    coefficients[12] = 0.8F;
    coefficients[13] = -0.35F;
    coefficients[22] = -0.25F;
    coefficients[24] = std::numeric_limits<float>::quiet_NaN();
    coefficients[32] = -0.65F;
    coefficients[40] = -0.2F;
    coefficients[41] = 0.6F;

    const auto mapped = adapter.map(coefficients);
    assert(mapped.size() == 14);
    assert(std::abs(mapped.at("browDownLeft") - 0.4F) < 0.0001F);
    assert(mapped.at("browDownRight") == 1.0F);
    assert(std::abs(mapped.at("cheekPuffLeft") + 0.5F) < 0.0001F);
    assert(mapped.at("cheekPuffRight") == -1.0F);
    assert(mapped.at("eyeBlinkLeft") == 0.8F);
    assert(std::abs(mapped.at("eyeBlinkRight") + 0.35F) < 0.0001F);
    assert(std::abs(mapped.at("browInnerUpLeft") + 0.25F) < 0.0001F);
    assert(mapped.at("jawOpen") == 0.0F); // Non-finite input is neutralized.
    assert(std::abs(mapped.at("mouthSmileLeft") + 0.65F) < 0.0001F);
    assert(std::abs(mapped.at("mouthPucker") - 0.2F) < 0.0001F);

    for (const auto target : adapter.unsupported_targets()) {
        assert(!mapped.contains(std::string(target)));
    }

    std::cout << "MHR expression adapter tests passed\n";
    return 0;
}
