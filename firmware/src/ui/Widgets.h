// Shared pieces of the screen: fonts per Display > Font size, formatting, small widget helpers, commands.
#pragma once
#include <lvgl.h>
#include <string>
#include "Theme.h"
#include "roaster/Command.h"
#include "roaster/Controller.h"

class App;

namespace ui {

App& app();

struct Fonts {
    const lv_font_t* huge;   // bean temperature
    const lv_font_t* value;  // tile values
    const lv_font_t* mid;    // other readouts, titles
    const lv_font_t* body;   // lists, buttons
    const lv_font_t* small;  // captions
};
const Fonts& fonts();
void setFontScale(int scale);  // 0 small, 1 normal, 2 large

// The latest snapshot and settings (UI task only).
struct State {
    roaster::Snapshot s;
    roaster::Settings st;
};
State& state();

// Sends a command; a refusal shows as a toast.
bool send(roaster::CommandType t, float value = 0, roaster::Mark mark = roaster::Mark::FirstCrack);
void toast(const std::string& text);  // short message over the screen (MainScreen draws it)

// Formatting in the user's units and decimals.
float toUnits(float c, const roaster::Settings& st);
float deltaToUnits(float c, const roaster::Settings& st);
std::string temp(float c, const roaster::Settings& st, bool ok = true, bool decimals = true);
std::string clock(float sec);

lv_obj_t* box(lv_obj_t* parent, int x, int y, int w, int h, lv_color_t bg, int radius = 6);
lv_obj_t* label(lv_obj_t* parent, const char* text, const lv_font_t* font, lv_color_t color = theme::text());
lv_obj_t* button(lv_obj_t* parent, const char* text, lv_event_cb_t cb, void* user = nullptr, int w = 0, int h = 0);
void setText(lv_obj_t* l, const std::string& t);  // only when it changed (saves redraws)
void show(lv_obj_t* o, bool on);
void setDisabled(lv_obj_t* o, bool off);

}  // namespace ui
