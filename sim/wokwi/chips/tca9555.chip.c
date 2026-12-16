// Wokwi custom chip: TCA9555 16-bit I2C I/O expander (address 0x20 + A2..A0), as the front panel uses it.
// Registers: 0/1 input, 2/3 output, 4/5 polarity, 6/7 configuration (1 = input). Inputs have pull-ups (the
// board's 10k resistors). INT goes low (open drain) when an input changes, until the inputs are read.
#include "wokwi-api.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct {
    pin_t p[16], intPin, a[3];
    uint8_t reg[8];
    uint8_t ptr, writes;
    uint16_t lastIn;
} chip_t;

static uint16_t inputs(chip_t* c) {
    uint16_t v = 0;
    for (int i = 0; i < 16; ++i)
        if (pin_read(c->p[i]) == HIGH) v |= (uint16_t)(1u << i);
    return v ^ (uint16_t)(c->reg[4] | (c->reg[5] << 8));
}

static void setInt(chip_t* c, int active) { pin_mode(c->intPin, active ? OUTPUT_LOW : INPUT); }

static void apply(chip_t* c) {
    const uint16_t cfg = (uint16_t)(c->reg[6] | (c->reg[7] << 8));
    const uint16_t out = (uint16_t)(c->reg[2] | (c->reg[3] << 8));
    for (int i = 0; i < 16; ++i) {
        if (cfg & (1u << i)) pin_mode(c->p[i], INPUT_PULLUP);
        else pin_mode(c->p[i], (out & (1u << i)) ? OUTPUT_HIGH : OUTPUT_LOW);
    }
}

static void pinChange(void* user, pin_t pin, uint32_t value) {
    chip_t* c = user;
    const uint16_t cfg = (uint16_t)(c->reg[6] | (c->reg[7] << 8));
    const uint16_t now = inputs(c);
    if ((now ^ c->lastIn) & cfg) setInt(c, 1);
}

static bool i2cConnect(void* user, uint32_t address, bool read) {
    chip_t* c = user;
    c->writes = 0;
    if (read) {
        const uint16_t in = inputs(c);
        c->reg[0] = (uint8_t)in;
        c->reg[1] = (uint8_t)(in >> 8);
    }
    return true;
}

static uint8_t i2cRead(void* user) {
    chip_t* c = user;
    const uint8_t v = c->reg[c->ptr];
    if (c->ptr <= 1) {  // reading the inputs clears the interrupt
        c->lastIn = inputs(c);
        setInt(c, 0);
    }
    c->ptr ^= 1;  // auto-increment within the register pair
    return v;
}

static bool i2cWrite(void* user, uint8_t data) {
    chip_t* c = user;
    if (c->writes++ == 0) {
        c->ptr = data & 7;
        return true;
    }
    if (c->ptr >= 2) c->reg[c->ptr] = data;
    c->ptr ^= 1;
    apply(c);
    return true;
}

void chip_init(void) {
    chip_t* c = calloc(1, sizeof(chip_t));
    for (int i = 0; i < 8; ++i) {
        char name[4] = {'P', '0', (char)('0' + i), 0};
        c->p[i] = pin_init(name, INPUT_PULLUP);
        name[1] = '1';
        c->p[8 + i] = pin_init(name, INPUT_PULLUP);
    }
    c->intPin = pin_init("INT", INPUT);
    uint32_t addr = 0x20;
    const char* an[3] = {"A0", "A1", "A2"};
    for (int i = 0; i < 3; ++i) {
        c->a[i] = pin_init(an[i], INPUT_PULLDOWN);
        if (pin_read(c->a[i]) == HIGH) addr |= (uint32_t)(1u << i);
    }
    c->reg[2] = c->reg[3] = 0xFF;  // outputs high
    c->reg[6] = c->reg[7] = 0xFF;  // all inputs
    c->lastIn = inputs(c);

    const pin_watch_config_t watch = {.edge = BOTH, .pin_change = pinChange, .user_data = c};
    for (int i = 0; i < 16; ++i) pin_watch(c->p[i], &watch);

    const i2c_config_t i2c = {
        .address = addr,
        .scl = pin_init("SCL", INPUT_PULLUP),
        .sda = pin_init("SDA", INPUT_PULLUP),
        .connect = i2cConnect,
        .read = i2cRead,
        .write = i2cWrite,
        .user_data = c,
    };
    i2c_init(&i2c);
}
