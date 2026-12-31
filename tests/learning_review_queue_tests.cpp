#include "ai/learning_review_queue.hpp"

#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>

#include "test_temp_directory.hpp"
using namespace automind::ai;

int main() {
    const auto root = automindai::test_support::unique_temp_path("automindai_0260_tests");
    std::error_code ec;
    std::filesystem::remove_all(root, ec);
    std::filesystem::create_directories(root);
    const auto path = root / "learning.queue";

    LearningReviewQueue queue(path);
    assert(queue.load().success);
    assert(queue.stage({"candidate-1", "Manual excerpt", "Valve clearance is 0.20 mm.", "source-1", "", 100, 0,
                        LearningReviewStatus::Pending}).success);
    assert(queue.pending().size() == 1);
    LearningReviewQueue pending_reload(path);
    assert(pending_reload.load().success);
    assert(pending_reload.pending().size() == 1);
    assert(pending_reload.pending().front().reviewer.empty());
    assert(!queue.approve("candidate-1", "user", 101, false).success);
    assert(queue.pending().size() == 1);
    assert(queue.approve("candidate-1", "user", 101, true).success);
    assert(queue.approved().size() == 1);
    assert(!queue.reject("candidate-1", "user", 102, true).success);
    assert(!queue.stage({"candidate-1", "Duplicate", "x", "source-1", "", 102, 0,
                         LearningReviewStatus::Pending}).success);

    LearningReviewQueue reloaded(path);
    assert(reloaded.load().success);
    assert(reloaded.approved().size() == 1);
    assert(reloaded.approved().front().reviewer == "user");

    assert(reloaded.stage({"candidate-2", "Rejected excerpt", "Unverified claim.", "source-2", "", 200, 0,
                           LearningReviewStatus::Pending}).success);
    assert(reloaded.reject("candidate-2", "user", 201, true).success);
    assert(reloaded.pending().empty());

    const auto corrupt = root / "corrupt.queue";
    std::filesystem::copy_file(path, corrupt);
    {
        std::fstream file(corrupt, std::ios::binary | std::ios::in | std::ios::out);
        file.seekg(15);
        char byte = 0;
        file.read(&byte, 1);
        file.clear();
        file.seekp(15);
        byte ^= 0x20;
        file.write(&byte, 1);
    }
    LearningReviewQueue bad(corrupt);
    assert(!bad.load().success);

    std::filesystem::remove_all(root, ec);
    std::cout << "All learning review queue tests passed\n";
}
