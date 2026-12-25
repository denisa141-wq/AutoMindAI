#include "installer/dependency_policy.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cctype>
#include <optional>
#include <string_view>
#include <utility>

namespace automind::installer {
namespace {

using Version = std::array<std::uint64_t, 3>;

std::string lowercase(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
        [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    return value;
}

std::string normalize_architecture(std::string value) {
    value = lowercase(std::move(value));
    if (value == "amd64" || value == "x64") return "x86_64";
    if (value == "arm64") return "aarch64";
    if (value == "i386" || value == "i686") return "x86";
    return value;
}

std::optional<Version> parse_stable_version(std::string_view value) {
    if (!value.empty() && (value.front() == 'v' || value.front() == 'V')) {
        value.remove_prefix(1);
    }
    Version result{};
    for (std::size_t index = 0; index < result.size(); ++index) {
        const auto separator = value.find('.');
        const auto part = index == result.size() - 1
            ? value
            : value.substr(0, separator);
        if (part.empty() || (part.size() > 1 && part.front() == '0')) {
            return std::nullopt;
        }
        const auto parsed = std::from_chars(part.data(), part.data() + part.size(), result[index]);
        if (parsed.ec != std::errc{} || parsed.ptr != part.data() + part.size()) {
            return std::nullopt;
        }
        if (index != result.size() - 1) {
            if (separator == std::string_view::npos) return std::nullopt;
            value.remove_prefix(separator + 1);
        } else if (separator != std::string_view::npos) {
            return std::nullopt;
        }
    }
    return result;
}

bool is_sha256(std::string_view value) {
    if (value.size() != 64) return false;
    return std::all_of(value.begin(), value.end(), [](unsigned char ch) {
        return std::isxdigit(ch) != 0;
    });
}

bool is_valid_dns_host(std::string_view host) noexcept {
    if (host.empty() || host.size() > 253 || host.front() == '.' ||
        host.back() == '.') {
        return false;
    }

    std::size_t label_start = 0;
    while (label_start < host.size()) {
        const auto separator = host.find('.', label_start);
        const auto label_end = separator == std::string_view::npos
            ? host.size()
            : separator;
        const auto label = host.substr(label_start, label_end - label_start);
        if (label.empty() || label.size() > 63 || label.front() == '-' ||
            label.back() == '-') {
            return false;
        }
        for (const unsigned char ch : label) {
            const bool valid = (ch >= 'a' && ch <= 'z') ||
                (ch >= '0' && ch <= '9') || ch == '-';
            if (!valid) return false;
        }
        if (separator == std::string_view::npos) break;
        label_start = separator + 1;
    }
    return true;
}

std::optional<std::string> https_host(std::string_view url) {
    constexpr std::string_view scheme{"https://"};
    if (!url.starts_with(scheme)) return std::nullopt;
    url.remove_prefix(scheme.size());
    const auto end = url.find_first_of("/?#");
    auto authority = url.substr(0, end);
    if (authority.empty() || authority.find('@') != std::string_view::npos) {
        return std::nullopt;
    }
    if (authority.ends_with(":443")) {
        authority.remove_suffix(4);
    } else if (authority.find(':') != std::string_view::npos) {
        return std::nullopt;
    }
    auto host = lowercase(std::string(authority));
    if (!is_valid_dns_host(host)) return std::nullopt;
    return host;
}

bool contains_platform(const std::vector<Platform>& platforms, Platform value) {
    return std::find(platforms.begin(), platforms.end(), value) != platforms.end();
}

bool contains_host(const std::vector<std::string>& hosts, const std::string& value) {
    return std::any_of(hosts.begin(), hosts.end(), [&](const std::string& host) {
        return lowercase(host) == value;
    });
}

bool contains_architecture(
    const std::vector<std::string>& architectures,
    const std::string& value) {
    return std::any_of(architectures.begin(), architectures.end(),
        [&](const std::string& architecture) {
            return normalize_architecture(architecture) == value;
        });
}

Plan reject(Decision decision, std::string reason) {
    return Plan{decision, std::move(reason)};
}

} // namespace

Plan evaluate_dependency(
    const Candidate& candidate,
    const Environment& environment,
    const InstalledComponent& installed) {
    if (candidate.id.empty() || !parse_stable_version(candidate.version)) {
        return reject(Decision::RejectInvalidCandidate,
            "Package identity or stable semantic version is invalid.");
    }
    if (candidate.prerelease) {
        return reject(Decision::RejectPrerelease,
            "Prerelease packages are disabled in the stable installation profile.");
    }
    const auto host = https_host(candidate.artifact_url);
    if (!host || !contains_host(candidate.allowed_hosts, *host) ||
        !is_sha256(candidate.sha256) || !candidate.digest_verified ||
        (candidate.signature_required && !candidate.signature_verified)) {
        return reject(Decision::RejectUnverifiedArtifact,
            "Artifact URL, allowlisted host, SHA-256 or required signature verification failed.");
    }
    if (!candidate.required && !candidate.feature_enabled) {
        return reject(Decision::SkipFeatureDisabled,
            "The optional feature is not enabled.");
    }
    if (!contains_platform(candidate.platforms, environment.platform)) {
        return reject(Decision::SkipUnsupportedPlatform,
            "The package does not support the detected platform.");
    }
    const auto architecture = normalize_architecture(environment.architecture);
    if (architecture.empty() || !contains_architecture(candidate.architectures, architecture)) {
        return reject(Decision::SkipUnsupportedArchitecture,
            "The package does not support the detected CPU architecture.");
    }
    if (candidate.minimum_ram_mb > 0 &&
        (!environment.memory_known || environment.available_ram_mb < candidate.minimum_ram_mb)) {
        return reject(Decision::RejectInsufficientMemory,
            "Available memory is unknown or below the package minimum.");
    }
    if (candidate.minimum_free_disk_mb > 0 &&
        (!environment.disk_known || environment.free_disk_mb < candidate.minimum_free_disk_mb)) {
        return reject(Decision::RejectInsufficientDisk,
            "Free disk space is unknown or below the package minimum.");
    }

    if (!installed.present) {
        return Plan{Decision::Install, "Verified compatible package is not installed."};
    }
    if (!installed.managed_by_automindai) {
        return Plan{Decision::KeepUserManaged,
            "Existing user-managed installation is preserved and will not be modified."};
    }
    const auto current = parse_stable_version(installed.version);
    const auto target = parse_stable_version(candidate.version);
    if (!current || !target) {
        return reject(Decision::ManualReview,
            "Installed version cannot be compared safely; automatic replacement is blocked.");
    }
    if (*current > *target) {
        return Plan{Decision::KeepNewerInstalled,
            "Installed version is newer; automatic downgrade is prohibited."};
    }
    if (*current == *target) {
        return Plan{Decision::Keep, "The compatible target version is already installed."};
    }
    return Plan{Decision::Update, "A newer compatible stable version is available."};
}

} // namespace automind::installer
