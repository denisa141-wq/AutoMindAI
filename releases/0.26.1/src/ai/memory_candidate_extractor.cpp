#include "ai/memory_candidate_extractor.hpp"

#include <algorithm>
#include <cctype>
#include <utility>

namespace automind::ai {
namespace {
struct Trigger {
    const char* phrase;
    const char* title;
};

// Keep this list intentionally conservative. Add phrases only with tests.
constexpr Trigger kTriggers[] = {
    {"запомни, что", "User-proposed memory"},
    {"Запомни, что", "User-proposed memory"},
    {"запомни что", "User-proposed memory"},
    {"Запомни что", "User-proposed memory"},
    {"запомни:", "User-proposed memory"},
    {"я предпочитаю", "User preference"},
    {"Я предпочитаю", "User preference"},
    {"мне удобнее", "User preference"},
    {"Мне удобнее", "User preference"},
    {"мне нравится", "User preference"},
    {"Мне нравится", "User preference"},
    {"учитывай, что", "User-proposed context"},
    {"Учитывай, что", "User-proposed context"},
    {"учитывай что", "User-proposed context"},
    {"Учитывай что", "User-proposed context"},
    {"remember that", "User-proposed memory"},
    {"please remember", "User-proposed memory"},
    {"i prefer", "User preference"},
    {"i like", "User preference"},
    {"keep in mind that", "User-proposed context"}
};

std::string ascii_lower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char ch) {
        return static_cast<char>(std::tolower(ch));
    });
    return value;
}

std::string trim(std::string value) {
    const auto first = value.find_first_not_of(" \t\r\n:,-");
    if (first == std::string::npos) return {};
    const auto last = value.find_last_not_of(" \t\r\n");
    value = value.substr(first, last - first + 1);
    while (!value.empty() && (value.back() == '.' || value.back() == '!' || value.back() == '?')) {
        value.pop_back();
    }
    return value;
}

bool has_control_characters(const std::string& value) {
    return std::any_of(value.begin(), value.end(), [](unsigned char ch) {
        return ch < 0x20U && ch != '\t' && ch != '\n' && ch != '\r';
    });
}
} // namespace

std::vector<MemoryCandidate> MemoryCandidateExtractor::extract(
    const std::string& user_text) const {
    std::vector<MemoryCandidate> candidates;
    if (user_text.empty() || user_text.size() > 16384U || has_control_characters(user_text)) {
        return candidates;
    }

    const auto lowered = ascii_lower(user_text);
    for (const auto& trigger : kTriggers) {
        const std::string phrase(trigger.phrase);
        auto position = lowered.find(ascii_lower(phrase));
        if (position == std::string::npos) position = user_text.find(phrase);
        if (position == std::string::npos) continue;

        const auto content_start = position + phrase.size();
        auto content = trim(user_text.substr(content_start));
        if (content.empty() || content.size() > 2048U) return {};

        // A single conservative candidate per message prevents accidental
        // storage of unrelated clauses and avoids guessing at sentence splits.
        candidates.push_back({trigger.title, std::move(content), user_text});
        return candidates;
    }
    return candidates;
}

StoreResult MemoryCandidateExtractor::approve_and_save(
    LocalKnowledgeStore& store, const MemoryCandidate& candidate,
    bool user_approved, std::string id, std::string created_utc) const {
    if (!user_approved) {
        return {false, "User approval is required before saving a memory candidate"};
    }
    if (id.empty() || candidate.content.empty() || candidate.content.size() > 2048U) {
        return {false, "Memory candidate or identifier is invalid"};
    }
    KnowledgeRecord record;
    record.id = std::move(id);
    record.kind = RecordKind::Memory;
    record.title = candidate.title;
    record.content = candidate.content;
    record.tags = {"user-approved", "conversation-candidate"};
    record.source = "explicit-user-statement";
    record.created_utc = std::move(created_utc);
    return store.upsert(std::move(record));
}

} // namespace automind::ai
