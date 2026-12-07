#include "diagnostics/elm327_client.hpp"

#include <algorithm>
#include <deque>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

using namespace automind::diagnostics;

namespace {
int failures = 0;
void check(bool value, const char* expression, int line) {
    if (!value) {
        ++failures;
        std::cerr << "FAIL line " << line << ": " << expression << '\n';
    }
}
#define CHECK(...) check(static_cast<bool>((__VA_ARGS__)), #__VA_ARGS__, __LINE__)

class FakeChannel final : public IByteChannel {
public:
    explicit FakeChannel(std::vector<std::string> replies)
        : replies_(replies.begin(), replies.end()) {}

    automind::common::Result<void> write_all(std::string_view bytes) override {
        writes.emplace_back(bytes);
        if (replies_.empty()) {
            return automind::common::Result<void>::failure(
                automind::common::Error::make(automind::automind::common::ErrorCode::Io, "No scripted response"));
        }
        active_ = replies_.front();
        replies_.pop_front();
        offset_ = 0;
        return automind::common::Result<void>::success();
    }

    automind::common::Result<std::size_t> read_some(std::span<char> buffer,
                                          std::chrono::milliseconds) override {
        const auto count = std::min(buffer.size(), active_.size() - offset_);
        std::copy_n(active_.data() + offset_, count, buffer.data());
        offset_ += count;
        return automind::common::Result<std::size_t>::success(count);
    }

    void close() noexcept override { closed = true; }

    std::vector<std::string> writes;
    bool closed{false};

private:
    std::deque<std::string> replies_;
    std::string active_;
    std::size_t offset_{0};
};

void retries_stopped_response_after_prompt() {
    auto channel = std::make_shared<FakeChannel>(
        std::vector<std::string>{"STOPPED\r>", "410C1AF8\r>"});
    Elm327Settings settings;
    settings.retries = 1;
    Elm327Client client(channel, settings);
    const auto result = client.command("010C");
    CHECK(result);
    CHECK(result.value() == "410C1AF8");
    CHECK(channel->writes.size() == 2U);
}

void retries_bus_init_error_without_desynchronizing() {
    auto channel = std::make_shared<FakeChannel>(
        std::vector<std::string>{"BUS INIT ERROR\r>", "OK\r>"});
    Elm327Settings settings;
    settings.retries = 1;
    Elm327Client client(channel, settings);
    const auto result = client.command("ATSP0");
    CHECK(result);
    CHECK(result.value() == "OK");
    CHECK(channel->writes.size() == 2U);
}

void transport_timeout_does_not_retry() {
    auto channel = std::make_shared<FakeChannel>(std::vector<std::string>{""});
    Elm327Settings settings;
    settings.retries = 2;
    settings.command_timeout = std::chrono::milliseconds(10);
    Elm327Client client(channel, settings);
    const auto result = client.command("010C");
    CHECK(!result);
    CHECK(channel->writes.size() == 1U);
    const auto second = client.command("010D");
    CHECK(!second);
    CHECK(channel->writes.size() == 1U);
}
}

int main() {
    retries_stopped_response_after_prompt();
    retries_bus_init_error_without_desynchronizing();
    transport_timeout_does_not_retry();
    if (failures != 0) {
        std::cerr << failures << " ELM327 client tests failed\n";
        return 1;
    }
    std::cout << "All ELM327 client tests passed\n";
    return 0;
}
