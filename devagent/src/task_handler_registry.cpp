#include "automindai/task_handler_registry.hpp"

#include <mutex>
#include <stdexcept>
#include <utility>

namespace automindai {

TaskHandlerRegistry::TaskHandlerRegistry(TaskTypeResolver resolver)
    : resolver_(std::move(resolver)) {
    if (!resolver_) {
        throw std::invalid_argument("TaskHandlerRegistry requires a task type resolver");
    }
}

bool TaskHandlerRegistry::valid_type(const std::string& type) noexcept {
    if (type.empty() || type.size() > 128) {
        return false;
    }
    for (std::size_t index = 0; index < type.size(); ++index) {
        const auto character = static_cast<unsigned char>(type[index]);
        const bool lower = character >= 'a' && character <= 'z';
        const bool digit = character >= '0' && character <= '9';
        const bool punctuation = character == '.' || character == '_' || character == '-';
        if (!lower && !digit && !punctuation) {
            return false;
        }
    }
    const auto first = static_cast<unsigned char>(type.front());
    return (first >= 'a' && first <= 'z') || (first >= '0' && first <= '9');
}

bool TaskHandlerRegistry::register_handler(std::string type, Handler handler) {
    if (!valid_type(type) || !handler) {
        return false;
    }
    std::unique_lock lock(mutex_);
    return handlers_.emplace(std::move(type), std::move(handler)).second;
}

bool TaskHandlerRegistry::contains(const std::string& type) const {
    if (!valid_type(type)) {
        return false;
    }
    std::shared_lock lock(mutex_);
    return handlers_.find(type) != handlers_.end();
}

std::size_t TaskHandlerRegistry::handler_count() const {
    std::shared_lock lock(mutex_);
    return handlers_.size();
}

RuntimeService::CooperativeTaskExecutor TaskHandlerRegistry::executor() const {
    return [this](const ScheduledTask& task,
                  const RuntimeService::CancellationProbe& cancelled,
                  const RuntimeService::PauseCheckpoint& pause_checkpoint) {
        return dispatch(task, cancelled, pause_checkpoint);
    };
}

TaskHandlerRegistry::Stats TaskHandlerRegistry::stats() const noexcept {
    return Stats{
        handler_invocations_.load(std::memory_order_relaxed),
        unhandled_tasks_.load(std::memory_order_relaxed),
        resolver_failures_.load(std::memory_order_relaxed)
    };
}

bool TaskHandlerRegistry::dispatch(
    const ScheduledTask& task,
    const RuntimeService::CancellationProbe& cancelled,
    const RuntimeService::PauseCheckpoint& pause_checkpoint) const {
    if (cancelled) {
        try {
            if (cancelled()) {
                return false;
            }
        } catch (...) {
            return false;
        }
    }

    std::optional<std::string> type;
    try {
        type = resolver_(task);
    } catch (...) {
        resolver_failures_.fetch_add(1, std::memory_order_relaxed);
        return false;
    }

    if (!type || !valid_type(*type)) {
        unhandled_tasks_.fetch_add(1, std::memory_order_relaxed);
        return false;
    }

    Handler handler;
    {
        std::shared_lock lock(mutex_);
        const auto it = handlers_.find(*type);
        if (it == handlers_.end()) {
            unhandled_tasks_.fetch_add(1, std::memory_order_relaxed);
            return false;
        }
        handler = it->second;
    }

    handler_invocations_.fetch_add(1, std::memory_order_relaxed);
    return handler(task, cancelled, pause_checkpoint);
}

} // namespace automindai
