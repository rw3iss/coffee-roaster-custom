#include "BleLink.h"
#include <NimBLEDevice.h>
#include <algorithm>
#include "Api.h"
#include "app/App.h"

namespace services {

namespace {

NimBLECharacteristic* gTx = nullptr;
BleLink* gLink = nullptr;

class ServerCallbacks : public NimBLEServerCallbacks {
    void onConnect(NimBLEServer*, NimBLEConnInfo&) override { gLink->setConnected(true); }
    void onDisconnect(NimBLEServer*, NimBLEConnInfo&, int) override {
        gLink->setConnected(false);
        gLink->statusEveryMs = 0;
        NimBLEDevice::startAdvertising();
    }
};

class RxCallbacks : public NimBLECharacteristicCallbacks {
    void onWrite(NimBLECharacteristic* c, NimBLEConnInfo&) override { gLink->received(c->getValue()); }
};

}  // namespace

void BleLink::begin() {
    lock_ = xSemaphoreCreateMutex();
    gLink = this;
    NimBLEDevice::init(App::instance().settings().deviceName);
    NimBLEDevice::setMTU(247);
    NimBLEServer* server = NimBLEDevice::createServer();
    server->setCallbacks(new ServerCallbacks());
    NimBLEService* svc = server->createService(kService);
    NimBLECharacteristic* rx = svc->createCharacteristic(kRx, NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR);
    rx->setCallbacks(new RxCallbacks());
    gTx = svc->createCharacteristic(kTx, NIMBLE_PROPERTY::NOTIFY);
    NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
    adv->addServiceUUID(kService);
    adv->setName(App::instance().settings().deviceName);
    adv->start();
}

bool BleLink::connected() const { return connected_; }
void BleLink::setConnected(bool c) { connected_ = c; }

void BleLink::received(const std::string& chunk) {
    xSemaphoreTake(lock_, portMAX_DELAY);
    if (inbox_.size() + chunk.size() < 32768) inbox_ += chunk;
    xSemaphoreGive(lock_);
}

void BleLink::poll() {
    std::string lines;
    xSemaphoreTake(lock_, portMAX_DELAY);
    const size_t end = inbox_.rfind('\n');
    if (end != std::string::npos) {
        lines = inbox_.substr(0, end + 1);
        inbox_.erase(0, end + 1);
    }
    xSemaphoreGive(lock_);
    size_t start = 0;
    while (start < lines.size()) {
        const size_t nl = lines.find('\n', start);
        const std::string line = lines.substr(start, nl - start);
        start = nl + 1;
        if (line.empty()) continue;
        const std::string out = Api::handle(line, *this);
        if (!out.empty()) send(out);
    }
}

void BleLink::send(const std::string& line) {
    if (!connected_ || !gTx) return;
    const std::string msg = line + "\n";
    const size_t chunk = 180;  // fits the negotiated MTU of current phones and browsers
    for (size_t i = 0; i < msg.size(); i += chunk) {
        const size_t n = std::min(chunk, msg.size() - i);
        gTx->setValue(reinterpret_cast<const uint8_t*>(msg.data() + i), n);
        gTx->notify();
    }
}

}  // namespace services
