#include "control/SerialPort.h"

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <system_error>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <termios.h>
#include <unistd.h>
#endif

namespace {
    using Status = SerialIoResult::Status;

#ifdef _WIN32
    std::string comName(const std::string& port) {
        std::string name = port;
        if (name.rfind("\\\\.\\", 0) == 0) name.erase(0, 4);
        std::transform(name.begin(), name.end(), name.begin(), [](unsigned char ch) {
            return ch >= 'a' && ch <= 'z' ? ch - 'a' + 'A' : ch;
        });
        return name;
    }
#endif

    class NativeSerialPort final : public SerialPort {
    public:
        ~NativeSerialPort() override {
            close();
        }
        bool open(const std::string& port) override;
        void close() override;
        bool isOpen() const override;
        SerialIoResult read(uint8_t* data, size_t size) override;
        SerialIoResult write(const uint8_t* data, size_t size) override;
        const std::string& error() const override {
            return lastError;
        }

    private:
        std::string lastError;
#ifdef _WIN32
        HANDLE handle = INVALID_HANDLE_VALUE;
        void setError(DWORD error) {
            lastError = std::system_category().message(static_cast<int>(error));
        }
#else
        int descriptor = -1;
        void setError(int error) {
            lastError = std::strerror(error);
        }
#endif
    };

    bool NativeSerialPort::open(const std::string& port) {
        close();
#ifdef _WIN32
        const std::string name = comName(port);
        const std::wstring path = L"\\\\.\\" + std::wstring(name.begin(), name.end());
        handle = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                             0, nullptr);
        if (handle == INVALID_HANDLE_VALUE) {
            setError(GetLastError());
            return false;
        }
        DCB settings{};
        settings.DCBlength = sizeof(settings);
        if (!GetCommState(handle, &settings)) {
            setError(GetLastError());
            close();
            return false;
        }
        settings.BaudRate = CBR_115200;
        settings.ByteSize = 8;
        settings.Parity = NOPARITY;
        settings.StopBits = ONESTOPBIT;
        settings.fBinary = TRUE;
        settings.fParity = FALSE;
        settings.fOutxCtsFlow = FALSE;
        settings.fOutxDsrFlow = FALSE;
        settings.fDtrControl = DTR_CONTROL_ENABLE;
        settings.fDsrSensitivity = FALSE;
        settings.fOutX = FALSE;
        settings.fInX = FALSE;
        settings.fErrorChar = FALSE;
        settings.fNull = FALSE;
        settings.fRtsControl = RTS_CONTROL_ENABLE;
        settings.fAbortOnError = FALSE;
        COMMTIMEOUTS timeouts{};
        timeouts.ReadIntervalTimeout = MAXDWORD;
        timeouts.WriteTotalTimeoutConstant = 10;
        if (!SetCommState(handle, &settings) || !SetCommTimeouts(handle, &timeouts)) {
            setError(GetLastError());
            close();
            return false;
        }
#else
        descriptor = ::open(port.c_str(), O_RDWR | O_NOCTTY | O_NONBLOCK | O_CLOEXEC);
        if (descriptor < 0) {
            setError(errno);
            return false;
        }
        termios settings{};
        if (tcgetattr(descriptor, &settings) != 0) {
            setError(errno);
            close();
            return false;
        }
        cfmakeraw(&settings);
        settings.c_cflag |= CLOCAL | CREAD;
        settings.c_cflag &= ~(CSTOPB | CRTSCTS | PARENB | CSIZE);
        settings.c_cflag |= CS8;
        if (cfsetispeed(&settings, B115200) != 0 || cfsetospeed(&settings, B115200) != 0 ||
            tcsetattr(descriptor, TCSANOW, &settings) != 0) {
            setError(errno);
            close();
            return false;
        }
#endif
        return true;
    }

    void NativeSerialPort::close() {
#ifdef _WIN32
        if (handle != INVALID_HANDLE_VALUE) CloseHandle(handle);
        handle = INVALID_HANDLE_VALUE;
#else
        if (descriptor >= 0) ::close(descriptor);
        descriptor = -1;
#endif
    }

    bool NativeSerialPort::isOpen() const {
#ifdef _WIN32
        return handle != INVALID_HANDLE_VALUE;
#else
        return descriptor >= 0;
#endif
    }

    SerialIoResult NativeSerialPort::read(uint8_t* data, size_t size) {
#ifdef _WIN32
        DWORD count = 0;
        if (!ReadFile(handle, data, static_cast<DWORD>(size), &count, nullptr)) {
            setError(GetLastError());
            return {Status::Error};
        }
        return count == 0 ? SerialIoResult{Status::WouldBlock}
                          : SerialIoResult{Status::Ready, count};
#else
        const ssize_t count = ::read(descriptor, data, size);
        if (count > 0) return {Status::Ready, static_cast<size_t>(count)};
        if (count < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR))
            return {Status::WouldBlock};
        if (count == 0)
            lastError = "end of serial stream";
        else
            setError(errno);
        return {Status::Error};
#endif
    }

    SerialIoResult NativeSerialPort::write(const uint8_t* data, size_t size) {
#ifdef _WIN32
        DWORD count = 0;
        if (!WriteFile(handle, data, static_cast<DWORD>(std::min<size_t>(size, 512)), &count,
                       nullptr)) {
            const DWORD error = GetLastError();
            if (error == ERROR_SEM_TIMEOUT) return {Status::WouldBlock, count};
            setError(error);
            return {Status::Error};
        }
        return count == 0 ? SerialIoResult{Status::WouldBlock}
                          : SerialIoResult{Status::Ready, count};
#else
        const ssize_t count = ::write(descriptor, data, size);
        if (count > 0) return {Status::Ready, static_cast<size_t>(count)};
        if (count < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR))
            return {Status::WouldBlock};
        if (count == 0)
            lastError = "serial write made no progress";
        else
            setError(errno);
        return {Status::Error};
#endif
    }
}  // namespace

bool validSerialPort(const std::string& port) {
    if (port.size() > 255 || port.find('\0') != std::string::npos) return false;
    if (port.empty()) return true;
#ifdef _WIN32
    const std::string name = comName(port);
    return name.size() > 3 && name.rfind("COM", 0) == 0 &&
           std::all_of(name.begin() + 3, name.end(),
                       [](char ch) { return ch >= '0' && ch <= '9'; }) &&
           std::any_of(name.begin() + 3, name.end(), [](char ch) { return ch != '0'; });
#else
    return port.rfind("/dev/", 0) == 0;
#endif
}

std::unique_ptr<SerialPort> makeSerialPort() {
    return std::make_unique<NativeSerialPort>();
}
