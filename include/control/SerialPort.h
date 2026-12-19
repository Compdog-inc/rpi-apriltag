#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

struct SerialIoResult
{
    enum class Status { Ready, WouldBlock, Error };
    Status status;
    size_t bytes = 0;
};

class SerialPort
{
public:
    virtual ~SerialPort() = default;
    virtual bool open(const std::string &port) = 0;
    virtual void close() = 0;
    virtual bool isOpen() const = 0;
    virtual SerialIoResult read(uint8_t *data, size_t size) = 0;
    virtual SerialIoResult write(const uint8_t *data, size_t size) = 0;
    virtual const std::string &error() const = 0;
};

bool validSerialPort(const std::string &port);
std::unique_ptr<SerialPort> makeSerialPort();
