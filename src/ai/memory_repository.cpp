#include "ai/memory_repository.hpp"

#include <cmath>

namespace automind::ai {
namespace {
bool valid_token(const std::string& value, std::size_t max_length, bool allow_upper) {
    if (value.empty() || value.size() > max_length) return false;
    for (const unsigned char ch : value) {
        const bool lower = ch >= 'a' && ch <= 'z';
        const bool upper = allow_upper && ch >= 'A' && ch <= 'Z';
        const bool digit = ch >= '0' && ch <= '9';
        if (!lower && !upper && !digit && ch != '_' && ch != '-') return false;
    }
    return true;
}
} // namespace

std::string validate_memory_record(const MemoryRecord& record) {
    if (!valid_token(record.memory_id, 64, true))
        return "Invalid memory id";
    if (record.content.empty() || record.content.size() > 8000)
        return "Memory content must contain 1 to 8000 bytes";
    if (!valid_token(record.category, 48, false))
        return "Invalid memory category";
    if (!valid_token(record.source, 48, false))
        return "Invalid memory source";
    if (!std::isfinite(record.importance) || record.importance < 0.0 || record.importance > 1.0)
        return "Memory importance must be finite and between 0 and 1";
    if (!std::isfinite(record.created_at) || record.created_at < 0.0)
        return "Invalid memory creation timestamp";
    if (record.expires_at.has_value() &&
        (!std::isfinite(*record.expires_at) || *record.expires_at <= record.created_at))
        return "Memory expiry must be later than its creation timestamp";
    if (record.tags.size() > 32) return "Memory has too many tags";
    for (const auto& tag : record.tags) {
        if (!valid_token(tag, 32, true)) return "Invalid memory tag";
    }
    if (!record.user_approved)
        return "Explicit user approval is required to persist a personal memory";
    return {};
}

} // namespace automind::ai
