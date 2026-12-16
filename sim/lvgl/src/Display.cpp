// Simulator display: an SDL2 window instead of the ST7796S; the mouse is the touch screen.
#include "ui/Display.h"
#include <lvgl.h>
#include "Sim.h"

namespace ui {

bool beginDisplay() {
    lv_init();
    lv_display_t* d = lv_sdl_window_create(kWidth, kHeight);  // also sets the LVGL tick (SDL_GetTicks)
    if (!d) return false;
    lv_sdl_window_set_zoom(d, uint8_t(sim::zoom()));
    lv_sdl_mouse_create();
    sim::setDisplay(d);
    return true;
}

void setBacklight(uint8_t pct) { sim::setBacklight(pct); }

}  // namespace ui
