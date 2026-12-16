// Wokwi custom chip: the Hottop's thermocouples as the LITE board reads them, plus a simple heat model.
//   ADS1118 on SPI (mode 1, CS): channel AIN0-1 = bean 1, AIN2-3 = environment, internal sensor = cold junction.
//   MCP9600 on I2C 0x60: bean 2 (register 0x00, 1/16 C).
//   HEAT1 / HEAT2 / DRUM / EJECT: the board's outputs drive the model (same model as sim/lvgl and the native tests).
// Controls: beans (move to 1 when you Charge, back to 0 after the roast), room, probe fault, model speed.
#include "wokwi-api.h"
#include <math.h>
#include <stdint.h>
#include <stdlib.h>

typedef struct {
    pin_t cs, heat1, heat2, drum, eject;
    spi_dev_t spi;
    uint8_t buf[2];
    uint16_t result;  // returned by the next ADS1118 transaction
    uint32_t aBeans, aRoom, aFault, aSpeed;
    float bt, et;
    int beansIn, dropped;
    // MCP9600
    uint8_t reg, out[2], outPos, writes;
} chip_t;

// NIST ITS-90 type K, 0..1372 C (the same table as firmware/lib/roaster_core/src/roaster/Thermocouple.cpp).
static double millivolts(double t) {
    static const double c[] = {-0.176004136860e-1, 0.389212049750e-1,  0.185587700320e-4,  -0.994575928740e-7,
                               0.318409457190e-9,  -0.560728448890e-12, 0.560750590590e-15, -0.320207200030e-18,
                               0.971511471520e-22, -0.121047212750e-25};
    if (t < 0) t = 0;
    double e = 0, p = 1;
    for (int i = 0; i < 10; ++i) {
        e += c[i] * p;
        p *= t;
    }
    return e + 0.118597600000 * exp(-0.118343200000e-3 * (t - 126.9686) * (t - 126.9686));
}

static float room(chip_t* c) { return attr_read_float(c->aRoom); }
static float coldJunction(chip_t* c) { return room(c) + 6; }  // the board runs a little warm
static int fault(chip_t* c) { return (int)attr_read_float(c->aFault); }

static uint16_t adsCode(chip_t* c, uint16_t cfg) {
    const float cold = coldJunction(c);
    if (cfg & (1u << 4)) return (uint16_t)((int16_t)lroundf(cold / 0.03125f) << 2);  // temperature sensor mode
    const int mux = (cfg >> 12) & 7;
    float hot;
    if (mux == 0) {
        if (fault(c) == 1) return 0x7FFF;  // open probe: biased to full scale
        hot = c->bt - 0.6f;
    } else if (mux == 3) {
        if (fault(c) == 2) return 0x7FFF;
        hot = c->et;
    } else {
        return 0;
    }
    const double mv = millivolts(hot) - millivolts(cold);
    double code = mv * 32768.0 / 256.0;  // PGA +-256 mV
    if (code > 32767) code = 32767;
    if (code < -32768) code = -32768;
    return (uint16_t)(int16_t)lround(code);
}

static void spiDone(void* user, uint8_t* buffer, uint32_t count) {
    chip_t* c = user;
    if (count == 2) {
        const uint16_t cfg = (uint16_t)((buffer[0] << 8) | buffer[1]);
        if ((cfg & 0x8000u) && ((cfg >> 1) & 3) == 1) c->result = adsCode(c, cfg);  // start a conversion (instant)
    }
    if (pin_read(c->cs) == LOW) {
        c->buf[0] = (uint8_t)(c->result >> 8);
        c->buf[1] = (uint8_t)c->result;
        spi_start(c->spi, c->buf, 2);
    }
}

static void csChange(void* user, pin_t pin, uint32_t value) {
    chip_t* c = user;
    if (value == LOW) {
        c->buf[0] = (uint8_t)(c->result >> 8);
        c->buf[1] = (uint8_t)c->result;
        spi_start(c->spi, c->buf, 2);
    } else {
        spi_stop(c->spi);
    }
}

