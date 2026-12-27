#include "automindai/systemd_notifier.hpp"

#include <charconv>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <string>

#if defined(__linux__)
#include <cstddef>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#endif

namespace automindai {
namespace {

#if defined(__linux__)
bool parse_positive_integer(const char* value, unsigned long long& parsed) noexcept {
    if (value == nullptr || *value == '\0') {
        return false;
    }
    const char* end = value;
    while (*end != '\0') {
        ++end;
    }
    const auto result = std::from_chars(value, end, parsed);
    return result.ec == std::errc{} && result.ptr == end && parsed > 0;
}
#endif

} // namespace

bool SystemdNotifier::notify(const std::string_view state) noexcept {
#if defined(__linux__)
    const char* const notify_socket = std::getenv("NOTIFY_SOCKET");
    if (notify_socket == nullptr || *notify_socket == '\0') {
        return true;
    }
    if (state.empty() || state.size() > 4096 ||
        state.find('\0') != std::string_view::npos) {
        return false;
    }

    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    const std::string_view path(notify_socket);
    const bool abstract_socket = path.front() == '@';
    const std::size_t path_size = path.size() - (abstract_socket ? 1U : 0U);
    if (path_size == 0 || path_size >= sizeof(address.sun_path)) {
        return false;
    }
    if (abstract_socket) {
        address.sun_path[0] = '\0';
        std::memcpy(address.sun_path + 1, path.data() + 1, path_size);
    } else {
        std::memcpy(address.sun_path, path.data(), path_size);
        address.sun_path[path_size] = '\0';
    }

    const int socket_fd = ::socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    if (socket_fd < 0) {
        return false;
    }
    const auto address_length = static_cast<socklen_t>(
        offsetof(sockaddr_un, sun_path) + path_size + 1U);
    const auto sent = ::sendto(
        socket_fd, state.data(), state.size(), MSG_NOSIGNAL,
        reinterpret_cast<const sockaddr*>(&address), address_length);
    const int saved_errno = errno;
    (void)::close(socket_fd);
    errno = saved_errno;
    return sent == static_cast<ssize_t>(state.size());
#else
    (void)state;
    return true;
#endif
}

std::optional<std::chrono::microseconds>
SystemdNotifier::watchdog_interval() noexcept {
#if defined(__linux__)
    const char* const watchdog_pid = std::getenv("WATCHDOG_PID");
    if (watchdog_pid != nullptr && *watchdog_pid != '\0') {
        unsigned long long pid = 0;
        if (!parse_positive_integer(watchdog_pid, pid) ||
            pid != static_cast<unsigned long long>(::getpid())) {
            return std::nullopt;
        }
    }

    unsigned long long watchdog_usec = 0;
    if (!parse_positive_integer(std::getenv("WATCHDOG_USEC"), watchdog_usec)) {
        return std::nullopt;
    }
    const auto half_interval = watchdog_usec / 2U;
    if (half_interval == 0 ||
        half_interval > static_cast<unsigned long long>(
            std::numeric_limits<std::chrono::microseconds::rep>::max())) {
        return std::nullopt;
    }
    return std::chrono::microseconds(
        static_cast<std::chrono::microseconds::rep>(half_interval));
#else
    return std::nullopt;
#endif
}

} // namespace automindai
