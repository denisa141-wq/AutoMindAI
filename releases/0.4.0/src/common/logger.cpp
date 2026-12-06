#include "common/logger.hpp"

#include <chrono>
#include <ctime>
#include <iomanip>
#include <iostream>

namespace automind::common {

void log(LogLevel level, std::string_view message) {
    const auto now = std::chrono::system_clock::to_time_t(
        std::chrono::system_clock::now());
    const char* label =
        level == LogLevel::Info ? "INFO" :
        level == LogLevel::Warning ? "WARN" : "ERROR";

    std::tm local_time{};
#ifdef _WIN32
    localtime_s(&local_time, &now);
#else
    localtime_r(&now, &local_time);
#endif

    std::clog << '[' << std::put_time(&local_time, "%Y-%m-%d %H:%M:%S")
              << "] [" << label << "] " << message << '\n';
}

} // namespace automind::common
