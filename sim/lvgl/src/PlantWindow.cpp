// The plant window: what the simulated roaster is really doing (true bean / drum temperature, heater power,
// moisture, cracks), and its controls (batch, room, mains, probe and heater faults). A second LVGL display in
// its own SDL window; built and updated on the UI task.
#include <lvgl.h>
#include <SDL2/SDL.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include "Arduino.h"
#include "Plant.h"
#include "Sim.h"
#include "app/App.h"

using namespace roaster;

namespace {

constexpr int kW = 800, kH = 430, kPoints = 900;  // 15 min at one point per simulated second
constexpr int kChartW = 520, kChartH = 250;

lv_display_t* gDisp = nullptr;
lv_obj_t *gChart, *gInfo, *gBeansBtn, *gPauseBtn, *gSpeedBtn;
lv_chart_series_t *gBean, *gBeanProbe, *gDrum, *gHeat, *gFan;
struct SliderRow {
    lv_obj_t *slider, *label;
    float sim::PlantParams::*field;
    const char* fmt;
};
SliderRow gSliders[3];
struct Check {
    lv_obj_t* box;
    const char* text;
    bool* (*field)(sim::PlantParams&);
};
Check gChecks[] = {
    {nullptr, "Auto charge (beans in at Charge)", [](sim::PlantParams& p) { return &p.autoCharge; }},
    {nullptr, "Bean 1 probe open (F5)", [](sim::PlantParams& p) { return &p.openProbe[kBean1]; }},
    {nullptr, "Bean 2 probe open (F6)", [](sim::PlantParams& p) { return &p.openProbe[kBean2]; }},
    {nullptr, "Env probe open (F7)", [](sim::PlantParams& p) { return &p.openProbe[kEnv]; }},
    {nullptr, "Heater stuck on (F9)", [](sim::PlantParams& p) { return &p.heaterStuckOn; }},
    {nullptr, "Heater dead (F10)", [](sim::PlantParams& p) { return &p.heaterDead; }},
    {nullptr, "Noisy probes (F11)", [](sim::PlantParams& p) { return &p.noisyProbes; }},
};

lv_obj_t* label(lv_obj_t* parent, const char* text, int x, int y, lv_color_t color = lv_color_hex(0xC8CDD3)) {
    lv_obj_t* l = lv_label_create(parent);
    lv_label_set_text(l, text);
    lv_obj_set_pos(l, x, y);
    lv_obj_set_style_text_color(l, color, 0);
    lv_obj_set_style_text_font(l, &lv_font_montserrat_12, 0);
    return l;
}

lv_obj_t* button(lv_obj_t* parent, const char* text, int x, int y, int w, lv_event_cb_t cb) {
    lv_obj_t* b = lv_button_create(parent);
    lv_obj_set_pos(b, x, y);
    lv_obj_set_size(b, w, 30);
    lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, nullptr);
    lv_obj_t* l = lv_label_create(b);
    lv_label_set_text(l, text);
    lv_obj_set_style_text_font(l, &lv_font_montserrat_12, 0);
    lv_obj_center(l);
    return b;
}

void setButtonText(lv_obj_t* b, const char* text) { lv_label_set_text(lv_obj_get_child(b, 0), text); }

void onSlider(lv_event_t* e) {
    auto* row = static_cast<SliderRow*>(lv_event_get_user_data(e));
    sim::PlantParams p = sim::Plant::get().params();
    p.*(row->field) = float(lv_slider_get_value(row->slider));
    sim::Plant::get().setParams(p);
}

void onCheck(lv_event_t* e) {
    auto* c = static_cast<Check*>(lv_event_get_user_data(e));
    sim::PlantParams p = sim::Plant::get().params();
    *c->field(p) = lv_obj_has_state(c->box, LV_STATE_CHECKED);
    sim::Plant::get().setParams(p);
}

