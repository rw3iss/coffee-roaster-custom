#include "Drivers.h"
#include <SPI.h>
#include <Wire.h>
#include "Bus.h"
#include "roaster/Thermocouple.h"

namespace board {

SemaphoreHandle_t i2cMutex() {
    static SemaphoreHandle_t m = xSemaphoreCreateRecursiveMutex();
    return m;
}
SemaphoreHandle_t spiMutex() {
    static SemaphoreHandle_t m = xSemaphoreCreateRecursiveMutex();
    return m;
}

// ---------------------------------------------------------------- MAX31855
void Max31855::begin(int sck, int miso, int cs) {
    sck_ = sck;
    miso_ = miso;
    cs_ = cs;
    pinMode(cs_, OUTPUT);
    digitalWrite(cs_, HIGH);
    pinMode(sck_, OUTPUT);
    digitalWrite(sck_, LOW);
    pinMode(miso_, INPUT);
}

bool Max31855::read(float& hotC, float& coldC) {
    if (cs_ < 0) return false;
    uint32_t v = 0;
    digitalWrite(sck_, LOW);
    digitalWrite(cs_, LOW);
    delayMicroseconds(2);
    for (int i = 31; i >= 0; --i) {
        digitalWrite(sck_, LOW);
        delayMicroseconds(1);
        if (digitalRead(miso_)) v |= (1UL << i);
        digitalWrite(sck_, HIGH);
        delayMicroseconds(1);
    }
    digitalWrite(sck_, LOW);
    digitalWrite(cs_, HIGH);
    if (v == 0 || v == 0xFFFFFFFF || (v & 0x10000)) return false;  // no chip, or fault bit (open / short)
    int32_t hot = int32_t(v) >> 18;                                // 14-bit signed, 0.25 C
    int32_t cold = (int32_t(v << 16)) >> 20;                       // 12-bit signed, 0.0625 C
    hotC = float(hot) * 0.25f;
    coldC = float(cold) * 0.0625f;
    return true;
}

// ---------------------------------------------------------------- ADS1118
namespace {
constexpr uint16_t kStart = 1u << 15;
constexpr uint16_t kMux01 = 0u << 12, kMux23 = 3u << 12;
constexpr uint16_t kPga256 = 5u << 9;     // +-0.256 V
constexpr uint16_t kSingle = 1u << 8;
constexpr uint16_t kDr128 = 4u << 5;      // 128 samples/s: 7.8 ms per conversion
constexpr uint16_t kTempSensor = 1u << 4;
constexpr uint16_t kPullUp = 1u << 3;
constexpr uint16_t kValid = 1u << 1;      // NOP = 01: write the config
constexpr uint16_t kReserved = 1u;
constexpr uint16_t kBase = kStart | kPga256 | kSingle | kDr128 | kPullUp | kValid | kReserved;
const SPISettings kAdsSpi(1000000, MSBFIRST, SPI_MODE1);
}  // namespace

void Ads1118::begin(int cs) {
    cs_ = cs;
    pinMode(cs_, OUTPUT);
    digitalWrite(cs_, HIGH);
}

uint16_t Ads1118::convert(uint16_t config) {
    BusLock lock(spiMutex());
    SPI.beginTransaction(kAdsSpi);
    digitalWrite(cs_, LOW);
    SPI.transfer16(config);  // starts the conversion
    digitalWrite(cs_, HIGH);
    SPI.endTransaction();
    delay(9);
    SPI.beginTransaction(kAdsSpi);
    digitalWrite(cs_, LOW);
    const uint16_t raw = SPI.transfer16(kBase & ~kStart & ~kValid);  // NOP: read only
    digitalWrite(cs_, HIGH);
    SPI.endTransaction();
    return raw;
}

void Ads1118::read(float hotC[2], bool ok[2], float& coldC) {
    const int16_t t = int16_t(convert(kBase | kTempSensor));
    coldC = float(t >> 2) * 0.03125f;
    const uint16_t mux[2] = {kMux01, kMux23};
    for (int i = 0; i < 2; ++i) {
        const int16_t code = int16_t(convert(kBase | mux[i]));
        // An open probe is pulled to full scale by the 1 Mohm bias resistors.
        ok[i] = code < 32000 && code > -32000;
        const double mv = double(code) * 256.0 / 32768.0;
        hotC[i] = ok[i] ? float(roaster::ktype::hotJunction(mv, coldC)) : 0;
    }
}

// ---------------------------------------------------------------- MCP9600
bool Mcp9600::begin(uint8_t addr) {
    addr_ = addr;
    BusLock lock(i2cMutex());
    Wire.beginTransmission(addr_);
    present_ = Wire.endTransmission() == 0;
    return present_;
}

bool Mcp9600::read(float& hotC) {
    if (!present_) return false;
    BusLock lock(i2cMutex());
    Wire.beginTransmission(addr_);
    Wire.write(0x00);  // hot-junction temperature
    if (Wire.endTransmission(false) != 0 || Wire.requestFrom(int(addr_), 2) != 2) return false;
    const int16_t raw = int16_t((Wire.read() << 8) | Wire.read());
    hotC = float(raw) * 0.0625f;
    return hotC > -20 && hotC < 1000;
}

// ---------------------------------------------------------------- TCA9555
bool Tca9555::write(uint8_t reg, uint8_t v) {
    BusLock lock(i2cMutex());
    Wire.beginTransmission(addr_);
    Wire.write(reg);
    Wire.write(v);
    return Wire.endTransmission() == 0;
}

bool Tca9555::begin(uint8_t addr, uint16_t inputMask, uint16_t outputs) {
    addr_ = addr;
    present_ = write(2, uint8_t(outputs)) && write(3, uint8_t(outputs >> 8)) && write(6, uint8_t(inputMask)) &&
               write(7, uint8_t(inputMask >> 8));
    return present_;
}

bool Tca9555::readInputs(uint16_t& lines) {
    if (!present_) return false;
    BusLock lock(i2cMutex());
    Wire.beginTransmission(addr_);
    Wire.write(0);
    if (Wire.endTransmission(false) != 0 || Wire.requestFrom(int(addr_), 2) != 2) return false;
    const uint8_t p0 = uint8_t(Wire.read());
    lines = uint16_t(p0 | (Wire.read() << 8));
    return true;
}

bool Tca9555::writeOutputs(uint16_t lines) {
    if (!present_) return false;
    BusLock lock(i2cMutex());
    Wire.beginTransmission(addr_);
    Wire.write(2);  // output port 0, auto-increments to port 1
    Wire.write(uint8_t(lines));
    Wire.write(uint8_t(lines >> 8));
    return Wire.endTransmission() == 0;
}

// ---------------------------------------------------------------- FT6336
bool Ft6336::begin(uint8_t addr) {
    addr_ = addr;
    BusLock lock(i2cMutex());
    Wire.beginTransmission(addr_);
    present_ = Wire.endTransmission() == 0;
    return present_;
}

bool Ft6336::read(uint16_t& x, uint16_t& y) {
    if (!present_) return false;
    uint8_t b[5];
    {
        BusLock lock(i2cMutex());
        Wire.beginTransmission(addr_);
        Wire.write(0x02);  // TD_STATUS, P1_XH, P1_XL, P1_YH, P1_YL
        if (Wire.endTransmission(false) != 0 || Wire.requestFrom(int(addr_), 5) != 5) return false;
        for (uint8_t& v : b) v = uint8_t(Wire.read());
    }
    if ((b[0] & 0x0F) == 0) return false;
    x = uint16_t(((b[1] & 0x0F) << 8) | b[2]);
    y = uint16_t(((b[3] & 0x0F) << 8) | b[4]);
    return true;
}

}  // namespace board
