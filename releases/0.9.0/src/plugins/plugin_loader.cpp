#include "plugins/plugin_loader.hpp"
#include "plugins/dynamic_library.hpp"
#include "plugins/plugin_api.h"
#include "common/error.hpp"
#include "modules/module.hpp"

#include <algorithm>
#include <array>
#include <memory>
#include <string>
#include <system_error>
#include <vector>

namespace automind::plugins {
namespace {

void destroy_instance_noexcept(const AutomindaiPluginApiV1* api,
                               void* instance) noexcept {
    if (api == nullptr || api->destroy == nullptr || instance == nullptr) return;
    try {
        api->destroy(instance);
    } catch (...) {
        // Plugin cleanup must never unwind through the host's destructor path.
    }
}

class PluginInstanceGuard {
public:
    PluginInstanceGuard(const AutomindaiPluginApiV1* api, void* instance) noexcept
        : api_(api), instance_(instance) {}
    PluginInstanceGuard(const PluginInstanceGuard&) = delete;
    PluginInstanceGuard& operator=(const PluginInstanceGuard&) = delete;
    ~PluginInstanceGuard() { destroy_instance_noexcept(api_, instance_); }
    void* get() const noexcept { return instance_; }
    void* release() noexcept {
        void* result = instance_;
        instance_ = nullptr;
        return result;
    }
private:
    const AutomindaiPluginApiV1* api_;
    void* instance_;
};

class PluginModule final : public modules::IModule {
public:
    PluginModule(std::shared_ptr<DynamicLibrary> library,
                 const AutomindaiPluginApiV1* api, void* instance,
                 std::string id, std::vector<std::string> dependencies)
        : library_(std::move(library)), api_(api), instance_(instance),
          id_(std::move(id)), dependencies_(std::move(dependencies)) {}

    ~PluginModule() override {
        destroy_instance_noexcept(api_, instance_);
    }

    std::string_view id() const noexcept override { return id_; }
    std::vector<std::string> dependencies() const override {
        return dependencies_;
    }

    common::Result<void> initialize() override {
        std::array<char, 1024> error{};
        const int result = api_->initialize(
            instance_, error.data(), error.size());
        if (result == 0) return common::Result<void>::success();
        const std::string detail(error.data());
        return common::Result<void>::failure(common::Error::make(
            common::ErrorCode::Internal,
            "Plugin '" + id_ + "' initialization failed" +
                (detail.empty() ? std::string{} : ": " + detail)));
    }

