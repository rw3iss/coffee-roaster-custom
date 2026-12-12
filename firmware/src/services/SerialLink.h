// USB serial link (the ESP32-S3's native USB: the same cable flashes the firmware).
// JSON lines (protocol/PROTOCOL.md), plus Artisan's TC4 commands (READ, CHAN, UNITS, OT1, IO3) so Artisan can log
// and drive the roast with its "TC4" device setting.
#pragma once
#include "Link.h"

namespace services {

class SerialLink final : public Link {
public:
    const char* name() const override { return "usb"; }
    void begin() override;
    void poll() override;
    void send(const std::string& line) override;
    bool connected() const override;

private:
    void handleLine(const std::string& line);
    void handleTc4(const std::string& line);
    std::string buf_;
};

}  // namespace services
