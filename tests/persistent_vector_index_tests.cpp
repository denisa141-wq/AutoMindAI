#include "ai/persistent_vector_index.hpp"

#include <cmath>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <vector>

#include "test_temp_directory.hpp"
namespace {
void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

void run() {
    const auto path = automindai::test_support::unique_temp_path("automindai_vector_index_test.bin");
    std::error_code ec;
    std::filesystem::remove(path, ec);

    automind::ai::PersistentVectorIndex index(path);
    require(index.upsert({"r1", "embed-v1", {1.0F, 0.0F}}).success, "insert r1");
    require(index.upsert({"r2", "embed-v1", {0.0F, 1.0F}}).success, "insert r2");
    const auto initialIds = index.record_ids();
    require(index.provider_ids() == std::vector<std::string>{"embed-v1"},
        "vector index exposes provider identity");
    require(initialIds.size() == 2 && initialIds[0] == "r1" && initialIds[1] == "r2",
        "vector index exposes exact indexed record identifiers");
    require(!index.upsert({"r3", "embed-v1", {1.0F}}).success,
        "reject dimension mismatch");
    require(!index.upsert({"r3", "embed-v1", {NAN, 0.0F}}).success,
        "reject NaN");

    auto hits = index.search("embed-v1", {0.9F, 0.1F}, 2);
    require(hits.size() == 2, "search returns results");
    require(hits[0].record_id == "r1" && hits[0].similarity > 0.9,
        "cosine ranking");
    require(index.search("other-model", {0.9F, 0.1F}).empty(),
        "provider isolation");

    automind::ai::PersistentVectorIndex loaded(path);
    require(loaded.load().success, "load persisted index");
    require(loaded.size() == 2 && loaded.dimensions() == 2,
        "persisted dimensions");
    const auto loadedIds = loaded.record_ids();
    require(loadedIds.size() == 2 && loadedIds[0] == "r1" && loadedIds[1] == "r2",
        "record identifiers survive persistence");
    require(loaded.erase("r1").success && loaded.size() == 1, "erase vector");

    std::vector<automind::ai::VectorEntry> replacement{
        {"r3", "embed-v2", {1.0F, 0.0F}},
        {"r4", "embed-v2", {0.0F, 1.0F}}
    };
    require(loaded.replace_all(replacement).success, "atomically replace vector cache");
    const auto replacementIds = loaded.record_ids();
    require(loaded.provider_ids() == std::vector<std::string>{"embed-v2"},
        "provider identity follows atomic cache replacement");
    std::stop_source cancelledReplacement;
    cancelledReplacement.request_stop();
    const auto cancelledResult = loaded.replace_all(
        {{"r4", "embed-v3", {0.1F, 0.2F}}}, cancelledReplacement.get_token());
    require(!cancelledResult.success, "pre-cancelled vector replacement must fail");
    require(loaded.record_ids() == replacementIds &&
        loaded.provider_ids() == std::vector<std::string>{"embed-v2"},
        "cancelled replacement preserves the previous vector cache");
    require(replacementIds.size() == 2 && replacementIds[0] == "r3" &&
        replacementIds[1] == "r4", "record identifiers track atomic replacement");
    hits = loaded.search("embed-v2", {1.0F, 0.0F}, 2);
    require(hits.size() == 2 && hits.front().record_id == "r3",
        "replacement vectors searchable");

    std::vector<automind::ai::VectorEntry> invalid{
        {"r5", "embed-v3", {1.0F, 0.0F}},
        {"r5", "embed-v3", {0.0F, 1.0F}}
    };
    require(!loaded.replace_all(invalid).success, "reject duplicate replacement ids");
    require(loaded.size() == 2 &&
        loaded.search("embed-v2", {1.0F, 0.0F}, 2).size() == 2,
        "invalid replacement preserves existing cache");

    automind::ai::PersistentVectorIndex reloaded(path);
    require(reloaded.load().success && reloaded.size() == 2,
        "replacement cache persists on disk");
    require(reloaded.search("embed-v2", {1.0F, 0.0F}, 2).front().record_id == "r3",
        "reloaded replacement vectors are searchable");
    std::filesystem::remove(path, ec);
}
} // namespace

int main() {
    try {
        run();
        std::cout << "persistent_vector_index_tests: all checks passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "persistent_vector_index_tests: " << error.what() << '\n';
        return 1;
    }
}
