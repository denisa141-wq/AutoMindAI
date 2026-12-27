#pragma once

#include "automindai/runtime_service.hpp"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <shared_mutex>
#include <string>
#include <unordered_map>

namespace automindai {

// Maps an already-validated task to a registered handler type. The resolver
// must be deterministic and thread-safe because workers may call it concurrently.
class TaskHandlerRegistry final {
public:
    using Handler = RuntimeService::CooperativeTaskExecutor;
    using TaskTypeResolver =
        std::function<std::optional<std::string>(const ScheduledTask&)>;

    struct Stats {
        std::uint64_t handler_invocations{0};
        std::uint64_t unhandled_tasks{0};
        std::uint64_t resolver_failures{0};
    };

    explicit TaskHandlerRegistry(TaskTypeResolver resolver);
    TaskHandlerRegistry(const TaskHandlerRegistry&) = delete;
    TaskHandlerRegistry& operator=(const TaskHandlerRegistry&) = delete;

    // Type names are lowercase ASCII [a-z0-9._-], 1..128 characters.
    // Duplicate registrations are rejected; handlers are never replaced.
    [[nodiscard]] bool register_handler(std::string type, Handler handler);
    [[nodiscard]] bool contains(const std::string& type) const;
    [[nodiscard]] std::size_t handler_count() const;

    // The returned executor captures this registry. The registry must outlive
    // every RuntimeService/RuntimeHost using that executor.
    [[nodiscard]] RuntimeService::CooperativeTaskExecutor executor() const;
    [[nodiscard]] Stats stats() const noexcept;

private:
    [[nodiscard]] static bool valid_type(const std::string& type) noexcept;
    [[nodiscard]] bool dispatch(
        const ScheduledTask& task,
        const RuntimeService::CancellationProbe& cancelled,
        const RuntimeService::PauseCheckpoint& pause_checkpoint) const;

    TaskTypeResolver resolver_;
    mutable std::shared_mutex mutex_;
    std::unordered_map<std::string, Handler> handlers_;
    mutable std::atomic_uint64_t handler_invocations_{0};
    mutable std::atomic_uint64_t unhandled_tasks_{0};
    mutable std::atomic_uint64_t resolver_failures_{0};
};

} // namespace automindai
