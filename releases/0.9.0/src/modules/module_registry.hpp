#pragma once

#include "modules/module.hpp"

#include <cstddef>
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
    common::Result<std::vector<std::size_t>> resolve_initialization_order() const;

    std::vector<std::unique_ptr<IModule>> modules_;
    std::vector<std::size_t> initialization_order_;
    std::size_t initialized_count_{0};
    bool started_{false};
};

} // namespace automind::modules
