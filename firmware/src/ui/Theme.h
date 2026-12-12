// Colors and the LVGL theme. Change the look here.
#pragma once
#include <lvgl.h>
#include "roaster/Types.h"

namespace ui::theme {

inline lv_color_t bg() { return lv_color_hex(0x15110f); }
inline lv_color_t panel() { return lv_color_hex(0x221c19); }
inline lv_color_t text() { return lv_color_hex(0xf2ebe6); }
inline lv_color_t muted() { return lv_color_hex(0x9c918a); }
inline lv_color_t chipOff() { return lv_color_hex(0x2e2724); }
inline lv_color_t accent() { return lv_color_hex(0xd9a441); }  // crema
inline lv_color_t bt() { return lv_color_hex(0xff5a4e); }
inline lv_color_t bean1() { return lv_color_hex(0xa8574f); }  // dim: the single bean probes under BT
inline lv_color_t bean2() { return lv_color_hex(0xb07a9a); }
inline lv_color_t et() { return lv_color_hex(0xff9f43); }
inline lv_color_t sp() { return lv_color_hex(0x5ab0ff); }
inline lv_color_t heat() { return lv_color_hex(0xff7a3d); }
inline lv_color_t danger() { return lv_color_hex(0xc0392b); }

inline lv_color_t phase(roaster::Phase p) {
    using roaster::Phase;
    switch (p) {
    case Phase::Preheat: return lv_color_hex(0xd9a441);
    case Phase::Ready: return lv_color_hex(0x7bd389);
    case Phase::Roasting: return heat();
    case Phase::Dropping:
    case Phase::Cooling: return sp();
    case Phase::Manual: return lv_color_hex(0xb38cff);
    case Phase::Fault: return danger();
    default: return muted();
    }
}

inline void apply() {
    lv_display_t* d = lv_display_get_default();
    lv_theme_t* th = lv_theme_default_init(d, accent(), sp(), true, &lv_font_montserrat_14);
    lv_display_set_theme(d, th);
    lv_obj_set_style_bg_color(lv_screen_active(), bg(), 0);
}

}  // namespace ui::theme
