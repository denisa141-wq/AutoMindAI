#pragma once
#include "common/result.hpp"
#include <chrono>
#include <cstddef>
#include <memory>
#include <span>
#include <string>
#include <string_view>
namespace automind::diagnostics {
class IByteChannel {
public:
    virtual ~IByteChannel() = default;
    virtual common::Result<void> write_all(std::string_view bytes) = 0;
    virtual common::Result<std::size_t> read_some(std::span<char> buffer, std::chrono::milliseconds timeout) = 0;
    virtual void close() noexcept = 0;
};
class SerialPortChannel final : public IByteChannel {
public:
    SerialPortChannel(const SerialPortChannel&) = delete;
    SerialPortChannel& operator=(const SerialPortChannel&) = delete;
    ~SerialPortChannel() override;
    static common::Result<std::unique_ptr<SerialPortChannel>> open(const std::string& port_name, unsigned int baud_rate = 38400U);
    common::Result<void> write_all(std::string_view bytes) override;
    common::Result<std::size_t> read_some(std::span<char> buffer, std::chrono::milliseconds timeout) override;
    void close() noexcept override;
private:
#ifdef _WIN32
    explicit SerialPortChannel(void* handle);
    void* handle_{nullptr};
#else
    explicit SerialPortChannel(int file_descriptor);
    int file_descriptor_{-1};
#endif
};
} // namespace automind::diagnostics