// ---------------------------------------------------------------- MCP9600 (I2C 0x60)
static void mcpLoad(chip_t* c) {
    int16_t raw = 0;
    if (c->reg == 0x00) raw = fault(c) == 3 ? (int16_t)(2000 * 16) : (int16_t)lroundf((c->bt + 1.4f) * 16);  // bean 2
    else if (c->reg == 0x02) raw = (int16_t)lroundf(coldJunction(c) * 16);
    else if (c->reg == 0x20) raw = 0x4011;  // device ID / revision
    c->out[0] = (uint8_t)((uint16_t)raw >> 8);
    c->out[1] = (uint8_t)raw;
    c->outPos = 0;
}
static bool i2cConnect(void* user, uint32_t address, bool read) {
    chip_t* c = user;
    if (read) mcpLoad(c);
    else c->writes = 0;
    return true;
}
static uint8_t i2cRead(void* user) {
    chip_t* c = user;
    const uint8_t v = c->outPos < 2 ? c->out[c->outPos] : 0;
    c->outPos++;
    return v;
}
static bool i2cWrite(void* user, uint8_t data) {
    chip_t* c = user;
    if (c->writes++ == 0) c->reg = data;  // register pointer; configuration writes are accepted and ignored
    return true;
}

// ---------------------------------------------------------------- heat model, every 100 ms
static void step(void* user) {
    chip_t* c = user;
    const float dt = 0.1f * attr_read_float(c->aSpeed);
    const float ambient = room(c);
    const int beans = attr_read_float(c->aBeans) >= 0.5f;
    if (beans && !c->beansIn) {  // charge: cold beans into the hot drum
        c->bt = ambient;
        c->et -= 25;
        c->dropped = 0;
    }
    c->beansIn = beans;
    if (pin_read(c->eject) == HIGH) c->dropped = 1;

    const float power = (pin_read(c->heat1) == HIGH ? 6.0f : 0.0f) + (pin_read(c->heat2) == HIGH ? 3.0f : 0.0f);
    c->et += (power - (c->et - ambient) * 0.026f) * dt;
    if (c->beansIn && !c->dropped) c->bt += (c->et - c->bt) * (pin_read(c->drum) == HIGH ? 0.05f : 0.02f) * dt;
    else c->bt += (c->et - c->bt) * 0.1f * dt;  // empty drum: the bean probe reads the drum air
}

void chip_init(void) {
    chip_t* c = calloc(1, sizeof(chip_t));
    c->aBeans = attr_init_float("beans", 0);
    c->aRoom = attr_init_float("room", 24);
    c->aFault = attr_init_float("fault", 0);
    c->aSpeed = attr_init_float("speed", 1);
    c->bt = c->et = 24;

    c->cs = pin_init("CS", INPUT_PULLUP);
    c->heat1 = pin_init("HEAT1", INPUT);
    c->heat2 = pin_init("HEAT2", INPUT);
    c->drum = pin_init("DRUM", INPUT);
    c->eject = pin_init("EJECT", INPUT);

    const spi_config_t spi = {
        .sck = pin_init("SCK", INPUT),
        .mosi = pin_init("MOSI", INPUT),
        .miso = pin_init("MISO", INPUT),
        .mode = 1,
        .done = spiDone,
        .user_data = c,
    };
    c->spi = spi_init(&spi);
    const pin_watch_config_t watch = {.edge = BOTH, .pin_change = csChange, .user_data = c};
    pin_watch(c->cs, &watch);

    const i2c_config_t i2c = {
        .address = 0x60,
        .scl = pin_init("SCL", INPUT_PULLUP),
        .sda = pin_init("SDA", INPUT_PULLUP),
        .connect = i2cConnect,
        .read = i2cRead,
        .write = i2cWrite,
        .user_data = c,
    };
    i2c_init(&i2c);

    const timer_config_t timer = {.callback = step, .user_data = c};
    timer_start(timer_init(&timer), 100000, true);
}
