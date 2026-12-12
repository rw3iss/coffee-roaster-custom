#include "Ui.h"
#include <Arduino.h>
#include <lvgl.h>
#include <cmath>
#include <string>
#include <vector>
#include "Display.h"
#include "Theme.h"
#include "app/App.h"

namespace ui {

using namespace roaster;

namespace {

constexpr uint32_t kRefreshMs = 250, kChartMs = 2000, kPanelMs = 20;
constexpr int kChartPoints = 240;

App& app() { return App::instance(); }

bool send(CommandType t, float value = 0, Mark mark = Mark::FirstCrack) {
    Command c;
    c.type = t;
    c.value = value;
    c.mark = mark;
    std::string why;
    return app().command(c, why);
}

std::string temp(float c, bool f, bool ok = true) {
    if (!ok) return "--";
    char b[16];
    snprintf(b, sizeof b, "%.0f\xC2\xB0", f ? c * 9 / 5 + 32 : c);
    return b;
}

std::string clock(float sec) {
    const int s = int(std::max(0.0f, sec));
    char b[12];
    snprintf(b, sizeof b, "%d:%02d", s / 60, s % 60);
    return b;
}

// ------------------------------------------------------------------------------------------------ widgets
lv_obj_t* label(lv_obj_t* parent, const char* text, const lv_font_t* font = nullptr, lv_color_t color = theme::text()) {
    lv_obj_t* l = lv_label_create(parent);
    lv_label_set_text(l, text);
    if (font) lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, color, 0);
    return l;
}

lv_obj_t* row(lv_obj_t* parent, int height) {
    lv_obj_t* r = lv_obj_create(parent);
    lv_obj_remove_style_all(r);
    lv_obj_set_size(r, LV_PCT(100), height);
    lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(r, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(r, 6, 0);
    return r;
}

lv_obj_t* button(lv_obj_t* parent, const char* text, lv_event_cb_t cb, void* user = nullptr, int width = 0) {
    lv_obj_t* b = lv_button_create(parent);
    if (width) lv_obj_set_width(b, width);
    lv_obj_set_height(b, LV_PCT(100));
    lv_obj_t* l = lv_label_create(b);
    lv_label_set_text(l, text);
    lv_obj_center(l);
    lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, user);
    return b;
}

void setButtonText(lv_obj_t* b, const char* text) { lv_label_set_text(lv_obj_get_child(b, 0), text); }

lv_obj_t* chip(lv_obj_t* parent, const char* text) {
    lv_obj_t* c = label(parent, text, &lv_font_montserrat_12);
    lv_obj_set_style_pad_hor(c, 6, 0);
    lv_obj_set_style_pad_ver(c, 3, 0);
    lv_obj_set_style_radius(c, 6, 0);
    lv_obj_set_style_bg_opa(c, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(c, theme::chipOff(), 0);
    return c;
}

void setChip(lv_obj_t* c, const char* text, bool on, lv_color_t onColor = theme::accent()) {
    lv_label_set_text(c, text);
    lv_obj_set_style_bg_color(c, on ? onColor : theme::chipOff(), 0);
    lv_obj_set_style_text_color(c, on ? theme::bg() : theme::muted(), 0);
}

lv_obj_t* chart(lv_obj_t* parent, int w, int h) {
    lv_obj_t* c = lv_chart_create(parent);
    lv_obj_set_size(c, w, h);
    lv_chart_set_type(c, LV_CHART_TYPE_LINE);
    lv_chart_set_point_count(c, kChartPoints);
    lv_chart_set_range(c, LV_CHART_AXIS_PRIMARY_Y, 0, 250);
    lv_chart_set_div_line_count(c, 6, 8);
    lv_obj_set_style_size(c, 0, 0, LV_PART_INDICATOR);  // lines only, no point dots
    lv_obj_set_style_line_width(c, 2, LV_PART_ITEMS);
    lv_obj_set_style_bg_color(c, theme::panel(), 0);
    lv_obj_set_style_border_width(c, 0, 0);
    lv_obj_set_style_pad_all(c, 4, 0);
    return c;
}

// ------------------------------------------------------------------------------------------------ Roast tab
struct RoastTab {
    lv_obj_t *phase, *profile, *timer, *bt, *beans, *et, *sp, *ror, *heat, *notice, *chart;
    lv_chart_series_t *sBt, *sEt, *sSp, *sB1, *sB2;
    bool twoBeans = false;
    lv_obj_t *cDrum, *cFan, *cConv, *cCool, *cEject, *cLight, *cAux;
    lv_obj_t *primary, *mark, *minus, *plus, *stop;
    Phase shownPhase = Phase::Fault;

    static void onPrimary(lv_event_t*) {
        Snapshot s;
        app().snapshot(s);
        switch (s.phase) {
        case Phase::Idle:
        case Phase::Done: send(CommandType::Preheat); break;
        case Phase::Preheat:
        case Phase::Ready: send(CommandType::Charge); break;
        case Phase::Roasting: send(CommandType::Drop); break;
        case Phase::Fault: send(CommandType::Reset); break;
        default: break;
        }
    }
    static void onMark(lv_event_t*) {
        // Each press marks the next event: dry end, first crack, first crack end, second crack.
        Snapshot s;
        app().snapshot(s);
        for (Mark m : {Mark::DryEnd, Mark::FirstCrack, Mark::FirstCrackEnd, Mark::SecondCrack})
            if (s.marks[size_t(m)] < 0) {
                send(CommandType::MarkEvent, 0, m);
                return;
            }
    }
    static void onMinus(lv_event_t*) { send(CommandType::AdjustSetpoint, -1); }
    static void onPlus(lv_event_t*) { send(CommandType::AdjustSetpoint, 1); }
    static void onStop(lv_event_t*) {
        Snapshot s;
        app().snapshot(s);
        send(s.alarm ? CommandType::Silence : CommandType::Stop);
    }

    void build(lv_obj_t* page) {
        lv_obj_set_flex_flow(page, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_style_pad_all(page, 6, 0);
        lv_obj_set_style_pad_row(page, 4, 0);

        lv_obj_t* top = row(page, 30);
        phase = chip(top, "IDLE");
        lv_obj_set_style_text_font(phase, &lv_font_montserrat_16, 0);
        profile = label(top, "", &lv_font_montserrat_14, theme::muted());
        lv_obj_set_flex_grow(profile, 1);
        timer = label(top, "0:00", &lv_font_montserrat_28);

        lv_obj_t* mid = row(page, 150);
        lv_obj_set_flex_align(mid, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
        lv_obj_t* left = lv_obj_create(mid);
        lv_obj_remove_style_all(left);
        lv_obj_set_size(left, 132, LV_PCT(100));
        lv_obj_set_flex_flow(left, LV_FLEX_FLOW_COLUMN);
        bt = label(left, "--", &lv_font_montserrat_40, theme::bt());
        beans = label(left, "", &lv_font_montserrat_12, theme::muted());
        lv_obj_set_width(beans, 132);
        lv_label_set_long_mode(beans, LV_LABEL_LONG_CLIP);
        lv_obj_add_flag(beans, LV_OBJ_FLAG_HIDDEN);
        et = label(left, "ET --", &lv_font_montserrat_20, theme::et());
        sp = label(left, "SP --", &lv_font_montserrat_16, theme::sp());
        ror = label(left, "RoR --", &lv_font_montserrat_14);
        heat = label(left, "Heat 0%", &lv_font_montserrat_14, theme::heat());

        lv_obj_t* chartBox = lv_obj_create(mid);
        lv_obj_remove_style_all(chartBox);
        lv_obj_set_size(chartBox, 328, LV_PCT(100));
        chart = ui::chart(chartBox, 328, 150);
        sSp = lv_chart_add_series(chart, theme::sp(), LV_CHART_AXIS_PRIMARY_Y);
        sB1 = lv_chart_add_series(chart, theme::bean1(), LV_CHART_AXIS_PRIMARY_Y);
        sB2 = lv_chart_add_series(chart, theme::bean2(), LV_CHART_AXIS_PRIMARY_Y);
        lv_chart_hide_series(chart, sB1, true);
        lv_chart_hide_series(chart, sB2, true);
        sEt = lv_chart_add_series(chart, theme::et(), LV_CHART_AXIS_PRIMARY_Y);
        sBt = lv_chart_add_series(chart, theme::bt(), LV_CHART_AXIS_PRIMARY_Y);
        notice = label(chartBox, "", &lv_font_montserrat_14);
        lv_obj_set_width(notice, 320);
        lv_label_set_long_mode(notice, LV_LABEL_LONG_DOT);
        lv_obj_align(notice, LV_ALIGN_TOP_LEFT, 6, 4);

        lv_obj_t* chips = row(page, 22);
        cDrum = chip(chips, "DRUM");
        cFan = chip(chips, "FAN");
        cConv = chip(chips, "CONV");
        cCool = chip(chips, "COOL");
        cEject = chip(chips, "EJECT");
        cLight = chip(chips, "LIGHT");
        cAux = chip(chips, "AUX");

        lv_obj_t* btns = row(page, 44);
        primary = button(btns, "Preheat", onPrimary, nullptr, 150);
        mark = button(btns, "Mark", onMark, nullptr, 90);
        minus = button(btns, LV_SYMBOL_MINUS, onMinus, nullptr, 50);
        plus = button(btns, LV_SYMBOL_PLUS, onPlus, nullptr, 50);
        stop = button(btns, "Stop", onStop, nullptr, 90);
        lv_obj_set_style_bg_color(stop, theme::danger(), 0);
    }

    void update(const Snapshot& s, const Settings& st) {
        const bool f = st.fahrenheit;
        setChip(phase, phaseName(s.phase), true, theme::phase(s.phase));
        lv_label_set_text(profile, s.profileName.c_str());
        lv_label_set_text(timer, clock(s.roastSec > 0 ? s.roastSec : s.phaseSec).c_str());
        lv_label_set_text(bt, temp(s.in.bt, f, s.in.btOk).c_str());
        const bool two = s.beanProbes == 2;
        if (two) {
            // "*" marks the probe BT follows (Settings beanMode); none = average.
            const char* m1 = s.beanMode == BeanMode::Bean1 ? "*" : "";
            const char* m2 = s.beanMode == BeanMode::Bean2 ? "*" : "";
            lv_label_set_text(beans, (std::string("B1") + m1 + " " + temp(s.in.probe[kBean1], f, s.in.probeOk[kBean1]) +
                                      "  B2" + m2 + " " + temp(s.in.probe[kBean2], f, s.in.probeOk[kBean2]))
                                         .c_str());
            lv_obj_set_style_text_color(beans, s.beanSplit ? theme::danger() : theme::muted(), 0);
        }
        if (two != twoBeans) {
            twoBeans = two;
            if (two) lv_obj_remove_flag(beans, LV_OBJ_FLAG_HIDDEN);
            else lv_obj_add_flag(beans, LV_OBJ_FLAG_HIDDEN);
            lv_chart_hide_series(chart, sB1, !two);
            lv_chart_hide_series(chart, sB2, !two);
        }
        lv_label_set_text(et, ("ET " + temp(s.in.et, f, s.in.etOk)).c_str());
        if (s.setpoint > 0) {
            std::string t = "SP " + temp(s.setpoint, f);
            if (s.setpointOffset != 0) {
                char off[12];
                snprintf(off, sizeof off, " (%+d)", int(s.setpointOffset));
                t += off;
            }
            lv_label_set_text(sp, t.c_str());
        } else {
            lv_label_set_text(sp, "SP --");
        }
        lv_label_set_text_fmt(ror, "RoR %.1f/min", double(f ? s.ror * 9 / 5 : s.ror));
        if (s.in.ampsOk) lv_label_set_text_fmt(heat, "Heat %d%%  %.1fA", int(s.out.heatPct), double(s.in.heaterAmps));
        else lv_label_set_text_fmt(heat, "Heat %d%%", int(s.out.heatPct));

        char b[24];
        snprintf(b, sizeof b, "DRUM %d%%", s.out.drum);
        setChip(cDrum, s.out.drum ? (s.out.drum < 100 ? b : "DRUM") : "DRUM", s.out.drum > 0);
        snprintf(b, sizeof b, "FAN %d%%", s.out.exhaustFan);
        setChip(cFan, b, s.out.exhaustFan > 0);
        snprintf(b, sizeof b, "CONV %d%%", s.out.convectionFan);
        setChip(cConv, b, s.out.convectionFan > 0);
        setChip(cCool, "COOL", s.out.coolMotor > 0 || s.out.coolFan > 0, theme::sp());
        setChip(cEject, "EJECT", s.out.eject, theme::heat());
        setChip(cLight, "LIGHT", s.out.light > 0);
        setChip(cAux, "AUX", s.out.aux);

        const bool faulted = s.phase == Phase::Fault;
        lv_label_set_text(notice, faulted ? (std::string("FAULT: ") + faultName(s.fault)).c_str() : s.notice.c_str());
        lv_obj_set_style_text_color(notice, faulted ? theme::danger() : theme::muted(), 0);

        const char* action = "Preheat";
        bool can = true;
        switch (s.phase) {
        case Phase::Preheat: action = "Charge"; break;
        case Phase::Ready: action = "Charge!"; break;
        case Phase::Roasting: action = "Drop"; break;
        case Phase::Fault: action = "Reset"; break;
        case Phase::Dropping:
        case Phase::Cooling: action = "Cooling"; can = false; break;
        case Phase::Manual: action = "Manual"; can = false; break;
        default: break;
        }
        setButtonText(primary, action);
        if (can) lv_obj_remove_state(primary, LV_STATE_DISABLED);
        else lv_obj_add_state(primary, LV_STATE_DISABLED);
        const bool roasting = s.phase == Phase::Roasting;
        for (lv_obj_t* o : {mark, minus, plus}) {
            if (roasting || (o != mark && (s.phase == Phase::Preheat || s.phase == Phase::Ready))) lv_obj_remove_state(o, LV_STATE_DISABLED);
            else lv_obj_add_state(o, LV_STATE_DISABLED);
        }
        setButtonText(stop, s.alarm ? "Silence" : "Stop");
        shownPhase = s.phase;
    }

    // The chart: the whole roast so far plus the planned setpoint curve ahead (from the profile).
    void updateChart() {
        const Profile p = app().profile();
        app().withLog([&](const RoastLog& log) {
            const size_t n = log.samples.size();
            const float logEnd = n ? float(log.samples.back().t) : 0;
            const float chargeAt = log.chargeAt >= 0 ? log.chargeAt : logEnd;
            const float total = std::max(logEnd + 30, chargeAt + p.drop.maxSec + 60);
            size_t j = 0;
            for (int i = 0; i < kChartPoints; ++i) {
                const float t = total * float(i) / float(kChartPoints - 1);
                while (j + 1 < n && log.samples[j + 1].t <= t) ++j;
                const bool have = n && t <= logEnd;
                lv_chart_set_value_by_id(chart, sBt, i, have && log.samples[j].bt ? log.samples[j].bt / 10 : LV_CHART_POINT_NONE);
                lv_chart_set_value_by_id(chart, sEt, i, have && log.samples[j].et ? log.samples[j].et / 10 : LV_CHART_POINT_NONE);
                lv_chart_set_value_by_id(chart, sB1, i, have && twoBeans && log.samples[j].b1 ? log.samples[j].b1 / 10 : LV_CHART_POINT_NONE);
                lv_chart_set_value_by_id(chart, sB2, i, have && twoBeans && log.samples[j].b2 ? log.samples[j].b2 / 10 : LV_CHART_POINT_NONE);
                const float sp = t < chargeAt ? p.preheat.temp : p.setpointAt(t - chargeAt);
                lv_chart_set_value_by_id(chart, sSp, i, n ? int32_t(sp) : LV_CHART_POINT_NONE);
            }
        });
        lv_chart_refresh(chart);
    }
};

// ------------------------------------------------------------------------------------------------ Profiles tab
struct ProfilesTab {
    lv_obj_t *list, *title, *details, *chart, *use;
    lv_chart_series_t *sTemp, *sFan;
    std::vector<services::ProfileInfo> items;
    std::string shown;
    uint32_t version = 0;

    static void onItem(lv_event_t* e);
    static void onUse(lv_event_t* e);

    void build(lv_obj_t* page) {
        lv_obj_set_flex_flow(page, LV_FLEX_FLOW_ROW);
        lv_obj_set_style_pad_all(page, 6, 0);
        list = lv_list_create(page);
        lv_obj_set_size(list, 170, LV_PCT(100));
        lv_obj_t* right = lv_obj_create(page);
        lv_obj_remove_style_all(right);
        lv_obj_set_flex_grow(right, 1);
        lv_obj_set_height(right, LV_PCT(100));
        lv_obj_set_flex_flow(right, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_style_pad_left(right, 8, 0);
        lv_obj_set_style_pad_row(right, 4, 0);
        title = label(right, "", &lv_font_montserrat_20);
        details = label(right, "", &lv_font_montserrat_12, theme::muted());
        chart = ui::chart(right, 280, 120);
        lv_chart_set_point_count(chart, 60);
        sTemp = lv_chart_add_series(chart, theme::sp(), LV_CHART_AXIS_PRIMARY_Y);
        sFan = lv_chart_add_series(chart, theme::accent(), LV_CHART_AXIS_SECONDARY_Y);
        lv_chart_set_range(chart, LV_CHART_AXIS_SECONDARY_Y, 0, 100);
        lv_obj_t* r = row(right, 40);
        use = button(r, "Use this profile", onUse, this, 200);
        label(right, "Edit profiles in the app (USB / Bluetooth).", &lv_font_montserrat_12, theme::muted());
    }

    void show(const std::string& id) {
        Profile p;
        std::string err;
        if (!app().storage().loadProfile(id, p, err)) return;
        shown = id;
        lv_label_set_text(title, p.name.c_str());
        lv_label_set_text_fmt(details, "Charge %.0f C  |  Drop %s, max %d:%02d  |  %d points\n%s", double(p.preheat.temp),
                              p.drop.temp > 0 ? (std::to_string(int(p.drop.temp)) + " C").c_str() : "by time",
                              int(p.drop.maxSec) / 60, int(p.drop.maxSec) % 60, int(p.temp.points.size()), p.notes.c_str());
        for (int i = 0; i < 60; ++i) {
            const float t = p.drop.maxSec * float(i) / 59;
            lv_chart_set_value_by_id(chart, sTemp, i, int32_t(p.setpointAt(t)));
            lv_chart_set_value_by_id(chart, sFan, i, int32_t(p.fanAt(t)));
        }
        lv_chart_refresh(chart);
        const bool active = app().profile().id == id;
        setButtonText(use, active ? "Active profile" : "Use this profile");
        if (active) lv_obj_add_state(use, LV_STATE_DISABLED);
        else lv_obj_remove_state(use, LV_STATE_DISABLED);
    }

    void refresh() {
        if (version == app().profilesVersion()) return;
        version = app().profilesVersion();
        items = app().storage().listProfiles();
        lv_obj_clean(list);
        const std::string active = app().profile().id;
        for (size_t i = 0; i < items.size(); ++i) {
            lv_obj_t* b = lv_list_add_button(list, items[i].id == active ? LV_SYMBOL_OK : nullptr, items[i].name.c_str());
            lv_obj_add_event_cb(b, onItem, LV_EVENT_CLICKED, reinterpret_cast<void*>(i));
        }
        show(shown.empty() ? active : shown);
    }
};
ProfilesTab gProfiles;

void ProfilesTab::onItem(lv_event_t* e) {
    const size_t i = reinterpret_cast<size_t>(lv_event_get_user_data(e));
    if (i < gProfiles.items.size()) gProfiles.show(gProfiles.items[i].id);
}
void ProfilesTab::onUse(lv_event_t*) {
    std::string why;
    app().selectProfile(gProfiles.shown, why);
}

// ------------------------------------------------------------------------------------------------ Manual tab
struct ManualTab {
    struct Slider {
        CommandType cmd;
        lv_obj_t *slider, *value;
    };
    lv_obj_t* toggle;
    lv_obj_t *eject, *aux;
    std::vector<Slider> sliders;

    static void onToggle(lv_event_t* e) {
        send(CommandType::Manual, lv_obj_has_state(static_cast<lv_obj_t*>(lv_event_get_target(e)), LV_STATE_CHECKED) ? 1 : 0);
    }
    static void onSlider(lv_event_t* e) {
        lv_obj_t* s = static_cast<lv_obj_t*>(lv_event_get_target(e));
        send(CommandType(reinterpret_cast<uintptr_t>(lv_event_get_user_data(e))), float(lv_slider_get_value(s)));
    }
    static void onSwitch(lv_event_t* e) {
        lv_obj_t* s = static_cast<lv_obj_t*>(lv_event_get_target(e));
        send(CommandType(reinterpret_cast<uintptr_t>(lv_event_get_user_data(e))), lv_obj_has_state(s, LV_STATE_CHECKED) ? 100 : 0);
    }

    lv_obj_t* addSwitch(lv_obj_t* parent, const char* text, CommandType cmd) {
        label(parent, text);
        lv_obj_t* sw = lv_switch_create(parent);
        lv_obj_add_event_cb(sw, onSwitch, LV_EVENT_VALUE_CHANGED, reinterpret_cast<void*>(uintptr_t(cmd)));
        return sw;
    }

    void build(lv_obj_t* page) {
        lv_obj_set_flex_flow(page, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_style_pad_all(page, 8, 0);
        lv_obj_set_style_pad_row(page, 6, 0);
        lv_obj_t* top = row(page, 32);
        label(top, "Manual control", &lv_font_montserrat_16);
        toggle = lv_switch_create(top);
        lv_obj_add_event_cb(toggle, onToggle, LV_EVENT_VALUE_CHANGED, nullptr);
        eject = addSwitch(top, "  Eject", CommandType::SetEject);
        aux = addSwitch(top, "  Aux", CommandType::SetAux);
        const struct {
            const char* name;
            CommandType cmd;
        } defs[] = {{"Heater", CommandType::SetHeat},      {"Exhaust fan", CommandType::SetFan},
                    {"Drum", CommandType::SetDrum},        {"Convection", CommandType::SetConvection},
                    {"Cool fan", CommandType::SetCoolFan}, {"Cool stirrer", CommandType::SetCoolMotor},
                    {"Light", CommandType::SetLight}};
        for (const auto& d : defs) {
            lv_obj_t* r = row(page, 24);
            lv_obj_t* n = label(r, d.name);
            lv_obj_set_width(n, 100);
            lv_obj_t* s = lv_slider_create(r);
            lv_obj_set_flex_grow(s, 1);
            lv_slider_set_range(s, 0, 100);
            lv_obj_add_event_cb(s, onSlider, LV_EVENT_RELEASED, reinterpret_cast<void*>(uintptr_t(d.cmd)));
            lv_obj_t* v = label(r, "0%");
            lv_obj_set_width(v, 44);
            sliders.push_back({d.cmd, s, v});
        }
    }

    void update(const Snapshot& s) {
        const bool manual = s.phase == Phase::Manual;
        if (manual != lv_obj_has_state(toggle, LV_STATE_CHECKED)) {
            if (manual) lv_obj_add_state(toggle, LV_STATE_CHECKED);
            else lv_obj_remove_state(toggle, LV_STATE_CHECKED);
        }
        for (Slider& sl : sliders) {
            int v = 0;
            switch (sl.cmd) {
            case CommandType::SetHeat: v = int(s.out.heatPct); break;
            case CommandType::SetFan: v = s.out.exhaustFan; break;
            case CommandType::SetDrum: v = s.out.drum; break;
            case CommandType::SetConvection: v = s.out.convectionFan; break;
            case CommandType::SetCoolFan: v = s.out.coolFan; break;
            case CommandType::SetCoolMotor: v = s.out.coolMotor; break;
            case CommandType::SetLight: v = s.out.light; break;
            default: break;
            }
            lv_label_set_text_fmt(sl.value, "%d%%", v);
            const bool enabled = manual || sl.cmd == CommandType::SetLight;
            if (enabled) lv_obj_remove_state(sl.slider, LV_STATE_DISABLED);
            else lv_obj_add_state(sl.slider, LV_STATE_DISABLED);
            if (!lv_obj_has_state(sl.slider, LV_STATE_PRESSED)) lv_slider_set_value(sl.slider, v, LV_ANIM_OFF);
        }
        if (manual) lv_obj_remove_state(eject, LV_STATE_DISABLED);
        else lv_obj_add_state(eject, LV_STATE_DISABLED);
    }
};

// ------------------------------------------------------------------------------------------------ Settings tab
struct SettingsTab {
    lv_obj_t *info, *units, *beanMode;

    static void onBeanMode(lv_event_t* e) {
        Settings s = app().settings();
        s.beanMode = BeanMode(lv_dropdown_get_selected(static_cast<lv_obj_t*>(lv_event_get_target(e))));
        std::string why;
        app().updateSettings(s, why);
    }
    static void onUnits(lv_event_t*) {
        Settings s = app().settings();
        s.fahrenheit = !s.fahrenheit;
        std::string why;
        app().updateSettings(s, why);
    }

    void build(lv_obj_t* page) {
        lv_obj_set_flex_flow(page, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_style_pad_all(page, 8, 0);
        info = label(page, "", &lv_font_montserrat_14);
        lv_obj_t* r = row(page, 40);
        units = button(r, "Units: C", onUnits, nullptr, 140);
        label(r, "  BT from");
        beanMode = lv_dropdown_create(r);
        lv_dropdown_set_options_static(beanMode, "Average\nBean 1\nBean 2");  // order of roaster::BeanMode
        lv_obj_set_width(beanMode, 130);
        lv_obj_add_event_cb(beanMode, onBeanMode, LV_EVENT_VALUE_CHANGED, nullptr);
        label(page, "Change other settings from the app (USB / Bluetooth).", &lv_font_montserrat_12, theme::muted());
    }

    void update(const Snapshot& s, const Settings& st) {
        const board::Caps& c = app().board().caps();
        bool ble = false, usb = false;
        for (services::Link* l : app().links()) {
            if (!strcmp(l->name(), "ble")) ble = l->connected();
            if (!strcmp(l->name(), "usb")) usb = l->connected();
        }
        std::string probes;
        const char* names[] = {"Bean 1", "Bean 2", "Env"};
        for (int i = 0; i < kProbeCount; ++i) {
            probes += names[i];
            probes += ": ";
            probes += !c.probe[i] ? "not fitted" : s.in.probeOk[i] ? temp(s.in.probe[i], st.fahrenheit) : "no reading";
            probes += i + 1 < kProbeCount ? "   " : "";
        }
        char amps[16] = "off";
        if (st.currentSensor) snprintf(amps, sizeof amps, "%.1f A", double(s.in.heaterAmps));
        lv_label_set_text_fmt(info,
                              "%s  (board %s, firmware %s)\n"
                              "USB: %s    Bluetooth: %s\n"
                              "%s\n"
                              "Board %.0f C    Heater current: %s\n"
                              "PID  kp %.2f  ki %.3f  kd %.1f    Heaters: %d\n"
                              "Limits: BT %.0f C, ET %.0f C\n"
                              "Storage: %u / %u KB    Last log: %s",
                              st.deviceName.c_str(), board::kPins.name, App::kFirmwareVersion, usb ? "connected" : "-",
                              ble ? "connected" : "advertising", probes.c_str(), double(s.in.boardTemp),
                              amps,
                              double(st.pid.kp), double(st.pid.ki), double(st.pid.kd), st.heaterCount, double(st.maxBt),
                              double(st.maxEt), unsigned(app().storage().usedBytes() / 1024),
                              unsigned(app().storage().totalBytes() / 1024),
                              app().lastLogName().empty() ? "-" : app().lastLogName().c_str());
        setButtonText(units, st.fahrenheit ? "Units: F" : "Units: C");
        if (!lv_dropdown_is_open(beanMode) && lv_dropdown_get_selected(beanMode) != uint32_t(st.beanMode))
            lv_dropdown_set_selected(beanMode, uint32_t(st.beanMode));
        if (st.beanProbes == 2) lv_obj_remove_state(beanMode, LV_STATE_DISABLED);
        else lv_obj_add_state(beanMode, LV_STATE_DISABLED);
    }
};

// ------------------------------------------------------------------------------------------------ front panel
struct Panel {
    uint8_t held = 0;

    void poll(const Snapshot& s) {
        board::Board& b = app().board();
        if (!b.caps().panel) return;
        uint8_t now = 0;
        if (b.readButtons(now)) {
            const uint8_t pressed = now & ~held;
            held = now;
            using namespace board::panel;
            auto hit = [&](Button k) { return pressed & (1u << k); };
            if (hit(Start)) RoastTab::onPrimary(nullptr);
            if (hit(Heat) && s.phase == Phase::Roasting) RoastTab::onMark(nullptr);
            if (hit(Drum) && s.phase == Phase::Manual) send(CommandType::SetDrum, s.out.drum ? 0 : 100);
            if (hit(Fan) && s.phase == Phase::Manual) send(CommandType::SetFan, float((s.out.exhaustFan + 25) % 125));
            if (hit(Cool)) send(CommandType::Cool);
            if (hit(Eject) && s.phase == Phase::Roasting) send(CommandType::Drop);
            if (hit(EncoderPush)) send(CommandType::Silence);
        }
        if (const int steps = b.encoderSteps()) {
            if (s.phase == Phase::Manual) send(CommandType::SetHeat, s.out.heatPct + steps * 5);
            else send(CommandType::AdjustSetpoint, float(steps));
        }
        using namespace board::panel;
        uint8_t leds = 0;
        const bool running = s.phase != Phase::Idle && s.phase != Phase::Done && s.phase != Phase::Fault;
        if (running) leds |= 1u << LedStart;
        if (s.out.heat1 || s.out.heat2) leds |= 1u << LedHeat;
        if (s.out.drum) leds |= 1u << LedDrum;
        if (s.out.exhaustFan) leds |= 1u << LedFan;
        if (s.out.coolMotor || s.out.coolFan) leds |= 1u << LedCool;
        if (s.out.eject) leds |= 1u << LedEject;
        if ((s.alarm || s.phase == Phase::Fault) && (millis() / 400) % 2) leds |= 1u << LedAlarm;
        b.setLeds(leds);
    }
};

RoastTab gRoast;
ManualTab gManual;
SettingsTab gSettings;
Panel gPanel;

void build() {
    theme::apply();
    lv_obj_t* tabs = lv_tabview_create(lv_screen_active());
    lv_tabview_set_tab_bar_position(tabs, LV_DIR_BOTTOM);
    lv_tabview_set_tab_bar_size(tabs, 40);
    lv_obj_set_style_bg_color(tabs, theme::bg(), 0);
    gRoast.build(lv_tabview_add_tab(tabs, "Roast"));
    gProfiles.build(lv_tabview_add_tab(tabs, "Profiles"));
    gManual.build(lv_tabview_add_tab(tabs, "Manual"));
    gSettings.build(lv_tabview_add_tab(tabs, "Settings"));
}

void task(void*) {
    const bool screen = beginDisplay();
    if (screen) build();
    uint32_t lastRefresh = 0, lastChart = 0, lastPanel = 0;
    Snapshot s;
    for (;;) {
        const uint32_t now = millis();
        if (now - lastPanel >= kPanelMs || now - lastRefresh >= kRefreshMs) app().snapshot(s);
        if (now - lastPanel >= kPanelMs) {
            lastPanel = now;
            gPanel.poll(s);
        }
        if (screen) {
            if (now - lastRefresh >= kRefreshMs) {
                lastRefresh = now;
                const Settings st = app().settings();
                gRoast.update(s, st);
                gManual.update(s);
                gSettings.update(s, st);
                gProfiles.refresh();
            }
            if (now - lastChart >= kChartMs) {
                lastChart = now;
                gRoast.updateChart();
            }
            lv_timer_handler();
        }
        vTaskDelay(pdMS_TO_TICKS(5));
    }
}

}  // namespace

void start() { xTaskCreatePinnedToCore(task, "ui", 16384, nullptr, 2, nullptr, 0); }

}  // namespace ui
