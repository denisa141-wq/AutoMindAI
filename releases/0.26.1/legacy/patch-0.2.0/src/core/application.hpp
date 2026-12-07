#pragma once

#include "modules/module_registry.hpp"
#include <memory>
#include <string>
#include <string_view>

namespace automind::core {

class Application {
public:
    explicit Application(std::string name = "AutoMindAI");

    [[nodiscard]] std::string_view name() const noexcept;
    common::Result<void> add_module(std::unique_ptr<modules::IModule> module);
    int run();

private:
    std::string name_;
    modules::ModuleRegistry modules_;
};

} // namespace automind::core
