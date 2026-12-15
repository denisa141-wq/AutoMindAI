#include "core/application.hpp"
#include "common/logger.hpp"
#include "plugins/plugin_loader.hpp"

#include <iostream>
#include <utility>

#ifndef AUTOMINDAI_VERSION
#define AUTOMINDAI_VERSION "0.5.0"
#endif

namespace automind::core {

Application::Application(std::string name, std::filesystem::path config_path)
    : name_(std::move(name)), config_path_(std::move(config_path)) {}

std::string_view Application::name() const noexcept {
    return name_;
}

common::Result<void> Application::add_module(
    std::unique_ptr<modules::IModule> module) {
    return modules_.add(std::move(module));
}

common::Result<void> Application::initialize() {
    auto loaded_config = Config::load(config_path_);
    if (!loaded_config) {
        return common::Result<void>::failure(loaded_config.error());
    }
    config_ = std::move(loaded_config).value();

    name_ = config_.get("application.name", name_);
    common::log(common::LogLevel::Info,
                "Configuration loaded from: " + config_path_.string());

    const auto autoload = config_.get("modules.autoload", "false");
    if (autoload == "true" || autoload == "1") {
        plugins::PluginLoader loader;
        const auto directory = config_.get("modules.directory", "modules");
        auto loaded = loader.load_directory(directory, modules_);
        if (!loaded) {
            return common::Result<void>::failure(loaded.error());
        }
        common::log(common::LogLevel::Info,
                    "Plugin libraries loaded: " + std::to_string(loaded.value()));
    } else if (autoload != "false" && autoload != "0") {
        return common::Result<void>::failure(common::Error::make(
            common::ErrorCode::Parse,
            "modules.autoload must be true/false or 1/0"));
    }

    auto module_result = modules_.initialize_all();
    if (!module_result) {
        return module_result;
    }

    initialized_ = true;
    return common::Result<void>::success();
}

void Application::shutdown() noexcept {
    if (initialized_) {
        modules_.shutdown_all();
        initialized_ = false;
    }
    common::log(common::LogLevel::Info, "Core shutdown complete");
}

int Application::run() {
    auto result = initialize();
    if (!result) {
        common::log(common::LogLevel::Error,
                    "Startup failed: " + result.error().message);
        modules_.shutdown_all();
        return 1;
    }

    common::log(common::LogLevel::Info, "Core initialized");
    std::cout << name_ << " core is running.\n";
    std::cout << "Build: " << AUTOMINDAI_VERSION
              << " | Language: C++20\n";
    std::cout << "Press Ctrl+C to stop.\n";

    {
        std::unique_lock lock(stop_mutex_);
        stop_condition_.wait(lock, [this] { return stop_requested_; });
    }

    shutdown();
    return 0;
}

void Application::request_stop() noexcept {
    {
        std::lock_guard lock(stop_mutex_);
        stop_requested_ = true;
    }
    stop_condition_.notify_all();
}

} // namespace automind::core
