#include "installer/archive_path_policy.hpp"

namespace automind::installer {
namespace {

char ascii_upper(unsigned char value) noexcept {
    return value >= 'a' && value <= 'z'
        ? static_cast<char>(value - ('a' - 'A'))
        : static_cast<char>(value);
}

bool equals_ascii_case_insensitive(std::string_view value, std::string_view expected) noexcept {
    if (value.size() != expected.size()) return false;
    for (std::size_t index = 0; index < value.size(); ++index) {
        if (ascii_upper(static_cast<unsigned char>(value[index])) != expected[index]) {
            return false;
        }
    }
    return true;
}

bool is_windows_superscript_digit(std::string_view value) noexcept {
    // Windows treats the ISO-8859-1 superscript digits ¹, ² and ³ as
    // COM/LPT device-number suffixes. Accept both UTF-8 and legacy single-byte
    // encodings because archive entry names may arrive in either form.
    return value == "\xC2\xB9" || value == "\xC2\xB2" || value == "\xC2\xB3" ||
        value == "\xB9" || value == "\xB2" || value == "\xB3";
}

bool is_reserved_windows_component(std::string_view component) noexcept {
    const auto dot = component.find('.');
    const auto base = component.substr(0, dot);
    if (equals_ascii_case_insensitive(base, "CON") ||
        equals_ascii_case_insensitive(base, "PRN") ||
        equals_ascii_case_insensitive(base, "AUX") ||
        equals_ascii_case_insensitive(base, "NUL") ||
        equals_ascii_case_insensitive(base, "CONIN$") ||
        equals_ascii_case_insensitive(base, "CONOUT$")) {
        return true;
    }

    const auto device_prefix = base.size() >= 3 && (
        equals_ascii_case_insensitive(base.substr(0, 3), "COM") ||
        equals_ascii_case_insensitive(base.substr(0, 3), "LPT"));
    if (!device_prefix) return false;

    if (base.size() == 4) {
        return (base[3] >= '1' && base[3] <= '9') ||
            is_windows_superscript_digit(base.substr(3));
    }
    return base.size() == 5 && is_windows_superscript_digit(base.substr(3));
}

} // namespace

bool is_safe_archive_entry(std::string_view entry) noexcept {
    if (entry.empty() || entry.front() == '/' || entry.front() == '\\') {
        return false;
    }
    if (entry.find(':') != std::string_view::npos) {
        return false; // drive prefixes and NTFS alternate data streams
    }
    for (const unsigned char ch : entry) {
        if (ch < 0x20U || ch == 0x7fU ||
            ch == '<' || ch == '>' || ch == '"' || ch == '|' ||
            ch == '?' || ch == '*') {
            return false;
        }
    }

    std::size_t start = 0;
    while (start < entry.size()) {
        const auto separator = entry.find_first_of("/\\", start);
        const auto end = separator == std::string_view::npos ? entry.size() : separator;
        const auto component = entry.substr(start, end - start);
        if (component.empty() || component == "." || component == ".." ||
            component.back() == '.' || component.back() == ' ' ||
            is_reserved_windows_component(component)) {
            return false;
        }
        if (separator == std::string_view::npos) break;
        start = separator + 1;
        if (start == entry.size()) return true; // directory entry with trailing separator
    }
    return true;
}

} // namespace automind::installer
