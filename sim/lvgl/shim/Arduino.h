// Arduino on the PC: the calls the firmware's app, services and UI use. Time is simulated time (sim::clock).
#pragma once
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "sim_rtos.h"

#define IRAM_ATTR
#define HIGH 1
#define LOW 0

uint32_t millis();  // simulated ms since boot
uint32_t micros();
void delay(uint32_t ms);
inline void yield() {}

// USB serial (HWCDC): a pseudo-terminal on the PC (sim/lvgl/src/SimSerial.cpp). Apps open its /dev/pts path.
class SimSerial {
public:
    void begin(unsigned long baud);
    int available();
    int read();
    size_t write(const uint8_t* data, size_t n);
    size_t write(uint8_t c) { return write(&c, 1); }
    explicit operator bool() const;  // an app has the port open
};
extern SimSerial Serial;

class EspClass {
public:
    [[noreturn]] void restart();  // re-starts the simulator process (the data folder stays)
};
extern EspClass ESP;
