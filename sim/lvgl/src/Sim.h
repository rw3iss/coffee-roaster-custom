// The simulator's main loop pieces (main.cpp).
#pragma once
#include <cstdint>
#include <lvgl.h>

namespace sim {
int zoom();
void setDisplay(lv_display_t* d);
void setBacklight(int pct);
}  // namespace sim
