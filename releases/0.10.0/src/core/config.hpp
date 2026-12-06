#pragma once

#include "common/result.hpp"

#include <filesystem>
#include <string>
#include <unordered_map>

namespace automind::core {

class Config {
public:
    static common::Result<Config> load(const std::filesystem::path& path);
    [[nodiscard]] common::Result<void> validate() const;

    [[nodiscard]] bool contains(const std::string& key) const;
    [[nodiscard]] std::string get(
        const std::string& key,
        std::string fallback = {}) const;
    [[nodiscard]] const std::unordered_map<std::string, std::string>&
    values() const noexcept;

private:
    std::unordered_map<std::string, std::string> values_;
};

} // namespace automind::core
