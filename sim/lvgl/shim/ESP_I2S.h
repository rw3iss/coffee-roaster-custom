// I2S on the PC: the speaker's samples go to the PC's sound output through SDL2 (sim/lvgl/src/SimAudio.cpp).
// write() blocks like the ESP32's DMA does, so the firmware's speaker task keeps real-time pace.
#pragma once
#include <cstddef>
#include <cstdint>

enum i2s_mode_t { I2S_MODE_STD };
enum i2s_data_bit_width_t { I2S_DATA_BIT_WIDTH_16BIT = 16 };
enum i2s_slot_mode_t { I2S_SLOT_MODE_MONO = 1, I2S_SLOT_MODE_STEREO = 2 };

class I2SClass {
public:
    void setPins(int, int, int) {}
    bool begin(i2s_mode_t mode, uint32_t rate, i2s_data_bit_width_t bits, i2s_slot_mode_t slots);
    bool configureTX(uint32_t rate, i2s_data_bit_width_t bits, i2s_slot_mode_t slots);
    size_t write(const uint8_t* data, size_t bytes);

private:
    uint32_t rate_ = 0;
    uint32_t dev_ = 0;
};
