#include "modules/module_registry.hpp"
#include "common/error.hpp"

#include <algorithm>
#include <exception>
#include <string>

namespace automind::modules {

common::Result<void> ModuleRegistry::add(std::unique_ptr<IModule> module) {
    if (started_) {
        return common::Result<void>::failure(common::Error::make(
            common::ErrorCode::InvalidState,
            "Cannot add modules after initialization has started"));
    }

    if (!module || module->id().empty()) {
        return common::Result<void>::failure(common::Error::make(
            common::ErrorCode::InvalidArgument,
            "Module and module ID must be valid"));
    }

    const auto duplicate = std::find_if(
        modules_.begin(), modules_.end(),
        [&](const auto& existing) { return existing->id() == module->id(); });

    if (duplicate != modules_.end()) {
        return common::Result<void>::failure(common::Error::make(
            common::ErrorCode::AlreadyExists,
            "Duplicate module ID: " + std::string(module->id())));
    }

    modules_.push_back(std::move(module));
    return common::Result<void>::success();
}

common::Result<void> ModuleRegistry::initialize_all() {
    if (started_) {
        return common::Result<void>::failure(common::Error::make(
            common::ErrorCode::InvalidState,
            "Module registry initialization may only run once"));
    }

    started_ = true;

    for (auto& module : modules_) {
        common::Result<void> result =
            common::Result<void>::failure(common::Error::make(
                common::ErrorCode::Internal, "Module initialization failed"));

        try {
            result = module->initialize();
        } catch (const std::exception& exception) {
            result = common::Result<void>::failure(common::Error::make(
                common::ErrorCode::Internal,
                "Module '" + std::string(module->id()) +
                    "' threw exception: " + exception.what()));
        } catch (...) {
            result = common::Result<void>::failure(common::Error::make(
                common::ErrorCode::Internal,
                "Module '" + std::string(module->id()) +
                    "' threw an unknown exception"));
        }

        if (!result) {
            shutdown_all();
            return result;
        }

        ++initialized_count_;
    }

    return common::Result<void>::success();
}

void ModuleRegistry::shutdown_all() noexcept {
    while (initialized_count_ > 0) {
        --initialized_count_;
        modules_[initialized_count_]->shutdown();
    }
}

std::size_t ModuleRegistry::size() const noexcept {
    return modules_.size();
}

bool ModuleRegistry::started() const noexcept {
    return started_;
}

} // namespace automind::modules
