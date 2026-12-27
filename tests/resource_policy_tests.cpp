#include "automindai/resource_policy.hpp"

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <stdexcept>

int main() {
    const automindai::ResourcePolicy policy;

    assert(policy.can_start_background_job({10.0, 45.0, false}, 0));
    assert(!policy.can_start_background_job({10.0, 45.0, true}, 0));
    assert(!policy.can_start_background_job({50.0, 45.0, false}, 0));
    assert(!policy.can_start_background_job({10.0, 80.0, false}, 0));
    assert(!policy.can_start_background_job({10.0, 45.0, false}, 1));
    assert(!policy.can_start_background_job({101.0, 45.0, false}, 0));
    assert(policy.can_start_background_job({10.0, 45.0, false}, 0, 2));
    assert(!policy.can_start_background_job({10.0, 45.0, false}, 1, 1));
    assert(!policy.can_start_background_job({10.0, 45.0, false}, 0, 0));

    bool rejected_invalid_config = false;
    try {
        const automindai::ResourcePolicy invalid({120.0, 80.0, 1});
        (void)invalid;
    } catch (const std::invalid_argument&) {
        rejected_invalid_config = true;
    }
    assert(rejected_invalid_config);

    return 0;
}
