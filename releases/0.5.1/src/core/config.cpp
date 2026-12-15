#include "core/config.hpp"

#include <fstream>
#include <string>
#include <utility>

namespace automind::core {
namespace {

std::string trim(std::string value) {
    const auto first = value.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) {
        return {};
    }
    const auto last = value.find_last_not_of(" \t\r\n");
    return value.substr(first, last - first + 1);
}

} // namespace

common::Result<Config> Config::load(const std::filesystem::path& path) {
    std::ifstream input(path);
    if (!input.is_open()) {
        return common::Result<Config>::failure(common::Error::make(
            common::ErrorCode::Io,
            "Cannot open config file: " + path.string()));
    }

    Config config;
    std::string line;
    std::size_t line_number = 0;

    while (std::getline(input, line)) {
        ++line_number;
        auto clean = trim(line);

        if (clean.empty() || clean.front() == '#' || clean.front() == ';') {
            continue;
        }

        const auto separator = clean.find('=');
        if (separator == std::string::npos) {
            return common::Result<Config>::failure(common::Error::make(
                common::ErrorCode::Parse,
                "Expected key=value at line " + std::to_string(line_number)));
        }

        auto key = trim(clean.substr(0, separator));
        auto value = trim(clean.substr(separator + 1));

        if (key.empty()) {
            return common::Result<Config>::failure(common::Error::make(
                common::ErrorCode::Parse,
                "Empty key at line " + std::to_string(line_number)));
        }

        if (config.values_.contains(key)) {
            return common::Result<Config>::failure(common::Error::make(
                common::ErrorCode::Parse,
                "Duplicate key '" + key + "' at line " +
                    std::to_string(line_number)));
        }

        config.values_.emplace(std::move(key), std::move(value));
    }

    if (input.bad()) {
        return common::Result<Config>::failure(common::Error::make(
            common::ErrorCode::Io, "Error while reading config file"));
    }

    return common::Result<Config>::success(std::move(config));
}

common::Result<void> Config::validate() const {
    const auto autoload = get("modules.autoload", "false");
    if (autoload != "true" && autoload != "false" &&
        autoload != "1" && autoload != "0") {
        return common::Result<void>::failure(common::Error::make(
            common::ErrorCode::Parse,
            "modules.autoload must be true/false or 1/0"));
    }

    if ((autoload == "true" || autoload == "1") &&
        get("modules.directory", "modules").empty()) {
        return common::Result<void>::failure(common::Error::make(
            common::ErrorCode::Parse,
            "modules.directory must not be empty when modules.autoload is enabled"));
    }
    return common::Result<void>::success();
}

bool Config::contains(const std::string& key) const {
    return values_.contains(key);
}

std::string Config::get(
    const std::string& key,
    std::string fallback) const {
    const auto it = values_.find(key);
    return it == values_.end() ? std::move(fallback) : it->second;
}

const std::unordered_map<std::string, std::string>&
Config::values() const noexcept {
    return values_;
}

} // namespace automind::core
