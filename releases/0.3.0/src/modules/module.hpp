#pragma once

#include "common/result.hpp"
#include <string_view>

namespace automind::modules {

class IModule {
public:
    virtual ~IModule() = default;
    [[nodiscard]] virtual std::string_view id() const noexcept = 0;
    virtual common::Result<void> initialize() = 0;
    virtual void shutdown() noexcept = 0;
};

} // namespace automind::modules
