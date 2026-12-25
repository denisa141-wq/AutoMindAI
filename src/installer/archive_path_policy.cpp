#include "installer/archive_path_policy.hpp"

#include <algorithm>
#include <cctype>
#include <string>


namespace automind::installer {
namespace {

bool is_reserved_windows_component(std::string_view component) noexcept {
    const auto dot = component.find('.');
    auto base = std::string(component.substr(0, dot));
    std::transform(base.begin(), base.end(), base.begin(),
        [](unsigned char ch) { return static_cast<char>(std::toupper(ch)); });
    if (base == "CON" || base == "PRN" || base == "AUX" || base == "NUL") {
        return true;
    }
    return base.size() == 4 &&
        ((base.starts_with("COM") || base.starts_with("LPT")) &&
         base[3] >= '1' && base[3] <= '9');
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
        if (ch < 0x20U || ch == 0x7fU) return false;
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
