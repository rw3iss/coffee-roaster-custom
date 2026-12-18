// Simulator LVGL configuration: the firmware's (same fonts, theme, memory) plus the SDL2 display driver.
#ifndef SIM_LV_CONF_H
#define SIM_LV_CONF_H

#include "../../../firmware/src/ui/lv_conf.h"

#define LV_USE_SDL 1
#define LV_SDL_INCLUDE_PATH <SDL2/SDL.h>
#define LV_SDL_RENDER_MODE LV_DISPLAY_RENDER_MODE_DIRECT
#define LV_SDL_BUF_COUNT 1
#define LV_SDL_FULLSCREEN 0
#define LV_SDL_DIRECT_EXIT 1  // closing the window quits

// A failed LVGL assert: print where and stop with a core dump (LVGL's default handler spins forever).
#define LV_ASSERT_HANDLER_INCLUDE <stdio.h>
#define LV_ASSERT_HANDLER                                                              \
    {                                                                                  \
        fprintf(stderr, "LVGL assert failed: %s:%d (%s)\n", __FILE__, __LINE__, __func__); \
        fflush(stderr);                                                                \
        __builtin_trap();                                                              \
    }

#endif
