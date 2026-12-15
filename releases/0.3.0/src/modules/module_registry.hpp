#pragma once

#include "modules/module.hpp"

#include <memory>
#include <vector>

namespace automind::modules {

class ModuleRegistry {
public:
    common::Result<void> add(std::unique_ptr<IModule> module);
    common::Result<void> initialize_all();
    void shutdown_all() noexcept;

    [[nodiscard]] std::size_t size() const noexcept;
    [[nodiscard]] bool started() const noexcept;

private:
    std::vector<std::unique_ptr<IModule>> modules_;
    std::size_t initialized_count_{0};
    bool started_{false};
};

} // namespace automind::modules
