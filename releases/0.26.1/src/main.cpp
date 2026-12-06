#include "core/application.hpp"
#include "core/config.hpp"
#include "core/assistant_profile.hpp"
#include "diagnostics/obd2.hpp"

#include <csignal>
#include <chrono>
#include <charconv>
#include <cstdint>
#include <iostream>
#include <thread>
#include <system_error>

#if defined(_WIN32)
#define NOMINMAX
#include <windows.h>
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#endif

#ifndef AUTOMINDAI_VERSION
#error "AUTOMINDAI_VERSION must be provided by the build system"
#endif

namespace {
volatile std::sig_atomic_t stop_signal = 0;

std::filesystem::path executable_path_fallback(const char* argv0) {
    std::error_code error;
    auto path = std::filesystem::absolute(
        argv0 != nullptr ? std::filesystem::path(argv0) : std::filesystem::path{}, error);
    return error ? std::filesystem::current_path() : path;
}

std::filesystem::path executable_path(const char* argv0) {
#if defined(_WIN32)
    std::wstring buffer(32768, L'\0');
    const DWORD length = GetModuleFileNameW(nullptr, buffer.data(),
                                            static_cast<DWORD>(buffer.size()));
    if (length > 0 && length < buffer.size()) {
        buffer.resize(length);
        return std::filesystem::path(buffer);
    }
#elif defined(__APPLE__)
    std::uint32_t size = 0;
    (void)_NSGetExecutablePath(nullptr, &size);
    if (size > 0) {
        std::string buffer(size, '\0');
        if (_NSGetExecutablePath(buffer.data(), &size) == 0) {
            std::error_code error;
            auto resolved = std::filesystem::weakly_canonical(buffer, error);
            if (!error) return resolved;
        }
    }
#elif defined(__linux__)
    std::error_code error;
    auto resolved = std::filesystem::read_symlink("/proc/self/exe", error);
    if (!error && !resolved.empty()) return resolved;
#endif
    return executable_path_fallback(argv0);
}

void handle_signal(int) {
    stop_signal = 1;
}

void print_help() {
    std::cout << "AutoMindAI " << AUTOMINDAI_VERSION << "\n"
              << "Usage: automindai [options] [config.ini]\n\n"
              << "Options:\n"
              << "  --help             Show this help\n"
              << "  --version          Show version\n"
              << "  --check-config     Validate the selected configuration\n"
              << "  --assistant-profile Show the configured assistant profile\n"
              << "  --decode-dtc HEX    Decode a raw two-byte OBD-II DTC (example: 0301)\n"
              << "  --config FILE      Use a specific INI configuration\n"
              << "\nWithout a command, the application starts and waits for Ctrl+C.\n";
}
}

int main(int argc, char** argv) {
    const auto executable = executable_path(argc > 0 ? argv[0] : nullptr);
    std::filesystem::path config_path = executable.parent_path() / "config" / "default.ini";
    bool check_config = false;
    bool show_assistant_profile = false;
    std::string dtc_hex;
    bool dtc_requested = false;

    for (int i = 1; i < argc; ++i) {
        const std::string argument = argv[i];
        if (argument == "--help" || argument == "-h") {
            print_help();
            return 0;
        }
        if (argument == "--version") {
            std::cout << AUTOMINDAI_VERSION << '\n';
            return 0;
        }
        if (argument == "--check-config") {
            check_config = true;
            continue;
        }
        if (argument == "--assistant-profile") {
            show_assistant_profile = true;
            continue;
        }
        if (argument == "--decode-dtc") {
            dtc_requested = true;
            if (i + 1 >= argc) {
                std::cerr << "--decode-dtc requires exactly four hexadecimal characters\n";
                return 2;
            }
            dtc_hex = argv[++i];
            continue;
        }
        if (argument == "--config") {
            if (i + 1 >= argc) {
                std::cerr << "--config requires a file path\n";
                return 2;
            }
            config_path = argv[++i];
            continue;
        }
        if (!argument.empty() && argument[0] == '-') {
            std::cerr << "Unknown option: " << argument << "\n";
            return 2;
        }
        config_path = argument; // Backward-compatible positional config path.
    }

    if (dtc_requested) {
        if (dtc_hex.size() != 4) {
            std::cerr << "DTC must be exactly four hexadecimal characters, e.g. 0301\n";
            return 2;
        }
        unsigned raw = 0;
        const auto parsed = std::from_chars(dtc_hex.data(), dtc_hex.data() + dtc_hex.size(), raw, 16);
        if (parsed.ec != std::errc{} || parsed.ptr != dtc_hex.data() + dtc_hex.size() || raw > 0xFFFFU) {
            std::cerr << "Invalid hexadecimal DTC: " << dtc_hex << '\n';
            return 2;
        }
        auto decoded = automind::diagnostics::decode_dtc(
            static_cast<std::uint8_t>((raw >> 8U) & 0xFFU),
            static_cast<std::uint8_t>(raw & 0xFFU));
        if (!decoded) {
            std::cerr << decoded.error().message << '\n';
            return 1;
        }
        if (!decoded.value()) {
            std::cout << "No DTC (padding value 0000)\n";
        } else {
            std::cout << decoded.value()->code << '\n';
        }
        return 0;
    }

    if (check_config || show_assistant_profile) {
        auto config = automind::core::Config::load(config_path);
        if (!config) {
            std::cerr << "Configuration error: " << config.error().message << '\n';
            return 1;
        }
        auto config_validation = config.value().validate();
        if (!config_validation) {
            std::cerr << "Configuration error: " << config_validation.error().message << '\n';
            return 1;
        }
        auto assistant_profile = automind::core::AssistantProfile::from_config(config.value());
        if (!assistant_profile) {
            std::cerr << "Assistant profile error: " << assistant_profile.error().message << '\n';
            return 1;
        }
        std::cout << "Configuration is valid: " << config_path.string() << '\n';
        if (show_assistant_profile) {
            const auto& p = assistant_profile.value();
            std::cout << "Assistant: " << p.name << '\n'
                      << "Language: " << p.language << '\n'
                      << "Avatar: " << p.avatar_gender << " / " << p.avatar_style << '\n'
                      << "Voice: " << p.voice_id << " / " << p.voice_style << '\n'
                      << "Communication: " << p.communication_style << '\n'
                      << "Speech enabled: " << (p.speech_enabled ? "yes" : "no") << '\n';
        }
        return 0;
    }

    std::signal(SIGINT, handle_signal);
    std::signal(SIGTERM, handle_signal);

    automind::core::Application app("AutoMindAI", config_path);
    std::jthread signal_watcher([&app](std::stop_token token) {
        while (!token.stop_requested()) {
            if (stop_signal != 0) {
                app.request_stop();
                return;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    });

    const int result = app.run();
    signal_watcher.request_stop();
    return result;
}
