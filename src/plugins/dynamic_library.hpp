#pragma once

#include "common/result.hpp"

#include <filesystem>
#include <memory>
#include <string>

namespace automind::plugins {

class DynamicLibrary final {
public:
    static common::Result<std::shared_ptr<DynamicLibrary>> open(
        const std::filesystem::path& path);

    ~DynamicLibrary();
    DynamicLibrary(const DynamicLibrary&) = delete;
    DynamicLibrary& operator=(const DynamicLibrary&) = delete;

    [[nodiscard]] void* symbol(const char* name) const noexcept;
    [[nodiscard]] const std::filesystem::path& path() const noexcept;

private:
    DynamicLibrary(void* handle, std::filesystem::path path);

    void* handle_{nullptr};
    std::filesystem::path path_;
};

} // namespace automind::plugins
