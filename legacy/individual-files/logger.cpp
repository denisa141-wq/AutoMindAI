#include "common/logger.hpp"
#include <chrono>
#include <ctime>
#include <iomanip>
#include <iostream>

namespace automind::common {
void log(LogLevel level, std::string_view message) {
    const auto now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    const char* label = level == LogLevel::Info ? "INFO" : level == LogLevel::Warning ? "WARN" : "ERROR";
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &now);
#else
    localtime_r(&now, &tm);
#endif
    std::clog << '[' << std::put_time(&tm, "%Y-%m-%d %H:%M:%S") << "] [" << label << "] " << message << '\n';
}
}
