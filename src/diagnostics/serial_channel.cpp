#include "diagnostics/serial_channel.hpp"
#include "common/error.hpp"
#include <algorithm>
#include <cerrno>
#include <cstring>
#include <string>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <poll.h>
#include <termios.h>
#include <unistd.h>
#endif
namespace automind::diagnostics {
namespace {
common::Error io_error(std::string message) { return common::Error::make(common::ErrorCode::Io, std::move(message)); }
#ifndef _WIN32
speed_t to_speed(unsigned int baud) {
    switch (baud) { case 9600: return B9600; case 19200: return B19200; case 38400: return B38400; case 57600: return B57600; case 115200: return B115200; default: return 0; }
}
#else
DWORD to_speed(unsigned int baud) {
    switch (baud) { case 9600: case 19200: case 38400: case 57600: case 115200: return static_cast<DWORD>(baud); default: return 0; }
}
#endif
}
#ifdef _WIN32
SerialPortChannel::SerialPortChannel(void* handle) : handle_(handle) {}
#else
SerialPortChannel::SerialPortChannel(int fd) : file_descriptor_(fd) {}
#endif
SerialPortChannel::~SerialPortChannel() { close(); }
common::Result<std::unique_ptr<SerialPortChannel>> SerialPortChannel::open(const std::string& name, unsigned int baud) {
    if (name.empty()) return common::Result<std::unique_ptr<SerialPortChannel>>::failure(common::Error::make(common::ErrorCode::InvalidArgument, "Serial port name is empty"));
#ifdef _WIN32
    const DWORD speed = to_speed(baud);
    if (speed == 0) return common::Result<std::unique_ptr<SerialPortChannel>>::failure(common::Error::make(common::ErrorCode::InvalidArgument, "Unsupported serial baud rate"));
    std::string device = name;
    if (device.rfind("\\\\.\\", 0) != 0) device = "\\\\.\\" + device;
    HANDLE h = CreateFileA(device.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return common::Result<std::unique_ptr<SerialPortChannel>>::failure(io_error("Cannot open serial port (Win32 error " + std::to_string(GetLastError()) + ")"));
    DCB dcb{}; dcb.DCBlength = sizeof(dcb);
    if (!GetCommState(h, &dcb)) { auto e=GetLastError(); CloseHandle(h); return common::Result<std::unique_ptr<SerialPortChannel>>::failure(io_error("GetCommState failed (Win32 error " + std::to_string(e) + ")")); }
    dcb.BaudRate=speed; dcb.ByteSize=8; dcb.Parity=NOPARITY; dcb.StopBits=ONESTOPBIT; dcb.fDtrControl=DTR_CONTROL_ENABLE; dcb.fRtsControl=RTS_CONTROL_ENABLE; dcb.fOutxCtsFlow=FALSE; dcb.fOutxDsrFlow=FALSE; dcb.fInX=FALSE; dcb.fOutX=FALSE;
    if (!SetCommState(h,&dcb)) { auto e=GetLastError(); CloseHandle(h); return common::Result<std::unique_ptr<SerialPortChannel>>::failure(io_error("SetCommState failed (Win32 error " + std::to_string(e) + ")")); }
    COMMTIMEOUTS t{}; t.ReadIntervalTimeout=MAXDWORD; t.WriteTotalTimeoutConstant=2000;
    if (!SetCommTimeouts(h,&t)) { auto e=GetLastError(); CloseHandle(h); return common::Result<std::unique_ptr<SerialPortChannel>>::failure(io_error("SetCommTimeouts failed (Win32 error " + std::to_string(e) + ")")); }
    PurgeComm(h,PURGE_RXCLEAR|PURGE_TXCLEAR);
    return common::Result<std::unique_ptr<SerialPortChannel>>::success(std::unique_ptr<SerialPortChannel>(new SerialPortChannel(h)));
#else
    const speed_t speed=to_speed(baud);
    if (speed==0) return common::Result<std::unique_ptr<SerialPortChannel>>::failure(common::Error::make(common::ErrorCode::InvalidArgument,"Unsupported serial baud rate"));
    const int fd=::open(name.c_str(),O_RDWR|O_NOCTTY|O_NONBLOCK);
    if (fd<0) return common::Result<std::unique_ptr<SerialPortChannel>>::failure(io_error("Cannot open serial port "+name+": "+std::strerror(errno)));
    termios cfg{};
    if (tcgetattr(fd,&cfg)!=0) { auto e=std::string(std::strerror(errno)); ::close(fd); return common::Result<std::unique_ptr<SerialPortChannel>>::failure(io_error("tcgetattr failed: "+e)); }
    cfmakeraw(&cfg); cfsetispeed(&cfg,speed); cfsetospeed(&cfg,speed); cfg.c_cflag|=(CLOCAL|CREAD); cfg.c_cflag&=static_cast<tcflag_t>(~(PARENB|CSTOPB|CSIZE)); cfg.c_cflag|=CS8;
#ifdef CRTSCTS
    cfg.c_cflag&=static_cast<tcflag_t>(~CRTSCTS);
#endif
    cfg.c_cc[VMIN]=0; cfg.c_cc[VTIME]=0;
    if (tcsetattr(fd,TCSANOW,&cfg)!=0) { auto e=std::string(std::strerror(errno)); ::close(fd); return common::Result<std::unique_ptr<SerialPortChannel>>::failure(io_error("tcsetattr failed: "+e)); }
    tcflush(fd,TCIOFLUSH);
    return common::Result<std::unique_ptr<SerialPortChannel>>::success(std::unique_ptr<SerialPortChannel>(new SerialPortChannel(fd)));
#endif
}
common::Result<void> SerialPortChannel::write_all(std::string_view bytes) {
#ifdef _WIN32
    if (!handle_) return common::Result<void>::failure(io_error("Serial port is closed"));
    std::size_t pos=0; while(pos<bytes.size()) { DWORD n=0; const DWORD chunk=static_cast<DWORD>(std::min<std::size_t>(bytes.size()-pos,MAXDWORD)); if(!WriteFile(static_cast<HANDLE>(handle_),bytes.data()+pos,chunk,&n,nullptr)) return common::Result<void>::failure(io_error("Serial write failed (Win32 error "+std::to_string(GetLastError())+")")); if(n==0) return common::Result<void>::failure(io_error("Serial write returned zero bytes")); pos+=n; }
#else
    if(file_descriptor_<0) return common::Result<void>::failure(io_error("Serial port is closed"));
    std::size_t pos = 0;
    while (pos < bytes.size()) {
        const auto n = ::write(file_descriptor_, bytes.data() + pos, bytes.size() - pos);
        if (n > 0) {
            pos += static_cast<std::size_t>(n);
            continue;
        }
        if (n < 0 && errno == EINTR) continue;
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            pollfd descriptor{file_descriptor_, POLLOUT, 0};
            int ready = 0;
            do {
                ready = ::poll(&descriptor, 1, 2000);
            } while (ready < 0 && errno == EINTR);
            if (ready == 0)
                return common::Result<void>::failure(io_error("Serial write timed out"));
            if (ready < 0)
                return common::Result<void>::failure(io_error("Serial write poll failed: " + std::string(std::strerror(errno))));
            if ((descriptor.revents & (POLLERR | POLLHUP | POLLNVAL)) != 0)
                return common::Result<void>::failure(io_error("Serial device disconnected or reported an I/O error during write"));
            if ((descriptor.revents & POLLOUT) == 0)
                return common::Result<void>::failure(io_error("Serial device did not become writable"));
            continue;
        }
        if (n == 0)
            return common::Result<void>::failure(io_error("Serial write returned zero bytes"));
        return common::Result<void>::failure(io_error("Serial write failed: " + std::string(std::strerror(errno))));
    }
#endif
    return common::Result<void>::success();
}
common::Result<std::size_t> SerialPortChannel::read_some(std::span<char> buffer,std::chrono::milliseconds timeout) {
    if(buffer.empty()) return common::Result<std::size_t>::success(0);
#ifdef _WIN32
    if(!handle_) return common::Result<std::size_t>::failure(io_error("Serial port is closed"));
    COMMTIMEOUTS t{}; t.ReadIntervalTimeout=MAXDWORD; t.ReadTotalTimeoutConstant=static_cast<DWORD>(std::clamp<long long>(timeout.count(),0,static_cast<long long>(MAXDWORD)-1LL)); t.WriteTotalTimeoutConstant=2000; if(!SetCommTimeouts(static_cast<HANDLE>(handle_),&t)) return common::Result<std::size_t>::failure(io_error("Cannot set serial timeout"));
    DWORD n=0; const DWORD cap=static_cast<DWORD>(std::min<std::size_t>(buffer.size(),MAXDWORD)); if(!ReadFile(static_cast<HANDLE>(handle_),buffer.data(),cap,&n,nullptr)) return common::Result<std::size_t>::failure(io_error("Serial read failed (Win32 error "+std::to_string(GetLastError())+")")); return common::Result<std::size_t>::success(n);
#else
    if(file_descriptor_<0) return common::Result<std::size_t>::failure(io_error("Serial port is closed"));
    pollfd p{file_descriptor_,POLLIN,0}; const int ms=static_cast<int>(std::clamp<long long>(timeout.count(),0,2147483647)); const int ready=::poll(&p,1,ms); if(ready==0) return common::Result<std::size_t>::success(0); if(ready<0) { if(errno==EINTR) return common::Result<std::size_t>::success(0); return common::Result<std::size_t>::failure(io_error("Serial poll failed: "+std::string(std::strerror(errno)))); } if((p.revents&(POLLERR|POLLHUP|POLLNVAL))!=0) return common::Result<std::size_t>::failure(io_error("Serial device disconnected or reported an I/O error"));
    const auto n=::read(file_descriptor_,buffer.data(),buffer.size()); if(n>=0) return common::Result<std::size_t>::success(static_cast<std::size_t>(n)); if(errno==EAGAIN||errno==EWOULDBLOCK||errno==EINTR) return common::Result<std::size_t>::success(0); return common::Result<std::size_t>::failure(io_error("Serial read failed: "+std::string(std::strerror(errno))));
#endif
}
void SerialPortChannel::close() noexcept {
#ifdef _WIN32
    if(handle_) { CloseHandle(static_cast<HANDLE>(handle_)); handle_=nullptr; }
#else
    if(file_descriptor_>=0) { ::close(file_descriptor_); file_descriptor_=-1; }
#endif
}
} // namespace automind::diagnostics
