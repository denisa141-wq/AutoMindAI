#pragma once

#include "common/result.hpp"
#include "modules/module_registry.hpp"

#include <cstddef>
#include <filesystem>

namespace automind::plugins {

class PluginLoader {
public:
    common::Result<void> load_file(
        const std::filesystem::path& file,
        modules::ModuleRegistry& registry);

    common::Result<std::size_t> load_directory(
        const std::filesystem::path& directory,
        modules::ModuleRegistry& registry);

private:
    static bool is_library_file(const std::filesystem::path& path);
};

} // namespace automind::plugins
