#include "modules/module_registry.hpp"
#include "common/error.hpp"

#include <algorithm>
#include <exception>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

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

common::Result<std::vector<std::size_t>>
ModuleRegistry::resolve_initialization_order() const {
    std::unordered_map<std::string, std::size_t> indices;
    indices.reserve(modules_.size());

    for (std::size_t i = 0; i < modules_.size(); ++i) {
        indices.emplace(std::string(modules_[i]->id()), i);
    }

    // 0 = unseen, 1 = visiting, 2 = resolved.
    std::vector<unsigned char> states(modules_.size(), 0);
    std::vector<std::size_t> order;
    order.reserve(modules_.size());

    const auto visit = [&](const auto& self, std::size_t index)
        -> common::Result<void> {
        if (states[index] == 2) {
            return common::Result<void>::success();
        }
        if (states[index] == 1) {
            return common::Result<void>::failure(common::Error::make(
                common::ErrorCode::InvalidArgument,
                "Circular module dependency detected at '" +
                    std::string(modules_[index]->id()) + "'"));
        }

        states[index] = 1;
        std::vector<std::string> required;
        try {
            required = modules_[index]->dependencies();
        } catch (const std::exception& exception) {
            return common::Result<void>::failure(common::Error::make(
                common::ErrorCode::Internal,
                "Reading dependencies for module '" +
                    std::string(modules_[index]->id()) +
                    "' failed: " + exception.what()));
        } catch (...) {
            return common::Result<void>::failure(common::Error::make(
                common::ErrorCode::Internal,
                "Reading dependencies for module '" +
                    std::string(modules_[index]->id()) +
                    "' failed with an unknown exception"));
        }

        for (const auto& dependency : required) {
            const auto found = indices.find(dependency);
            if (found == indices.end()) {
                return common::Result<void>::failure(common::Error::make(
                    common::ErrorCode::NotFound,
                    "Module '" + std::string(modules_[index]->id()) +
                        "' requires missing module '" + dependency + "'"));
            }

            auto dependency_result = self(self, found->second);
            if (!dependency_result) {
                return dependency_result;
            }
        }

        states[index] = 2;
        order.push_back(index);
        return common::Result<void>::success();
    };

    for (std::size_t i = 0; i < modules_.size(); ++i) {
        auto result = visit(visit, i);
        if (!result) {
            return common::Result<std::vector<std::size_t>>::failure(
                result.error());
        }
    }

    return common::Result<std::vector<std::size_t>>::success(
        std::move(order));
}

common::Result<void> ModuleRegistry::initialize_all() {
    if (started_) {
        return common::Result<void>::failure(common::Error::make(
            common::ErrorCode::InvalidState,
            "Module registry initialization may only run once"));
    }

    started_ = true;

    auto resolved = resolve_initialization_order();
    if (!resolved) {
        return common::Result<void>::failure(resolved.error());
    }
    initialization_order_ = std::move(resolved).value();

    for (const auto index : initialization_order_) {
        auto& module = modules_[index];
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
        const auto index = initialization_order_[initialized_count_];
        modules_[index]->shutdown();
    }
}

std::size_t ModuleRegistry::size() const noexcept {
    return modules_.size();
}

bool ModuleRegistry::started() const noexcept {
    return started_;
}

} // namespace automind::modules
