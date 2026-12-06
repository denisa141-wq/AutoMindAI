#include "core/application.hpp"
#include "core/config.hpp"

#include <csignal>
#include <chrono>
#include <iostream>
#include <thread>
#include <atomic>

#ifndef AUTOMINDAI_VERSION
#error "AUTOMINDAI_VERSION must be provided by the build system"
#endif

namespace {
volatile std::sig_atomic_t stop_signal = 0;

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
              << "  --config FILE      Use a specific INI configuration\n"
              << "\nWithout a command, the application starts and waits for Ctrl+C.\n";
}
}

int main(int argc, char** argv) {
    std::filesystem::path config_path = "config/default.ini";
    bool check_config = false;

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

    if (check_config) {
        auto config = automind::core::Config::load(config_path);
        if (!config) {
            std::cerr << "Configuration error: " << config.error().message << '\n';
            return 1;
        }
        auto validation = config.value().validate();
        if (!validation) {
            std::cerr << "Configuration error: " << validation.error().message << '\n';
            return 1;
        }
        std::cout << "Configuration is valid: " << config_path.string() << '\n';
        return 0;
    }

    std::signal(SIGINT, handle_signal);
    std::signal(SIGTERM, handle_signal);

    automind::core::Application app("AutoMindAI", config_path);
    std::atomic<bool> stop_watcher{false};
    std::thread signal_watcher([&app, &stop_watcher] {
        while (!stop_watcher.load(std::memory_order_relaxed)) {
            if (stop_signal != 0) {
                app.request_stop();
                return;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    });

    const int result = app.run();
    stop_watcher.store(true, std::memory_order_relaxed);
    if (signal_watcher.joinable()) {
        signal_watcher.join();
    }
    return result;
}