void build() {
    lv_obj_t* scr = lv_display_get_screen_active(gDisp);
    lv_obj_set_style_bg_color(scr, lv_color_hex(0x15181C), 0);
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

    label(scr, "300", 6, 8);
    label(scr, "200", 6, 8 + kChartH / 3);
    label(scr, "100", 6, 8 + 2 * kChartH / 3);
    label(scr, "0 C", 6, kChartH - 4);
    gChart = lv_chart_create(scr);
    lv_obj_set_pos(gChart, 34, 8);
    lv_obj_set_size(gChart, kChartW, kChartH);
    lv_chart_set_type(gChart, LV_CHART_TYPE_LINE);
    lv_chart_set_point_count(gChart, kPoints);
    lv_chart_set_range(gChart, LV_CHART_AXIS_PRIMARY_Y, 0, 300);
    lv_chart_set_range(gChart, LV_CHART_AXIS_SECONDARY_Y, 0, 300);  // percent x 3: 100 % at the top line
    lv_chart_set_div_line_count(gChart, 4, 6);
    lv_chart_set_update_mode(gChart, LV_CHART_UPDATE_MODE_SHIFT);
    lv_obj_set_style_size(gChart, 0, 0, LV_PART_INDICATOR);
    lv_obj_set_style_line_width(gChart, 2, LV_PART_ITEMS);
    lv_obj_set_style_bg_color(gChart, lv_color_hex(0x1D2126), 0);
    lv_obj_set_style_border_width(gChart, 0, 0);
    lv_obj_set_style_pad_all(gChart, 0, 0);
    gHeat = lv_chart_add_series(gChart, lv_color_hex(0x6E5A2A), LV_CHART_AXIS_SECONDARY_Y);
    gFan = lv_chart_add_series(gChart, lv_color_hex(0x2E6378), LV_CHART_AXIS_SECONDARY_Y);
    gDrum = lv_chart_add_series(gChart, lv_color_hex(0xE0533D), LV_CHART_AXIS_PRIMARY_Y);
    gBeanProbe = lv_chart_add_series(gChart, lv_color_hex(0x8FD16A), LV_CHART_AXIS_PRIMARY_Y);
    gBean = lv_chart_add_series(gChart, lv_color_hex(0xF2A33A), LV_CHART_AXIS_PRIMARY_Y);
    label(scr, "-15 min", 34, kChartH + 10);
    label(scr, "now", 34 + kChartW - 24, kChartH + 10);
    int x = 100;
    const struct {
        const char* t;
        uint32_t c;
    } legend[] = {{"beans (true)", 0xF2A33A}, {"bean probe", 0x8FD16A}, {"drum / ET", 0xE0533D}, {"heat %", 0xB0934A}, {"fan %", 0x4FA3C4}};
    for (const auto& l : legend) {
        label(scr, l.t, x, kChartH + 10, lv_color_hex(l.c));
        x += 30 + int(strlen(l.t)) * 6;
    }

    gInfo = label(scr, "", 8, kChartH + 32);
    lv_obj_set_style_text_font(gInfo, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_line_space(gInfo, 3, 0);

    // Controls (right column).
    const int cx = 576;
    gBeansBtn = button(scr, "Load beans (B)", cx, 8, 212, [](lv_event_t*) { sim::Plant::get().beansButton(); });
    gPauseBtn = button(scr, "Pause", cx, 44, 103, [](lv_event_t*) {
        sim::setPaused(!sim::paused());
        sim::log(sim::paused() ? "paused" : "running");
    });
    gSpeedBtn = button(scr, "x1", cx + 109, 44, 103, [](lv_event_t*) { sim::cycleSpeed(); });

    const struct {
        float sim::PlantParams::*field;
        int min, max;
        const char* fmt;
    } sliders[] = {{&sim::PlantParams::batchG, 50, 400, "Batch %.0f g"},
                   {&sim::PlantParams::roomC, 0, 40, "Room %.0f C"},
                   {&sim::PlantParams::mainsV, 100, 130, "Mains %.0f V"}};
    const sim::PlantParams p = sim::Plant::get().params();
    for (int i = 0; i < 3; ++i) {
        SliderRow& r = gSliders[i];
        r.field = sliders[i].field;
        r.fmt = sliders[i].fmt;
        r.label = label(scr, "", cx, 86 + i * 42);
        r.slider = lv_slider_create(scr);
        lv_obj_set_pos(r.slider, cx + 6, 104 + i * 42);
        lv_obj_set_size(r.slider, 196, 8);
        lv_slider_set_range(r.slider, sliders[i].min, sliders[i].max);
        lv_slider_set_value(r.slider, int32_t(p.*(r.field)), LV_ANIM_OFF);
        lv_obj_add_event_cb(r.slider, onSlider, LV_EVENT_VALUE_CHANGED, &r);
    }
    int y = 216;
    for (Check& c : gChecks) {
        c.box = lv_checkbox_create(scr);
        lv_checkbox_set_text(c.box, c.text);
        lv_obj_set_pos(c.box, cx, y);
        lv_obj_set_style_text_font(c.box, &lv_font_montserrat_12, 0);
        lv_obj_add_event_cb(c.box, onCheck, LV_EVENT_VALUE_CHANGED, &c);
        y += 28;
    }
}

}  // namespace

