#include "core/application.hpp"
#include "common/logger.hpp"
#include <iostream>

namespace automind::core {
Application::Application(std::string name) : name_(std::move(name)) {}
std::string_view Application::name() const noexcept { return name_; }
int Application::run() {
    common::log(common::LogLevel::Info, "Core initialized");
    std::cout << name_ << " core is running.\n";
    std::cout << "Build: 0.1.0 | Language: C++20\n";
    return 0;
}
}
