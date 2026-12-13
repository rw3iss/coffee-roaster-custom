#include "Speaker.h"
#include <Arduino.h>
#include <ESP_I2S.h>
#include <cmath>

namespace board {

namespace {
constexpr uint32_t kRate = 16000, kToneHz = 2000;
constexpr size_t kFrames = 256;  // 16 ms per write
I2SClass gI2s;
}  // namespace

bool Speaker::begin(int bclk, int lrclk, int dout) {
    if (bclk < 0 || lrclk < 0 || dout < 0) return false;
    gI2s.setPins(bclk, lrclk, dout);
    if (!gI2s.begin(I2S_MODE_STD, kRate, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO)) return false;
    xTaskCreatePinnedToCore(task, "speaker", 3072, this, 1, nullptr, 0);
    return true;
}

void Speaker::task(void* self) { static_cast<Speaker*>(self)->run(); }

void Speaker::run() {
    int16_t buf[kFrames];
    float phase = 0;
    const float step = 2.0f * float(M_PI) * kToneHz / kRate;
    bool wasOn = false;
    for (;;) {
        const bool on = on_;
        if (!on && !wasOn) {  // silence already queued: idle
            vTaskDelay(pdMS_TO_TICKS(20));
            continue;
        }
        const float amp = on ? 32000.0f * volume_ / 100 : 0;
        for (auto& s : buf) {
            s = int16_t(amp * sinf(phase));
            phase += step;
            if (phase > 2.0f * float(M_PI)) phase -= 2.0f * float(M_PI);
        }
        gI2s.write(reinterpret_cast<uint8_t*>(buf), sizeof(buf));  // blocks on DMA: paces the loop
        if (!on) {
            for (int i = 0; i < 4; ++i) gI2s.write(reinterpret_cast<uint8_t*>(buf), sizeof(buf));  // flush DMA with zeros
        }
        wasOn = on;
    }
}

}  // namespace board
