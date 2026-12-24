#include "ai/memory_repository.hpp"

#include <cmath>
#include <cstdint>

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
bool valid_utf8_within_codepoints(const std::string& value, std::size_t maximum) {
    std::size_t count = 0;
    for (std::size_t i = 0; i < value.size();) {
        const auto first = static_cast<unsigned char>(value[i]);
        if (first == 0U) return false;
        std::uint32_t codepoint = 0;
        std::size_t length = 0;
        if (first <= 0x7fU) { codepoint = first; length = 1; }
        else if (first >= 0xc2U && first <= 0xdfU) { codepoint = first & 0x1fU; length = 2; }
        else if (first >= 0xe0U && first <= 0xefU) { codepoint = first & 0x0fU; length = 3; }
        else if (first >= 0xf0U && first <= 0xf4U) { codepoint = first & 0x07U; length = 4; }
        else return false;
        if (i + length > value.size()) return false;
        for (std::size_t j = 1; j < length; ++j) {
            const auto next = static_cast<unsigned char>(value[i + j]);
            if ((next & 0xc0U) != 0x80U) return false;
            codepoint = (codepoint << 6U) | (next & 0x3fU);
        }
        if ((length == 2 && codepoint < 0x80U) ||
            (length == 3 && codepoint < 0x800U) ||
            (length == 4 && codepoint < 0x10000U) ||
            (codepoint >= 0xd800U && codepoint <= 0xdfffU) ||
            codepoint > 0x10ffffU) return false;
        if (++count > maximum) return false;
        i += length;
    }
    return count != 0;
}
} // namespace

std::string validate_memory_record(const MemoryRecord& record) {
    if (!valid_token(record.memory_id, 64, true))
        return "Invalid memory id";
    if (!valid_utf8_within_codepoints(record.content, 8000))
        return "Memory content must contain 1 to 8000 valid UTF-8 characters";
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
