// Bluetooth LE link: one GATT service with an RX characteristic (app -> roaster, write) and a TX characteristic
// (roaster -> app, notify). The same JSON lines as USB, split into MTU-sized chunks, each message ends with '\n'.
#pragma once
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <string>
#include "Link.h"

namespace services {

class BleLink final : public Link {
public:
    static constexpr const char* kService = "6e2d0001-5c1a-4c8e-9a39-7f3b1e5a0c11";
    static constexpr const char* kRx = "6e2d0002-5c1a-4c8e-9a39-7f3b1e5a0c11";
    static constexpr const char* kTx = "6e2d0003-5c1a-4c8e-9a39-7f3b1e5a0c11";

    const char* name() const override { return "ble"; }
    void begin() override;
    void poll() override;
    void send(const std::string& line) override;
    bool connected() const override;

    // Called from the BLE stack's task.
    void received(const std::string& chunk);
    void setConnected(bool c);

private:
    SemaphoreHandle_t lock_ = nullptr;
    std::string inbox_;    // filled by the BLE task, drained by poll()
    bool connected_ = false;
};

}  // namespace services