    void shutdown() noexcept override {
        try { api_->shutdown(instance_); } catch (...) {}
    }

private:
    // Keep the library loaded until after the plugin instance is destroyed.
    std::shared_ptr<DynamicLibrary> library_;
    const AutomindaiPluginApiV1* api_;
    void* instance_;
    std::string id_;
    std::vector<std::string> dependencies_;
};

common::Error plugin_error(const std::filesystem::path& path,
                           std::string message) {
    return common::Error::make(common::ErrorCode::Parse,
        "Invalid plugin '" + path.string() + "': " + std::move(message));
}

} // namespace

common::Result<void> PluginLoader::load_file(
    const std::filesystem::path& file, modules::ModuleRegistry& registry) {
    auto opened = DynamicLibrary::open(file);
    if (!opened) return common::Result<void>::failure(opened.error());
    auto library = std::move(opened).value();

    auto* raw_symbol = library->symbol("automindai_get_plugin_api_v1");
    if (raw_symbol == nullptr) {
        return common::Result<void>::failure(plugin_error(
            file, "entry point automindai_get_plugin_api_v1 was not found"));
    }

    const auto get_api = reinterpret_cast<AutomindaiGetPluginApiV1>(raw_symbol);
    const AutomindaiPluginApiV1* api = nullptr;
    try {
        api = get_api();
    } catch (...) {
        return common::Result<void>::failure(plugin_error(
            file, "plugin entry point threw an exception"));
    }

    if (api == nullptr || api->abi_version != AUTOMINDAI_PLUGIN_ABI_V1 ||
        api->create == nullptr || api->destroy == nullptr || api->id == nullptr ||
        api->dependency_count == nullptr || api->dependency_at == nullptr ||
        api->initialize == nullptr || api->shutdown == nullptr) {
        return common::Result<void>::failure(plugin_error(
            file, "missing API functions or unsupported ABI version"));
    }

    void* instance = nullptr;
    try {
        instance = api->create();
    } catch (...) {
        return common::Result<void>::failure(plugin_error(
            file, "plugin factory threw an exception"));
    }
    if (instance == nullptr) {
        return common::Result<void>::failure(plugin_error(
            file, "plugin factory returned a null instance"));
    }
    PluginInstanceGuard instance_guard(api, instance);

    std::string id;
    std::vector<std::string> dependencies;
    try {
        const char* raw_id = api->id(instance_guard.get());
        if (raw_id != nullptr) id = raw_id;
        const auto count = api->dependency_count(instance_guard.get());
        if (count > 256) {
            return common::Result<void>::failure(plugin_error(
                file, "plugin declares more than 256 dependencies"));
        }
        dependencies.reserve(count);
        for (std::size_t i = 0; i < count; ++i) {
            const char* dependency = api->dependency_at(instance_guard.get(), i);
            if (dependency == nullptr || *dependency == '\0') {
                return common::Result<void>::failure(plugin_error(
                    file, "plugin contains an empty dependency ID"));
            }
            dependencies.emplace_back(dependency);
        }
    } catch (...) {
        return common::Result<void>::failure(plugin_error(
            file, "reading plugin metadata threw an exception"));
    }

    if (id.empty()) {
        return common::Result<void>::failure(plugin_error(
            file, "plugin ID is empty"));
    }

    auto module = std::make_unique<PluginModule>(
        std::move(library), api, instance, std::move(id),
        std::move(dependencies));
    (void)instance_guard.release(); // Ownership transferred to PluginModule.
    auto added = registry.add(std::move(module));
    if (!added) return added;
    return common::Result<void>::success();
}

bool PluginLoader::is_library_file(const std::filesystem::path& path) {
#if defined(_WIN32)
    return path.extension() == ".dll";
#elif defined(__APPLE__)
    return path.extension() == ".dylib" || path.extension() == ".so";
#else
    return path.extension() == ".so";
#endif
}

common::Result<std::size_t> PluginLoader::load_directory(
    const std::filesystem::path& directory, modules::ModuleRegistry& registry) {
    std::error_code error;
    if (!std::filesystem::exists(directory, error) || error) {
        return common::Result<std::size_t>::failure(common::Error::make(
            common::ErrorCode::NotFound,
            "Plugin directory does not exist: " + directory.string()));
    }
    if (!std::filesystem::is_directory(directory, error) || error) {
        return common::Result<std::size_t>::failure(common::Error::make(
            common::ErrorCode::InvalidArgument,
            "Plugin path is not a directory: " + directory.string()));
    }

    std::vector<std::filesystem::path> files;
    std::filesystem::directory_iterator iterator(directory, error);
    if (error) {
        return common::Result<std::size_t>::failure(common::Error::make(
            common::ErrorCode::Io,
            "Cannot scan plugin directory: " + directory.string()));
    }
    for (auto current = iterator; current != std::filesystem::directory_iterator{};
         current.increment(error)) {
        if (error) {
            return common::Result<std::size_t>::failure(common::Error::make(
                common::ErrorCode::Io,
                "Error while scanning plugin directory: " + directory.string()));
        }
        std::error_code type_error;
        if (current->is_regular_file(type_error) && !type_error &&
            is_library_file(current->path())) {
            files.push_back(current->path());
        }
    }
    std::sort(files.begin(), files.end());

    std::size_t loaded = 0;
    for (const auto& file : files) {
        auto result = load_file(file, registry);
        if (!result) return common::Result<std::size_t>::failure(result.error());
        ++loaded;
    }
    return common::Result<std::size_t>::success(loaded);
}

} // namespace automind::plugins
