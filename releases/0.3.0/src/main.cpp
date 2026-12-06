#include "core/application.hpp"

#include <csignal>
#include <chrono>
#include <thread>

namespace {
volatile std::sig_atomic_t stop_signal = 0;

void handle_signal(int) {
    stop_signal = 1;
}
}

int main(int argc, char** argv) {
    std::signal(SIGINT, handle_signal);
    std::signal(SIGTERM, handle_signal);

    const std::filesystem::path config_path =
        argc > 1 ? argv[1] : std::filesystem::path("config/default.ini");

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
