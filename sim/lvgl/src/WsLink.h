// A WebSocket link (ws://127.0.0.1:8765): the web app and the SDK's WebSocketTransport talk to the simulated
// board with the same JSON lines as USB and Bluetooth (one text message per line). Sim only; local host only.
#pragma once
#include <atomic>
#include <mutex>
#include <string>
#include <vector>
#include "services/Link.h"

namespace sim {

class WsLink final : public services::Link {
public:
    explicit WsLink(int port) : port_(port) {}
    const char* name() const override { return "ws"; }
    void begin() override;
    void poll() override;
    void send(const std::string& line) override;
    bool connected() const override { return clients_ > 0; }

private:
    void acceptLoop();
    void clientLoop(int fd);

    int port_;
    std::mutex m_;
    std::vector<std::string> inbox_;
    std::vector<int> fds_;
    std::atomic<int> clients_{0};
};

}  // namespace sim
