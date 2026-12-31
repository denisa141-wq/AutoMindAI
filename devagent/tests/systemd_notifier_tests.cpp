#include "automindai/systemd_notifier.hpp"

#include <cassert>
#include <chrono>
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <string_view>

#include "test_temp_directory.hpp"
#if defined(__linux__)
#include <cerrno>
#include <cstring>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#endif

int main() {
#if defined(__linux__)
    const char* const previous_socket = std::getenv("NOTIFY_SOCKET");
    const std::string saved_socket = previous_socket == nullptr ? "" : previous_socket;
    const bool had_socket = previous_socket != nullptr;
    const char* const previous_usec = std::getenv("WATCHDOG_USEC");
    const std::string saved_usec = previous_usec == nullptr ? "" : previous_usec;
    const bool had_usec = previous_usec != nullptr;
    const char* const previous_pid = std::getenv("WATCHDOG_PID");
    const std::string saved_pid = previous_pid == nullptr ? "" : previous_pid;
    const bool had_pid = previous_pid != nullptr;

    const auto socket_path = automindai::test_support::unique_temp_path(
        "automindai-systemd-notify.sock");
    std::filesystem::remove(socket_path);

    const int listener = ::socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    assert(listener >= 0);
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    const auto path = socket_path.string();
    assert(path.size() < sizeof(address.sun_path));
    std::memcpy(address.sun_path, path.c_str(), path.size() + 1U);
    assert(::bind(listener, reinterpret_cast<const sockaddr*>(&address),
                  static_cast<socklen_t>(offsetof(sockaddr_un, sun_path) +
                                         path.size() + 1U)) == 0);

    assert(::setenv("NOTIFY_SOCKET", path.c_str(), 1) == 0);
    assert(automindai::SystemdNotifier::notify("READY=1"));
    pollfd ready_poll{listener, POLLIN, 0};
    assert(::poll(&ready_poll, 1, 1000) == 1);
    char message[64]{};
    const auto received = ::recv(listener, message, sizeof(message), 0);
    assert(received == 7);
    assert(std::string(message, static_cast<std::size_t>(received)) == "READY=1");

    const std::string abstract_name =
        "@automindai-systemd-" + std::to_string(::getpid());
    const int abstract_listener = ::socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    assert(abstract_listener >= 0);
    sockaddr_un abstract_address{};
    abstract_address.sun_family = AF_UNIX;
    abstract_address.sun_path[0] = '\0';
    std::memcpy(abstract_address.sun_path + 1, abstract_name.data() + 1,
                abstract_name.size() - 1U);
    assert(::bind(abstract_listener,
                  reinterpret_cast<const sockaddr*>(&abstract_address),
                  static_cast<socklen_t>(offsetof(sockaddr_un, sun_path) +
                                         abstract_name.size())) == 0);
    assert(::setenv("NOTIFY_SOCKET", abstract_name.c_str(), 1) == 0);
    assert(automindai::SystemdNotifier::notify("READY=2"));
    pollfd abstract_poll{abstract_listener, POLLIN, 0};
    assert(::poll(&abstract_poll, 1, 1000) == 1);
    const auto abstract_received = ::recv(
        abstract_listener, message, sizeof(message), 0);
    assert(abstract_received == 7);
    assert(std::string(message, static_cast<std::size_t>(abstract_received)) == "READY=2");
    ::close(abstract_listener);
    assert(::setenv("NOTIFY_SOCKET", path.c_str(), 1) == 0);

    const std::string malformed_state("READY=1\0BAD", 11);
    assert(!automindai::SystemdNotifier::notify(
        std::string_view(malformed_state.data(), malformed_state.size())));

    const auto missing_socket = socket_path.string() + ".missing";
    assert(::setenv("NOTIFY_SOCKET", missing_socket.c_str(), 1) == 0);
    assert(!automindai::SystemdNotifier::notify("READY=1"));
    assert(::setenv("NOTIFY_SOCKET", path.c_str(), 1) == 0);

    assert(::setenv("WATCHDOG_USEC", "30000000", 1) == 0);
    const auto interval = automindai::SystemdNotifier::watchdog_interval();
    assert(interval && *interval == std::chrono::seconds(15));

    const auto pid = std::to_string(::getpid());
    assert(::setenv("WATCHDOG_PID", pid.c_str(), 1) == 0);
    assert(automindai::SystemdNotifier::watchdog_interval());

    assert(::setenv("WATCHDOG_PID", "1", 1) == 0);
    assert(!automindai::SystemdNotifier::watchdog_interval());

    assert(::setenv("WATCHDOG_PID", pid.c_str(), 1) == 0);
    assert(::setenv("WATCHDOG_USEC", "invalid", 1) == 0);
    assert(!automindai::SystemdNotifier::watchdog_interval());

    assert(::setenv("WATCHDOG_USEC", "1000", 1) == 0);
    const auto short_interval = automindai::SystemdNotifier::watchdog_interval();
    assert(short_interval && *short_interval == std::chrono::microseconds(500));

    ::close(listener);
    std::filesystem::remove(socket_path);
    if (had_socket) {
        (void)::setenv("NOTIFY_SOCKET", saved_socket.c_str(), 1);
    } else {
        (void)::unsetenv("NOTIFY_SOCKET");
    }
    if (had_usec) {
        (void)::setenv("WATCHDOG_USEC", saved_usec.c_str(), 1);
    } else {
        (void)::unsetenv("WATCHDOG_USEC");
    }
    if (had_pid) {
        (void)::setenv("WATCHDOG_PID", saved_pid.c_str(), 1);
    } else {
        (void)::unsetenv("WATCHDOG_PID");
    }
#else
    assert(!automindai::SystemdNotifier::watchdog_interval());
    assert(automindai::SystemdNotifier::notify("READY=1"));
#endif
    return 0;
}
