#include "core/application.hpp"
#include "common/logger.hpp"

#include <iostream>
#include <utility>

#ifndef AUTOMINDAI_VERSION
#define AUTOMINDAI_VERSION "0.2.0"
#endif

namespace automind::core {

Application::Application(std::string name)
    : name_(std::move(name)) {}

std::string_view Application::name() const noexcept {
    return name_;
}

common::Result<void> Application::add_module(
    std::unique_ptr<modules::IModule> module) {
    return modules_.add(std::move(module));
}

int Application::run() {
    auto initialization = modules_.initialize_all();
    if (!initialization) {
        common::log(common::LogLevel::Error,
                    "Module initialization failed: " +
                    initialization.error().message);
        modules_.shutdown_all();
        return 1;
    }

    common::log(common::LogLevel::Info, "Core initialized");
    std::cout << name_ << " core is running.\n";
    std::cout << "Build: " << AUTOMINDAI_VERSION
              << " | Language: C++20\n";

    modules_.shutdown_all();
    return 0;
}

} // namespace automind::core
