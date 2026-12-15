#include "plugins/dynamic_library.hpp"
#include "common/error.hpp"

#include <system_error>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace automind::plugins {

DynamicLibrary::DynamicLibrary(void* handle, std::filesystem::path path)
    : handle_(handle), path_(std::move(path)) {}

common::Result<std::shared_ptr<DynamicLibrary>> DynamicLibrary::open(
    const std::filesystem::path& path) {
#if defined(_WIN32)
    const auto handle = LoadLibraryW(path.c_str());
    if (handle == nullptr) {
        return common::Result<std::shared_ptr<DynamicLibrary>>::failure(
            common::Error::make(common::ErrorCode::Io,
                "Cannot load plugin library: " + path.string() +
                " (Windows error " + std::to_string(GetLastError()) + ")"));
    }
    return common::Result<std::shared_ptr<DynamicLibrary>>::success(
        std::shared_ptr<DynamicLibrary>(new DynamicLibrary(
            reinterpret_cast<void*>(handle), path)));
#else
    dlerror();
    void* handle = dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (handle == nullptr) {
        const char* detail = dlerror();
        return common::Result<std::shared_ptr<DynamicLibrary>>::failure(
            common::Error::make(common::ErrorCode::Io,
                "Cannot load plugin library: " + path.string() +
                (detail != nullptr ? " (" + std::string(detail) + ")" : "")));
    }
    return common::Result<std::shared_ptr<DynamicLibrary>>::success(
        std::shared_ptr<DynamicLibrary>(new DynamicLibrary(handle, path)));
#endif
}

DynamicLibrary::~DynamicLibrary() {
    if (handle_ == nullptr) return;
#if defined(_WIN32)
    FreeLibrary(reinterpret_cast<HMODULE>(handle_));
#else
    dlclose(handle_);
#endif
}

void* DynamicLibrary::symbol(const char* name) const noexcept {
    if (handle_ == nullptr || name == nullptr) return nullptr;
#if defined(_WIN32)
    return reinterpret_cast<void*>(GetProcAddress(
        reinterpret_cast<HMODULE>(handle_), name));
#else
    return dlsym(handle_, name);
#endif
}

const std::filesystem::path& DynamicLibrary::path() const noexcept {
    return path_;
}

} // namespace automind::plugins
