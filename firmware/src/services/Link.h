// A connection to an app (USB serial, Bluetooth). Messages are single-line JSON (protocol/PROTOCOL.md).
#pragma once
#include <cstdint>
#include <string>

namespace services {

class Link {
public:
    virtual ~Link() = default;
    virtual const char* name() const = 0;
    virtual void begin() = 0;
    virtual void poll() = 0;                          // read incoming lines and handle them
    virtual void send(const std::string& line) = 0;   // one JSON message (the newline is added)
    virtual bool connected() const = 0;

    uint32_t statusEveryMs = 0;  // "subscribe": push status this often (0 = off)
    uint32_t lastStatusMs = 0;
};

}  // namespace services
