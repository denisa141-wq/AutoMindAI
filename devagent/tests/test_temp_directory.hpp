#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>

#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif

namespace automindai::test_support {

/**
 * Return a unique path for one test invocation.
 *
 * Test binaries are routinely launched by parallel CTest workers, separate
 * CI jobs, and independent developer-agent worktrees. A fixed name under the
 * system temp directory lets one process delete another process's fixtures.
 * PID + monotonic clock + per-process sequence avoids that shared namespace.
 */
inline std::filesystem::path unique_temp_path(std::string_view label) {
    static std::atomic<std::uint64_t> sequence{0};
#ifdef _WIN32
    const auto process_id = static_cast<std::uint64_t>(_getpid());
#else
    const auto process_id = static_cast<std::uint64_t>(::getpid());
#endif
    const auto tick = static_cast<std::uint64_t>(
        std::chrono::steady_clock::now().time_since_epoch().count());
    const auto serial = sequence.fetch_add(1, std::memory_order_relaxed);
    const std::filesystem::path requested{std::string(label)};
    auto stem = requested.stem().string();
    if (stem.empty()) stem = "automindai-test";
    const auto name = stem + "-" + std::to_string(process_id) + "-" +
        std::to_string(tick) + "-" + std::to_string(serial) +
        requested.extension().string();
    return std::filesystem::temp_directory_path() / name;
}

} // namespace automindai::test_support
