// Small chip drivers. Each one is a few registers; no external libraries needed.
#pragma once
#include <Arduino.h>

namespace board {

// MAX31855K thermocouple converter, bit-banged (read-only, 32 bits).
class Max31855 {
public:
    void begin(int sck, int miso, int cs);
    // false: no chip, open probe or shorted probe.
    bool read(float& hotC, float& coldC);

private:
    int sck_ = -1, miso_ = -1, cs_ = -1;
};

// ADS1118 16-bit ADC: two thermocouples (AIN0-1, AIN2-3) + its own temperature (the cold junction).
class Ads1118 {
public:
    void begin(int cs);
    // Reads both channels and the cold junction (~30 ms). Uses the shared SPI bus under its lock.
    void read(float hotC[2], bool ok[2], float& coldC);

private:
    uint16_t convert(uint16_t config);
    int cs_ = -1;
};

// MCP9600 I2C thermocouple converter (optional third probe on the Qwiic / expansion I2C, no board change).
class Mcp9600 {
public:
    bool begin(uint8_t addr = 0x60);
    bool present() const { return present_; }
    bool read(float& hotC);

private:
    uint8_t addr_ = 0x60;
    bool present_ = false;
};

// TCA9555 16-bit I/O expander: port 0 inputs, port 1 outputs.
class Tca9555 {
public:
    bool begin(uint8_t addr, uint8_t outputs1);
    bool present() const { return present_; }
    bool readInputs(uint8_t& port0);
    bool writeOutputs(uint8_t port1);

private:
    bool write(uint8_t reg, uint8_t v);
    uint8_t addr_ = 0x20;
    bool present_ = false;
};

// FT6336U capacitive touch (one point).
class Ft6336 {
public:
    bool begin(uint8_t addr = 0x38);
    bool present() const { return present_; }
    // Raw panel coordinates (portrait). false: not touched.
    bool read(uint16_t& x, uint16_t& y);

private:
    uint8_t addr_ = 0x38;
    bool present_ = false;
};

}  // namespace board
