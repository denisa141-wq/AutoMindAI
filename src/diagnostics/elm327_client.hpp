#pragma once
#include "diagnostics/elm327.hpp"
#include "diagnostics/serial_channel.hpp"
#include <chrono>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
namespace automind::diagnostics {
struct Elm327Settings {
    std::chrono::milliseconds command_timeout{2000};
    std::chrono::milliseconds initialization_timeout{5000};
    std::chrono::milliseconds inter_byte_timeout{80};
    unsigned int retries{1U};
};
class Elm327Client {
public:
    explicit Elm327Client(std::shared_ptr<IByteChannel> channel, Elm327Settings settings = {});
    common::Result<void> initialize();
    common::Result<std::string> command(const std::string& command, std::chrono::milliseconds timeout = std::chrono::milliseconds::zero());
    common::Result<LiveParameter> read_pid(std::uint8_t pid);
    // Discovers standard Mode 01 PIDs advertised by the first responding ECU.
    common::Result<std::vector<std::uint8_t>> read_supported_pids();
    common::Result<std::vector<DiagnosticTroubleCode>> read_dtcs();
    void close() noexcept;
private:
    common::Result<std::string> transact(const std::string& command, std::chrono::milliseconds timeout);
    common::Result<std::string> transact_with_retry(const std::string& command, std::chrono::milliseconds timeout);
    static bool valid_command(const std::string& command);
    std::shared_ptr<IByteChannel> channel_;
    Elm327Settings settings_;
    std::mutex mutex_;
    bool initialized_{false};
    bool desynchronized_{false};
};
} // namespace automind::diagnostics
