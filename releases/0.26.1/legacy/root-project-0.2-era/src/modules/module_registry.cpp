#include "modules/module_registry.hpp"
#include "common/error.hpp"
#include <algorithm>
namespace automind::modules {
common::Result<void> ModuleRegistry::add(std::unique_ptr<IModule> module) {
    if (!module || module->id().empty()) return common::Result<void>::failure(common::Error::make(common::ErrorCode::InvalidArgument, "Module and module ID must be valid"));
    const auto duplicate = std::find_if(modules_.begin(), modules_.end(), [&](const auto& existing) { return existing->id() == module->id(); });
    if (duplicate != modules_.end()) return common::Result<void>::failure(common::Error::make(common::ErrorCode::AlreadyExists, "Duplicate module ID: " + std::string(module->id())));
    if (initialized_count_ != 0) return common::Result<void>::failure(common::Error::make(common::ErrorCode::InvalidState, "Cannot add modules after initialization has started"));
    modules_.push_back(std::move(module)); return common::Result<void>::success();
}
common::Result<void> ModuleRegistry::initialize_all() {
    if (initialized_count_ != 0) return common::Result<void>::failure(common::Error::make(common::ErrorCode::InvalidState, "Module registry is already initialized"));
    for (auto& module : modules_) {
        auto result = module->initialize();
        if (!result) { shutdown_all(); return result; }
        ++initialized_count_;
    }
    return common::Result<void>::success();
}
void ModuleRegistry::shutdown_all() noexcept { while (initialized_count_ > 0) { --initialized_count_; modules_[initialized_count_]->shutdown(); } }
std::size_t ModuleRegistry::size() const noexcept { return modules_.size(); }
}
