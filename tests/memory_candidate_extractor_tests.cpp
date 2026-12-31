#include "ai/memory_candidate_extractor.hpp"

#include <filesystem>
#include <iostream>
#include <string>

#include "test_temp_directory.hpp"
using namespace automind::ai;
namespace {
int failures = 0;
void check(bool value, const char* expression, int line) {
    if (!value) { ++failures; std::cerr << "FAIL line " << line << ": " << expression << '\n'; }
}
#define CHECK(x) check(static_cast<bool>(x), #x, __LINE__)

void extracts_only_explicit_phrases() {
    MemoryCandidateExtractor extractor;
    auto candidates = extractor.extract("Я предпочитаю краткие технические ответы.");
    CHECK(candidates.size() == 1);
    CHECK(candidates[0].content == "краткие технические ответы");
    CHECK(extractor.extract("У меня автомобиль с дизельным двигателем.").empty());
    CHECK(extractor.extract("Сегодня хорошая погода.").empty());
    CHECK(extractor.extract("Мне нравится эта машина.").empty());
    CHECK(extractor.extract("I like this car").empty());
}

void requires_approval_and_persists_after_approval() {
    const auto path = automindai::test_support::unique_temp_path("automindai-014-memory.db");
    std::error_code ec;
    std::filesystem::remove(path, ec);
    LocalKnowledgeStore store(path);
    CHECK(store.load().success);
    MemoryCandidateExtractor extractor;
    const auto candidates = extractor.extract("Запомни, что я предпочитаю русский язык.");
    CHECK(candidates.size() == 1);
    CHECK(!extractor.approve_and_save(store, candidates[0], false, "candidate-1", "2026-12-06T00:00:00Z").success);
    CHECK(store.size() == 0);
    CHECK(extractor.approve_and_save(store, candidates[0], true, "candidate-1", "2026-12-06T00:00:00Z").success);
    CHECK(store.size() == 1);
    CHECK(store.records()[0].kind == RecordKind::Memory);
    CHECK(store.records()[0].content == "я предпочитаю русский язык");
    std::filesystem::remove(path, ec);
}

void rejects_oversized_or_control_input() {
    MemoryCandidateExtractor extractor;
    CHECK(extractor.extract(std::string(17000, 'a')).empty());
    CHECK(extractor.extract(std::string("remember that\0bad", 17)).empty());
    CHECK(extractor.extract("I prefer concise answers").size() == 1);
}
}
int main() {
    extracts_only_explicit_phrases();
    requires_approval_and_persists_after_approval();
    rejects_oversized_or_control_input();
    if (failures) return 1;
    std::cout << "All memory candidate extractor tests passed\n";
    return 0;
}
