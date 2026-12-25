#include "installer/platform_detection.hpp"

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

namespace automind::installer {

Platform detect_platform() noexcept {
#if defined(__ANDROID__)
    return Platform::Android;
#elif defined(_WIN32)
    return Platform::Windows;
#elif defined(__APPLE__) && defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE
    return Platform::IOS;
#elif defined(__APPLE__)
    return Platform::MacOS;
#elif defined(__linux__)
    return Platform::Linux;
#else
    return Platform::Unknown;
#endif
}

std::string detect_architecture() {
#if defined(_M_X64) || defined(__x86_64__) || defined(__amd64__)
    return "x86_64";
#elif defined(_M_ARM64) || defined(__aarch64__)
    return "aarch64";
#elif defined(_M_IX86) || defined(__i386__)
    return "x86";
#elif defined(_M_ARM) || defined(__arm__)
    return "arm";
#else
    return {};
#endif
}

} // namespace automind::installer
