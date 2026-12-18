// Wokwi custom chip: ST7796S 320 x 480 SPI TFT, shown in landscape (480 x 320) as it is mounted on the panel.
//   Decodes the MIPI DCS commands the firmware's LovyanGFX driver sends: CASET / RASET / RAMWR / RAMWRC,
//   MADCTL (MY MX MV BGR), COLMOD (16 or 18 bit), INVON / INVOFF, DISPON / DISPOFF, SWRESET. Other commands
//   (the ST7796 power and gamma setup) are accepted and ignored. Write-only: MISO is not driven, no touch.
#include "wokwi-api.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

enum { kNativeW = 320, kNativeH = 480, kChunk = 4096 };

typedef struct {
    pin_t cs, dc, rst;
    spi_dev_t spi;
    buffer_t fb;
    uint32_t fbW, fbH;
    uint8_t rx[kChunk];
    bool dcData;    // DC level for the bytes now being received
    bool stopping;  // spi_stop() in progress: do not restart from the done callback
    // command state
    uint8_t cmd, params[4];
    uint32_t nParams;
    uint8_t madctl, bytesPerPixel;
    bool invert, on;
    uint16_t xs, xe, ys, ye, x, y;  // address window and pointer, in MADCTL (logical) coordinates
    uint8_t px[3];
    uint32_t nPx;
    // pixel run, flushed to the framebuffer when it stops being contiguous
    uint8_t run[480 * 4];
    uint32_t runOffset, runLen;
} chip_t;

static void flushRun(chip_t* c) {
    if (c->runLen) buffer_write(c->fb, c->runOffset, c->run, c->runLen);
    c->runLen = 0;
}

static void clearScreen(chip_t* c) {
    uint8_t row[480 * 4];
    for (uint32_t i = 0; i < sizeof row; i += 4) row[i] = row[i + 1] = row[i + 2] = 0, row[i + 3] = 0xFF;
    for (uint32_t y = 0; y < c->fbH; ++y) buffer_write(c->fb, y * c->fbW * 4, row, c->fbW * 4);
}

static void reset(chip_t* c) {
    flushRun(c);
    c->cmd = 0;
    c->nParams = c->nPx = 0;
    c->madctl = 0;
    c->bytesPerPixel = 3;  // ST7796 reset default is 18 bit
    c->invert = false;
    c->on = false;
    c->xs = c->ys = c->x = c->y = 0;
    c->xe = kNativeW - 1;
    c->ye = kNativeH - 1;
    clearScreen(c);
}

// One pixel at the address pointer: map logical -> native panel memory -> landscape framebuffer.
static void putPixel(chip_t* c, uint8_t r, uint8_t g, uint8_t b) {
    uint32_t col = c->x, row = c->y;
    if (c->madctl & 0x20) { uint32_t t = col; col = row; row = t; }  // MV: exchange rows and columns
    if (c->madctl & 0x40) col = kNativeW - 1 - col;                 // MX
    if (c->madctl & 0x80) row = kNativeH - 1 - row;                 // MY
    if (col < kNativeW && row < kNativeH) {
        // Panel mounted landscape: native row 0..479 runs left to right, native column 0..319 runs bottom to top.
        const uint32_t fx = row, fy = kNativeW - 1 - col;
        const uint32_t offset = (fy * c->fbW + fx) * 4;
        if (!(c->madctl & 0x08)) { uint8_t t = r; r = b; b = t; }  // the glass is BGR: BGR=0 swaps red and blue
        if (c->invert) r = (uint8_t)~r, g = (uint8_t)~g, b = (uint8_t)~b;
        if (c->runLen && (offset != c->runOffset + c->runLen || c->runLen == sizeof c->run)) flushRun(c);
        if (!c->runLen) c->runOffset = offset;
        uint8_t* p = c->run + c->runLen;
        p[0] = r, p[1] = g, p[2] = b, p[3] = 0xFF;
        c->runLen += 4;
    }
    if (c->x < c->xe) {
        ++c->x;
    } else {
        c->x = c->xs;
        c->y = c->y < c->ye ? c->y + 1 : c->ys;
    }
}

static void command(chip_t* c, uint8_t cmd) {
    flushRun(c);
    c->cmd = cmd;
    c->nParams = c->nPx = 0;
    switch (cmd) {
        case 0x01: reset(c); break;                           // SWRESET
        case 0x20: c->invert = false; break;                  // INVOFF
        case 0x21: c->invert = true; break;                   // INVON
        case 0x28: c->on = false; clearScreen(c); break;      // DISPOFF
        case 0x29: c->on = true; break;                       // DISPON
        case 0x2C: c->x = c->xs, c->y = c->ys; break;         // RAMWR: start at the window origin
        default: break;                                       // RAMWRC (0x3C) continues from the pointer
    }
}