namespace sim {

lv_display_t* plantDisplay() { return gDisp; }

void plantWindowCreate() {
    gDisp = lv_sdl_window_create(kW, kH);
    if (!gDisp) return;
    lv_sdl_window_set_title(gDisp, "Roaster (PC sim): plant");
    lv_display_set_default(gDisp);
    lv_sdl_mouse_create();  // a pointer for this window
    build();
    plantWindowUpdate();
}

void togglePlantWindow() {
    if (!gDisp) return;
    SDL_Window* w = SDL_RenderGetWindow(static_cast<SDL_Renderer*>(lv_sdl_window_get_renderer(gDisp)));
    if (SDL_GetWindowFlags(w) & SDL_WINDOW_HIDDEN) SDL_ShowWindow(w);
    else SDL_HideWindow(w);
}

void plantWindowUpdate() {
    if (!gDisp) return;
    const PlantState s = Plant::get().state();
    const PlantParams p = Plant::get().params();

    // Chart: the last 15 simulated minutes, newest at the right.
    const std::deque<PlantSample> h = Plant::get().history();
    const int pad = kPoints - int(h.size());
    for (int i = 0; i < kPoints; ++i) {
        const int j = i - pad;
        auto v = [](float x) { return std::isnan(x) ? LV_CHART_POINT_NONE : int32_t(std::lround(x)); };
        if (j < 0) {
            for (lv_chart_series_t* ser : {gBean, gBeanProbe, gDrum, gHeat, gFan}) lv_chart_set_value_by_id(gChart, ser, i, LV_CHART_POINT_NONE);
            continue;
        }
        const PlantSample& x = h[size_t(j)];
        lv_chart_set_value_by_id(gChart, gBean, i, v(x.bean));
        lv_chart_set_value_by_id(gChart, gBeanProbe, i, v(x.beanProbe));
        lv_chart_set_value_by_id(gChart, gDrum, i, v(x.drum));
        lv_chart_set_value_by_id(gChart, gHeat, i, v(x.heatPct * 3));
        lv_chart_set_value_by_id(gChart, gFan, i, v(x.fanPct * 3));
    }
    lv_chart_refresh(gChart);

    // Facts.
    auto mmss = [](int32_t ms, char* out, size_t n) {
        if (ms < 0) snprintf(out, n, "-");
        else snprintf(out, n, "%d:%02d", ms / 60000, ms / 1000 % 60);
    };
    char fc[16], sc[16], since[16];
    mmss(s.firstCrackMs >= 0 && s.chargeMs >= 0 ? s.firstCrackMs - s.chargeMs : -1, fc, sizeof fc);
    mmss(s.secondCrackMs >= 0 && s.chargeMs >= 0 ? s.secondCrackMs - s.chargeMs : -1, sc, sizeof sc);
    mmss(s.chargeMs >= 0 ? int32_t(s.ms) - s.chargeMs : -1, since, sizeof since);
    const char* where = s.beansInDrum > 0 ? "in the drum" : s.beansInTray > 0 ? "in the cooling tray" : "none";
    char text[700];
    snprintf(text, sizeof text,
             "Heater  %4.0f W  %4.1f A   element %3.0f C   (heat %0.0f %%, master %s)\n"
             "Drum / air  %3.0f C      board (cold junction) %4.1f C\n"
             "Beans  %s:  %3.0f g   %5.1f C   RoR %+5.1f C/min   moisture %4.1f %%\n"
             "Tray  %3.0f g  %5.1f C      since charge %s   1st crack %s   2nd crack %s\n"
             "Roast level now: %s      outputs: drum %d %%  fan %d %%  conv %d %%  cool %d %%%s",
             double(s.powerW), double(s.amps), double(s.elementC), double(s.out.heatPct), s.out.master ? "on" : "off",
             double(s.drumC), double(s.boardC), where, double(s.beansInDrum), double(s.beanC), double(s.rorCPerMin),
             double(s.moisturePct), double(s.beansInTray), double(s.trayC), since, fc, sc,
             s.chargeMs >= 0 ? Plant::roastLevel(s.maxBeanC) : "-", s.out.drum, s.out.exhaustFan, s.out.convectionFan,
             s.out.coolFan, s.out.eject ? "  EJECT" : "");
    lv_label_set_text(gInfo, text);

    // Controls follow the keys too.
    setButtonText(gBeansBtn, s.beansInDrum <= 0 && s.beansInTray <= 0 ? "Load beans (B)" : s.beansInTray > 0 ? "Empty tray (B)" : "Beans in drum");
    setButtonText(gPauseBtn, paused() ? "Run (Space)" : "Pause (Space)");
    char sp[16];
    snprintf(sp, sizeof sp, "Speed x%d (T)", speed());
    setButtonText(gSpeedBtn, sp);
    for (SliderRow& r : gSliders) {
        char t[32];
        snprintf(t, sizeof t, r.fmt, double(p.*(r.field)));
        lv_label_set_text(r.label, t);
        if (!lv_obj_has_state(r.slider, LV_STATE_PRESSED)) lv_slider_set_value(r.slider, int32_t(p.*(r.field)), LV_ANIM_OFF);
    }
    for (Check& c : gChecks) {
        sim::PlantParams copy = p;
        const bool on = *c.field(copy);
        if (on != lv_obj_has_state(c.box, LV_STATE_CHECKED)) lv_obj_set_state(c.box, LV_STATE_CHECKED, on);
    }
}

}  // namespace sim
