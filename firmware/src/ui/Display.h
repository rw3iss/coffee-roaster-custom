// The 3.5" / 4.0" ST7796S display (LovyanGFX) and its FT6336 touch, connected to LVGL.
#pragma once
#include <cstdint>

namespace ui {

constexpr int kWidth = 480, kHeight = 320;  // landscape

// Starts the panel, LVGL, its draw buffers and the touch input. Call from the UI task.
bool beginDisplay();
void setBacklight(uint8_t pct);

}  // namespace ui
