#include "ai/data_governance.hpp"

#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>

#include "test_temp_directory.hpp"
using namespace automind::ai;

int main() {
    const auto root = automindai::test_support::unique_temp_path("automindai_0230_tests");
    std::error_code ec;
    std::filesystem::remove_all(root, ec);
    std::filesystem::create_directories(root);
    const auto path = root / "governance.bin";

    DataGovernance policy(path);
    assert(policy.load().success);
    assert(!policy.authorize("assistant", "memory", DataAction::Read, 100));
    assert(policy.grant({"assistant", "memory", DataAction::Read, 200}).success);
    assert(policy.authorize("assistant", "memory", DataAction::Read, 199));
    assert(!policy.authorize("assistant", "memory", DataAction::Read, 200));
    assert(!policy.authorize("other", "memory", DataAction::Read, 100));

    assert(policy.grant({"assistant", "*", DataAction::Export, 0}).success);
    assert(policy.authorize("assistant", "knowledge", DataAction::Export, 100));
    assert(policy.set_consent({"user-1", ConsentPurpose::ModelTraining, true, 1000}).success);
    assert(policy.has_consent("user-1", ConsentPurpose::ModelTraining));
    assert(policy.revoke_consent("user-1", ConsentPurpose::ModelTraining, 1001).success);
    assert(!policy.has_consent("user-1", ConsentPurpose::ModelTraining));
    assert(policy.revoke("assistant", "memory", DataAction::Read).success);
    assert(!policy.authorize("assistant", "memory", DataAction::Read, 150));

    DataGovernance reloaded(path);
    assert(reloaded.load().success);
    assert(reloaded.authorize("assistant", "knowledge", DataAction::Export, 150));
    assert(!reloaded.has_consent("user-1", ConsentPurpose::ModelTraining));
    assert(reloaded.permissions().size() == 1);
    assert(reloaded.consents().size() == 1);

    assert(!reloaded.grant({"assistant", "memory", DataAction::Read, -1}).success);
    assert(!reloaded.set_consent({"", ConsentPurpose::Memory, true, 1}).success);

    const auto corrupt = root / "corrupt.bin";
    std::filesystem::copy_file(path, corrupt);
    {
        std::fstream file(corrupt, std::ios::binary | std::ios::in | std::ios::out);
        file.seekg(12);
        char byte = 0;
        file.read(&byte, 1);
        file.clear();
        file.seekp(12);
        byte ^= 0x40;
        file.write(&byte, 1);
    }
    DataGovernance corrupted(corrupt);
    assert(!corrupted.load().success);
    assert(corrupted.permissions().empty());

    std::filesystem::remove_all(root, ec);
    std::cout << "All data governance tests passed\n";
}
