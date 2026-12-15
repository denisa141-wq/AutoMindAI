#pragma once

#include "common/result.hpp"
#include "modules/module_registry.hpp"
#include "core/config.hpp"

#include <condition_variable>
#include <filesystem>
#include <mutex>
#include <string>
#include <string_view>

namespace automind::core {

class Application {
public:
    explicit Application(
        std::string name = "AutoMindAI",
        std::filesystem::path config_path = "config/default.ini");
    ~Application();

    Application(const Application&) = delete;
    Application& operator=(const Application&) = delete;
    Application(Application&&) = delete;
    Application& operator=(Application&&) = delete;

    [[nodiscard]] std::string_view name() const noexcept;
    common::Result<void> add_module(std::unique_ptr<modules::IModule> module);
    int run();
    void request_stop() noexcept;

private:
    common::Result<void> initialize();
    void shutdown() noexcept;

    std::string name_;
    std::filesystem::path config_path_;
    Config config_;
    modules::ModuleRegistry modules_;
    std::mutex stop_mutex_;
    std::condition_variable stop_condition_;
    bool stop_requested_{false};
    bool initialized_{false};
};

} // namespace automind::core
