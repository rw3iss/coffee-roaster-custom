// Colors and the LVGL theme. Change the look here.
#pragma once
#include <lvgl.h>
#include "roaster/Types.h"

namespace ui::theme {

inline lv_color_t bg() { return lv_color_hex(0x15171a); }
inline lv_color_t panel() { return lv_color_hex(0x202327); }
inline lv_color_t panel2() { return lv_color_hex(0x2a2e33); }
inline lv_color_t text() { return lv_color_hex(0xf1f1f1); }
inline lv_color_t muted() { return lv_color_hex(0x9aa0a6); }
inline lv_color_t chipOff() { return lv_color_hex(0x30343a); }
inline lv_color_t accent() { return lv_color_hex(0xe0b040); }
inline lv_color_t bt() { return lv_color_hex(0xff8a3d); }     // bean
inline lv_color_t bean1() { return lv_color_hex(0xb3683a); }  // dim: the single bean probes under BT
inline lv_color_t bean2() { return lv_color_hex(0xb07a9a); }
inline lv_color_t et() { return lv_color_hex(0x4aa8ff); }     // environment
inline lv_color_t ror() { return lv_color_hex(0xa77bff); }
inline lv_color_t sp() { return lv_color_hex(0x8a9099); }     // target curve
inline lv_color_t heat() { return lv_color_hex(0xff5a4e); }
inline lv_color_t air() { return lv_color_hex(0x4cc38a); }
inline lv_color_t drum() { return lv_color_hex(0xc4c7cc); }
inline lv_color_t more() { return lv_color_hex(0xa77bff); }
inline lv_color_t blue() { return lv_color_hex(0x3d8bff); }
inline lv_color_t green() { return lv_color_hex(0x3dbb6a); }
inline lv_color_t yellow() { return lv_color_hex(0xf0c040); }
inline lv_color_t danger() { return lv_color_hex(0xe0463a); }
inline lv_color_t dry() { return lv_color_hex(0x3f8f52); }
inline lv_color_t maillard() { return lv_color_hex(0xb8773a); }
inline lv_color_t dev() { return lv_color_hex(0x7a4b36); }

inline lv_color_t phase(roaster::Phase p) {
    using roaster::Phase;
    switch (p) {
    case Phase::Preheat: return accent();
    case Phase::Ready: return green();
    case Phase::Roasting: return bt();
    case Phase::Dropping:
    case Phase::Cooling: return et();
    case Phase::Manual: return more();
    case Phase::Stopped: return yellow();
    case Phase::EStop:
    case Phase::Fault: return danger();
    default: return muted();
    }
}

inline void apply(const lv_font_t* font) {
    lv_display_t* d = lv_display_get_default();
    lv_theme_t* th = lv_theme_default_init(d, accent(), blue(), true, font);
    lv_display_set_theme(d, th);
    lv_obj_set_style_bg_color(lv_screen_active(), bg(), 0);
}

}  // namespace ui::theme
