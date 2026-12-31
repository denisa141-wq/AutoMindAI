#include "automindai/runtime_host.hpp"

#include <stdexcept>
#include <system_error>
#include <utility>

#if defined(__linux__) || defined(__APPLE__) || defined(__FreeBSD__)
#include <cerrno>
#include <cstring>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace automindai {

RuntimeHostConfig RuntimeHost::prepare_config(RuntimeHostConfig config) {
    if (config.data_directory.empty()) {
        throw std::invalid_argument("RuntimeHost data_directory must not be empty");
    }
    std::error_code error;
    auto absolute_directory = std::filesystem::absolute(config.data_directory, error);
    if (error) {
        throw std::runtime_error("Cannot resolve RuntimeHost data directory: " +
                                 error.message());
    }
    std::filesystem::create_directories(absolute_directory, error);
    if (error) {
        throw std::runtime_error("Cannot create RuntimeHost data directory: " +
                                 error.message());
    }
    config.data_directory = std::filesystem::weakly_canonical(absolute_directory, error);
    if (error) {
        config.data_directory = std::move(absolute_directory);
    }

#if defined(__linux__) || defined(__APPLE__) || defined(__FreeBSD__)
    struct stat directory_status {};
    if (::stat(config.data_directory.c_str(), &directory_status) != 0) {
        throw std::runtime_error(
            "Cannot inspect RuntimeHost data directory: " + std::string(std::strerror(errno)));
    }
    if (!S_ISDIR(directory_status.st_mode) || directory_status.st_uid != ::geteuid()) {
        throw std::invalid_argument(
            "RuntimeHost data directory must be a directory owned by the current user");
    }
    if ((directory_status.st_mode & 0777) != (S_IRWXU) &&
        ::chmod(config.data_directory.c_str(), S_IRWXU) != 0) {
        throw std::runtime_error(
            "Cannot secure RuntimeHost data directory permissions: " +
            std::string(std::strerror(errno)));
    }
#endif

    if (config.worker_pool.worker_count == 0 ||
        config.worker_pool.worker_count > 32 ||
        config.worker_pool.reserved_interactive_workers >
            config.worker_pool.worker_count) {
        throw std::invalid_argument("RuntimeHost worker pool bounds are invalid");
    }
    return config;
}

RuntimeHost::RuntimeHost(RuntimeHostConfig config, TaskExecutor executor)
    : config_(prepare_config(std::move(config))),
      telemetry_(config_.telemetry),
      monitor_(config_.resource_monitor),
      audit_log_(config_.data_directory / "audit.sqlite"),
      developer_agent_(std::make_unique<DeveloperAgent>(
          DeveloperAgent::Config{config_.data_directory / "apsds", config_.apsds_policy},
          telemetry_, monitor_)),
      executor_(std::move(executor)) {
    if (!executor_) {
        throw std::invalid_argument("RuntimeHost requires a cooperative task executor");
    }
    supervisor_ = std::make_unique<RuntimeSupervisor>(
        [this]() { return create_instance(); }, config_.supervisor);
}

RuntimeHost::~RuntimeHost() {
    request_stop();
}

RuntimeInstance RuntimeHost::create_instance() {
    auto scheduler = std::make_unique<Scheduler>(
        config_.data_directory / "scheduler.sqlite");
    auto dispatcher = std::make_unique<ResourceAwareScheduler>(
        *scheduler, telemetry_, monitor_, config_.resource_policy);

    auto service_config = config_.service;
    service_config.audit_log = &audit_log_;

    auto worker_pool = std::make_unique<RuntimeWorkerPool>(
        *scheduler, *dispatcher, executor_, config_.worker_pool, service_config);

    RuntimeInstance instance{
        std::move(scheduler),
        std::move(dispatcher),
        std::move(worker_pool)
    };
    instance.restore_after_scheduler_load = [this](std::string& error) {
        return developer_agent_->restore(error);
    };
    return instance;
}

bool RuntimeHost::run(const std::stop_token stop_token) {
    return supervisor_->run(stop_token);
}

void RuntimeHost::request_restart() noexcept {
    supervisor_->request_restart();
}

void RuntimeHost::request_stop() noexcept {
    if (supervisor_) {
        supervisor_->request_stop();
    }
}

bool RuntimeHost::enqueue(ScheduledTask task) {
    return supervisor_->enqueue(std::move(task));
}

std::optional<ScheduledTask> RuntimeHost::find(const std::string& id) const {
    return supervisor_->find(id);
}

std::vector<ScheduledTask> RuntimeHost::quarantined_tasks() const {
    return supervisor_->quarantined_tasks();
}

bool RuntimeHost::cancel_task(const std::string& id) {
    return supervisor_->cancel_task(id);
}

bool RuntimeHost::register_apsds_step_handler(
    std::string domain, std::string step_id,
    DeveloperAgent::StepHandler handler, DeveloperAgent::StepVerifier verifier) {
    return developer_agent_->register_step_handler(
        std::move(domain), std::move(step_id), std::move(handler), std::move(verifier));
}

bool RuntimeHost::submit_goal(apsds::Proposal proposal, std::string& error) {
    return developer_agent_->submit(std::move(proposal), error);
}

bool RuntimeHost::authorize_goal_step(
    const std::string& goal_id, const std::string& step_id, std::string& error) {
    return developer_agent_->authorize(goal_id, step_id, error);
}

DeveloperAgent::ExecutionResult RuntimeHost::execute_goal_step(
    const bool interactive_active, const DeveloperAgent::CancellationProbe& cancelled,
    const DeveloperAgent::PauseCheckpoint& pause_checkpoint, std::string& error) {
    return developer_agent_->execute_next(
        interactive_active, cancelled, pause_checkpoint, error);
}

std::vector<apsds::Goal> RuntimeHost::goals() const {
    return developer_agent_->goals();
}

bool RuntimeHost::healthy() const noexcept {
    return supervisor_->healthy();
}

bool RuntimeHost::watchdog_healthy() const noexcept {
    return supervisor_->watchdog_healthy();
}

RuntimeSupervisor::Status RuntimeHost::status() const {
    return supervisor_->status();
}

const std::filesystem::path& RuntimeHost::data_directory() const noexcept {
    return config_.data_directory;
}

} // namespace automindai