static void data(chip_t* c, uint8_t v) {
    switch (c->cmd) {
        case 0x2A:  // CASET
        case 0x2B:  // RASET
            if (c->nParams < 4) c->params[c->nParams++] = v;
            if (c->nParams == 4) {
                const uint16_t s = (uint16_t)(c->params[0] << 8 | c->params[1]);
                const uint16_t e = (uint16_t)(c->params[2] << 8 | c->params[3]);
                if (c->cmd == 0x2A) c->xs = s, c->xe = e, c->x = s;
                else c->ys = s, c->ye = e, c->y = s;
                c->nParams = 5;  // ignore extra bytes
            }
            break;
        case 0x36: c->madctl = v; c->cmd = 0; break;                                // MADCTL
        case 0x3A: c->bytesPerPixel = (v & 0x07) == 5 ? 2 : 3; c->cmd = 0; break;  // COLMOD
        case 0x2C:
        case 0x3C:
            c->px[c->nPx++] = v;
            if (c->nPx == c->bytesPerPixel) {
                c->nPx = 0;
                if (c->bytesPerPixel == 2) {
                    const uint16_t p = (uint16_t)(c->px[0] << 8 | c->px[1]);  // RGB565, big-endian on the wire
                    const uint8_t r = (uint8_t)((p >> 11) & 0x1F), g = (uint8_t)((p >> 5) & 0x3F), b = (uint8_t)(p & 0x1F);
                    putPixel(c, (uint8_t)(r << 3 | r >> 2), (uint8_t)(g << 2 | g >> 4), (uint8_t)(b << 3 | b >> 2));
                } else {
                    putPixel(c, c->px[0] & 0xFC, c->px[1] & 0xFC, c->px[2] & 0xFC);
                }
            }
            break;
        default: break;
    }
}

static void spiDone(void* user, uint8_t* buffer, uint32_t count) {
    chip_t* c = user;
    for (uint32_t i = 0; i < count; ++i) {
        if (c->dcData) data(c, buffer[i]);
        else command(c, buffer[i]);
    }
    flushRun(c);
    if (!c->stopping && pin_read(c->cs) == LOW) spi_start(c->spi, c->rx, kChunk);
}

static void stopTransfer(chip_t* c) {
    c->stopping = true;
    spi_stop(c->spi);  // runs spiDone with the bytes received so far
    c->stopping = false;
}

static void csChange(void* user, pin_t pin, uint32_t value) {
    chip_t* c = user;
    if (value == LOW) {
        c->dcData = pin_read(c->dc) == HIGH;
        spi_start(c->spi, c->rx, kChunk);
    } else {
        stopTransfer(c);
    }
}

// DC changes inside one CS-low frame (command byte, then its data): finish the bytes received with the old level.
static void dcChange(void* user, pin_t pin, uint32_t value) {
    chip_t* c = user;
    if (pin_read(c->cs) == LOW) {
        stopTransfer(c);
        c->dcData = value == HIGH;
        spi_start(c->spi, c->rx, kChunk);
    } else {
        c->dcData = value == HIGH;
    }
}

static void rstChange(void* user, pin_t pin, uint32_t value) {
    if (value == LOW) reset(user);
}

void chip_init(void) {
    chip_t* c = calloc(1, sizeof(chip_t));
    c->fb = framebuffer_init(&c->fbW, &c->fbH);
    c->cs = pin_init("CS", INPUT_PULLUP);
    c->dc = pin_init("DC", INPUT);
    c->rst = pin_init("RST", INPUT_PULLUP);
    reset(c);

    const spi_config_t spi = {
        .sck = pin_init("SCK", INPUT),
        .mosi = pin_init("MOSI", INPUT),
        .miso = NO_PIN,
        .mode = 0,
        .done = spiDone,
        .user_data = c,
    };
    c->spi = spi_init(&spi);

    const pin_watch_config_t csWatch = {.edge = BOTH, .pin_change = csChange, .user_data = c};
    pin_watch(c->cs, &csWatch);
    const pin_watch_config_t dcWatch = {.edge = BOTH, .pin_change = dcChange, .user_data = c};
    pin_watch(c->dc, &dcWatch);
    const pin_watch_config_t rstWatch = {.edge = FALLING, .pin_change = rstChange, .user_data = c};
    pin_watch(c->rst, &rstWatch);
}
