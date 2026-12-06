#pragma once

#include "common/result.hpp"

#include <string>
#include <string_view>
#include <vector>

namespace automind::modules {

class IModule {
public:
    virtual ~IModule() = default;

    [[nodiscard]] virtual std::string_view id() const noexcept = 0;

    // IDs of modules that must be initialized before this module.
    [[nodiscard]] virtual std::vector<std::string> dependencies() const {
        return {};
    }

    virtual common::Result<void> initialize() = 0;
    virtual void shutdown() noexcept = 0;
};

} // namespace automind::modules
