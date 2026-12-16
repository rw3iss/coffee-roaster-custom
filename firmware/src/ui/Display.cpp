#include "Display.h"
#define LGFX_USE_V1
#include <Arduino.h>
#include <LovyanGFX.hpp>
#include <esp_heap_caps.h>
#include <lvgl.h>
#include "app/App.h"
#include "board/Bus.h"
#include "board/Pins.h"

namespace ui {

namespace {

// Touch orientation: raw FT6336 points are portrait (320 x 480). Flip these if taps land mirrored on your module.
constexpr bool kTouchSwapXY = true, kTouchFlipX = false, kTouchFlipY = true;
constexpr int kBufferLines = 40;

class Lcd : public lgfx::LGFX_Device {
public:
    Lcd() {
        {
            auto c = bus_.config();
            c.spi_host = SPI2_HOST;
            c.spi_mode = 0;
            c.freq_write = 40000000;
            c.freq_read = 16000000;
            c.spi_3wire = false;
            c.use_lock = true;
            c.dma_channel = SPI_DMA_CH_AUTO;
            c.pin_sclk = board::kPins.tftSck;
            c.pin_mosi = board::kPins.tftMosi;
            c.pin_miso = board::kPins.tftMiso;
            c.pin_dc = board::kPins.tftDc;
            bus_.config(c);
            panel_.setBus(&bus_);
        }
        {
            auto c = panel_.config();
            c.pin_cs = board::kPins.tftCs;
            c.pin_rst = board::kPins.tftRst;
            c.pin_busy = -1;
            c.panel_width = 320;
            c.panel_height = 480;
            c.offset_rotation = 0;
            c.readable = false;
            c.invert = false;
            c.rgb_order = false;
            c.dlen_16bit = false;
            c.bus_shared = true;  // LITE: the ADS1118 shares this bus
            panel_.config(c);
        }
        setPanel(&panel_);
    }

private:
    lgfx::Panel_ST7796 panel_;
    lgfx::Bus_SPI bus_;
};

Lcd gLcd;

void flush(lv_display_t* d, const lv_area_t* a, uint8_t* px) {
    const uint32_t w = lv_area_get_width(a), h = lv_area_get_height(a);
    {
        board::BusLock lock(board::spiMutex());
        gLcd.startWrite();
        gLcd.setAddrWindow(a->x1, a->y1, w, h);
        gLcd.writePixels(reinterpret_cast<const uint16_t*>(px), int32_t(w * h), true);
        gLcd.endWrite();
    }
    lv_display_flush_ready(d);
}

void readTouch(lv_indev_t*, lv_indev_data_t* data) {
    uint16_t x, y;
    if (!App::instance().board().readTouch(x, y)) {
        data->state = LV_INDEV_STATE_RELEASED;
        return;
    }
    int32_t tx = kTouchSwapXY ? y : x, ty = kTouchSwapXY ? x : y;
    if (kTouchFlipX) tx = kWidth - 1 - tx;
    if (kTouchFlipY) ty = kHeight - 1 - ty;
    data->point.x = LV_CLAMP(0, tx, kWidth - 1);
    data->point.y = LV_CLAMP(0, ty, kHeight - 1);
    data->state = LV_INDEV_STATE_PRESSED;
}

uint32_t tick() { return millis(); }

}  // namespace

void setBacklight(uint8_t pct) {
    if (board::kPins.tftBl >= 0) ledcWrite(board::kPins.tftBl, uint32_t(pct) * 255 / 100);
}

bool beginDisplay() {
#if defined(ROASTER_WOKWI)
    return false;  // Wokwi has no ST7796S: the UI runs without a screen (keys only); see sim/lvgl for the screen
#endif
    if (board::kPins.tftBl >= 0) ledcAttach(board::kPins.tftBl, 5000, 8);
    {
        board::BusLock lock(board::spiMutex());
        if (!gLcd.init()) return false;
        gLcd.setRotation(1);  // landscape
        gLcd.fillScreen(TFT_BLACK);
    }
    setBacklight(100);

    lv_init();
    lv_tick_set_cb(tick);
    lv_display_t* disp = lv_display_create(kWidth, kHeight);
    const size_t bytes = kWidth * kBufferLines * sizeof(uint16_t);
    void* b1 = heap_caps_malloc(bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    void* b2 = heap_caps_malloc(bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!b1 || !b2) return false;
    lv_display_set_buffers(disp, b1, b2, bytes, LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(disp, flush);

    lv_indev_t* touch = lv_indev_create();
    lv_indev_set_type(touch, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(touch, readTouch);
    return true;
}

}  // namespace ui
