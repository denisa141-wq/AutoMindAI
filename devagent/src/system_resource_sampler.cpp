#include "automindai/system_resource_sampler.hpp"

#include <filesystem>
#include <fstream>
#include <limits>
#include <string>
#include <system_error>
#include <utility>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif defined(__linux__)
#include <sstream>
#endif

namespace automindai {

SystemResourceSampler::SystemResourceSampler(SystemResourceSamplerConfig config)
    : config_(std::move(config)) {}

std::optional<SystemResourceSampler::CpuCounters>
SystemResourceSampler::read_cpu_counters() {
#if defined(_WIN32)
    FILETIME idle_time{}, kernel_time{}, user_time{};
    if (GetSystemTimes(&idle_time, &kernel_time, &user_time) == 0) {
        return std::nullopt;
    }
    ULARGE_INTEGER idle{}, kernel{}, user{};
    idle.LowPart = idle_time.dwLowDateTime;
    idle.HighPart = idle_time.dwHighDateTime;
    kernel.LowPart = kernel_time.dwLowDateTime;
    kernel.HighPart = kernel_time.dwHighDateTime;
    user.LowPart = user_time.dwLowDateTime;
    user.HighPart = user_time.dwHighDateTime;
    const std::uint64_t total = kernel.QuadPart + user.QuadPart;
    if (total < idle.QuadPart) {
        return std::nullopt;
    }
    return CpuCounters{idle.QuadPart, total};
#elif defined(__linux__)
    std::ifstream input("/proc/stat");
    std::string label;
    std::uint64_t user = 0, nice = 0, system = 0, idle = 0;
    std::uint64_t iowait = 0, irq = 0, softirq = 0, steal = 0;
    if (!(input >> label >> user >> nice >> system >> idle >> iowait >>
          irq >> softirq >> steal) || label != "cpu") {
        return std::nullopt;
    }
    const std::uint64_t total =
        user + nice + system + idle + iowait + irq + softirq + steal;
    const std::uint64_t idle_total = idle + iowait;
    if (total < idle_total) {
        return std::nullopt;
    }
    return CpuCounters{idle_total, total};
#else
    return std::nullopt;
#endif
}

std::optional<double> SystemResourceSampler::read_memory_usage_percent() {
#if defined(_WIN32)
    MEMORYSTATUSEX status{};
    status.dwLength = sizeof(status);
    if (GlobalMemoryStatusEx(&status) == 0 || status.ullTotalPhys == 0) {
        return std::nullopt;
    }
    const double used = static_cast<double>(status.ullTotalPhys -
                                            status.ullAvailPhys);
    return used * 100.0 / static_cast<double>(status.ullTotalPhys);
#elif defined(__linux__)
    std::ifstream input("/proc/meminfo");
    std::string key;
    std::uint64_t value = 0;
    std::string unit;
    std::uint64_t total_kib = 0;
    std::uint64_t available_kib = 0;
    while (input >> key >> value >> unit) {
        if (key == "MemTotal:") {
            total_kib = value;
        } else if (key == "MemAvailable:") {
            available_kib = value;
        }
        if (total_kib != 0 && available_kib != 0) {
            break;
        }
    }
    if (!input.eof() && input.fail()) {
        return std::nullopt;
    }
    if (total_kib == 0 || available_kib > total_kib) {
        return std::nullopt;
    }
    const double used = static_cast<double>(total_kib - available_kib);
    return used * 100.0 / static_cast<double>(total_kib);
#else
    return std::nullopt;
#endif
}

std::optional<ResourceTelemetry> SystemResourceSampler::sample(
    const bool interactive_workload_active) {
    std::lock_guard lock(mutex_);

    const auto memory_usage = read_memory_usage_percent();
    if (!memory_usage) {
        return std::nullopt;
    }

    std::error_code error;
    const auto disk = std::filesystem::space(config_.monitored_path, error);
    if (error || disk.capacity == 0 || disk.available > disk.capacity) {
        return std::nullopt;
    }
    const double disk_free =
        static_cast<double>(disk.available) * 100.0 /
        static_cast<double>(disk.capacity);

    const auto cpu = read_cpu_counters();
    if (!cpu) {
        return std::nullopt;
    }
    if (!previous_cpu_) {
        previous_cpu_ = cpu;
        return std::nullopt;
    }

    if (cpu->total <= previous_cpu_->total ||
        cpu->idle < previous_cpu_->idle) {
        previous_cpu_ = cpu;
        return std::nullopt;
    }

    const std::uint64_t total_delta = cpu->total - previous_cpu_->total;
    const std::uint64_t idle_delta = cpu->idle - previous_cpu_->idle;
    previous_cpu_ = cpu;
    if (total_delta == 0 || idle_delta > total_delta) {
        return std::nullopt;
    }

    const double cpu_usage =
        static_cast<double>(total_delta - idle_delta) * 100.0 /
        static_cast<double>(total_delta);

    ResourceTelemetry telemetry;
    telemetry.cpu_usage_percent = cpu_usage;
    telemetry.memory_usage_percent = *memory_usage;
    telemetry.disk_free_percent = disk_free;
    telemetry.gpu_usage_percent = std::nullopt;
    telemetry.interactive_workload_active = interactive_workload_active;
    return telemetry;
}

} // namespace automindai
