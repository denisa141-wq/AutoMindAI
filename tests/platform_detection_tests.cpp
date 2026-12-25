#include "installer/platform_detection.hpp"

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

#include <cassert>

using namespace automind::installer;

int main() {
    const auto platform = detect_platform();
    const auto architecture = detect_architecture();

#if defined(_WIN32)
    assert(platform == Platform::Windows);
#elif defined(__ANDROID__)
    assert(platform == Platform::Android);
#elif defined(__APPLE__) && defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE
    assert(platform == Platform::IOS);
#elif defined(__APPLE__)
    assert(platform == Platform::MacOS);
#elif defined(__linux__)
    assert(platform == Platform::Linux);
#endif

#if defined(_M_X64) || defined(__x86_64__) || defined(__amd64__)
    assert(architecture == "x86_64");
#elif defined(_M_ARM64) || defined(__aarch64__)
    assert(architecture == "aarch64");
#elif defined(_M_IX86) || defined(__i386__)
    assert(architecture == "x86");
#elif defined(_M_ARM) || defined(__arm__)
    assert(architecture == "arm");
#else
    assert(architecture.empty());
#endif

    return 0;
}
