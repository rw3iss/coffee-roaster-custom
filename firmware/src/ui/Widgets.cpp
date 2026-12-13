#include "Widgets.h"
#include <cmath>
#include <cstring>
#include "app/App.h"

namespace ui {

using namespace roaster;

App& app() { return App::instance(); }

namespace {
constexpr Fonts kFonts[3] = {
    {&lv_font_montserrat_24, &lv_font_montserrat_20, &lv_font_montserrat_16, &lv_font_montserrat_12, &lv_font_montserrat_12},
    {&lv_font_montserrat_28, &lv_font_montserrat_28, &lv_font_montserrat_20, &lv_font_montserrat_14, &lv_font_montserrat_12},
    {&lv_font_montserrat_32, &lv_font_montserrat_32, &lv_font_montserrat_24, &lv_font_montserrat_16, &lv_font_montserrat_14},
};
int gScale = 1;
State gState;
}  // namespace

const Fonts& fonts() { return kFonts[gScale]; }
void setFontScale(int scale) { gScale = scale < 0 ? 0 : scale > 2 ? 2 : scale; }
State& state() { return gState; }

bool send(CommandType t, float value, Mark mark) {
    Command c;
    c.type = t;
    c.value = value;
    c.mark = mark;
    std::string why;
    const bool ok = app().command(c, why);
    if (!ok && !why.empty()) toast(why);
    return ok;
}

float toUnits(float c, const Settings& st) { return st.fahrenheit ? c * 9 / 5 + 32 : c; }
float deltaToUnits(float c, const Settings& st) { return st.fahrenheit ? c * 9 / 5 : c; }

std::string temp(float c, const Settings& st, bool ok, bool decimals) {
    if (!ok) return "--";
    char b[16];
    snprintf(b, sizeof b, decimals && st.display.tempDecimals ? "%.1f\xC2\xB0" : "%.0f\xC2\xB0", double(toUnits(c, st)));
    return b;
}

std::string clock(float sec) {
    const int s = int(std::max(0.0f, sec));
    char b[12];
    snprintf(b, sizeof b, "%d:%02d", s / 60, s % 60);
    return b;
}

lv_obj_t* box(lv_obj_t* parent, int x, int y, int w, int h, lv_color_t bg, int radius) {
    lv_obj_t* o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_bg_color(o, bg, 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(o, radius, 0);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    return o;
}

lv_obj_t* label(lv_obj_t* parent, const char* text, const lv_font_t* font, lv_color_t color) {
    lv_obj_t* l = lv_label_create(parent);
    lv_label_set_text(l, text);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, color, 0);
    return l;
}

lv_obj_t* button(lv_obj_t* parent, const char* text, lv_event_cb_t cb, void* user, int w, int h) {
    lv_obj_t* b = lv_button_create(parent);
    if (w) lv_obj_set_width(b, w);
    if (h) lv_obj_set_height(b, h);
    lv_obj_t* l = label(b, text, fonts().body);
    lv_obj_center(l);
    if (cb) lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, user);
    return b;
}

void setText(lv_obj_t* l, const std::string& t) {
    if (strcmp(lv_label_get_text(l), t.c_str()) != 0) lv_label_set_text(l, t.c_str());
}

void show(lv_obj_t* o, bool on) {
    if (on == !lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN)) return;
    if (on) lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
}

void setDisabled(lv_obj_t* o, bool off) {
    if (off) lv_obj_add_state(o, LV_STATE_DISABLED);
    else lv_obj_remove_state(o, LV_STATE_DISABLED);
}

}  // namespace ui
