#include "MainScreen.h"
#include <Arduino.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>
#include "Menu.h"
#include "Widgets.h"
#include "app/App.h"

namespace ui::mainscreen {

using namespace roaster;
namespace pnl = board::panel;

namespace {

// Layout (px). Body = readouts + chart + strip, or the idle view.
constexpr int kTopH = 26, kBodyY = 28, kBodyH = 188, kLeftW = 114, kChartX = 122, kChartW = 352, kChartH = 164;
constexpr int kStripY = kBodyY + kChartH + 4, kStripH = 20, kTileY = 220, kTileH = 96, kTileW = 114, kTileGap = 4;
constexpr int kChartPoints = 176, kChartPad = 4;
constexpr int kChartMinC = 40, kChartMaxC = 260, kRorMax = 30;
constexpr uint32_t kConfirmMs = 3000, kChooserMs = 4000, kAdjustMs = 6000, kSelectMs = 2500, kToastMs = 2500;
constexpr uint32_t kKnobHoldMs = 800;  // a knob's target follows the readback after this long without turning

enum class More : uint8_t { Conv, CoolFan, Stirrer, Light, Eject, Offset, Count };
constexpr int kMoreCount = int(More::Count);
const char* const kMoreName[] = {"Convection fan", "Cooling fan", "Stirrer", "Light", "Eject", "Target offset"};
const char* const kMoreTile[] = {"CONV", "COOL FAN", "STIRRER", "LIGHT", "EJECT", "OFFSET"};

enum class Confirm : uint8_t { None, Stop, Off, ResumeEStop };
enum class Chooser : uint8_t { Closed, Open, Adjust };

struct Tile {
    lv_obj_t *box, *name, *dot, *value, *sub, *bar;
};

struct Ui {
    // top bar
    lv_obj_t *chip, *chipText, *profile, *status, *clock;
    // roast view
    lv_obj_t *roastView, *bt, *beans, *et, *ror, *target, *note;
    lv_obj_t *chartBox, *chart;
    lv_chart_series_t *sSp, *sB1, *sB2, *sEt, *sRor, *sBt;
    lv_obj_t *markLine[5], *markLabel[5], *nowLine;
    lv_obj_t *seg[3], *segLabel[3];
    // idle view
    lv_obj_t *idleView, *idleTitle, *idleDetails, *idleReadings, *idleLast, *idleChart;
    lv_chart_series_t* idleSp;
    // overlays
    lv_obj_t *stopView, *stopTitle, *stopInfo, *stopResume, *btnResume, *btnDrop, *btnOff;
    lv_obj_t *confirm, *confirmText, *confirmYes;
    lv_obj_t *chooser, *chooserRow[kMoreCount], *chooserValue[kMoreCount];
    lv_obj_t *actions, *actPrimary, *actMark;
    lv_obj_t* toast;
    Tile tiles[4];
};
Ui g;

struct Input {
    bool idle = true;  // idle view (soft keys) vs roast view (knob tiles)
    bool airConv = false, drumStir = false;
    More more = More::Conv;
    Chooser chooser = Chooser::Closed;
    int chooserSel = 0;
    uint32_t chooserAt = 0;
    Confirm confirm = Confirm::None;
    uint32_t confirmAt = 0;
    int selected = -1;  // tile outlined after its knob moved
    uint32_t selectedAt = 0;
    uint32_t toastAt = 0;
    uint32_t lastTurn[4] = {0, 0, 0, 0};
    struct Target {
        float v = 0;
        uint32_t at = 0;
    } target[32];
    float rorPrev = 0;
    uint32_t rorPrevAt = 0;
    int rorTrend = 0;
    // profile cache (idle tiles, chart)
    Profile profile;
    std::string profileKey;
    uint32_t profilesVersion = 0;
    std::vector<services::ProfileInfo> profiles;
};
Input in;

const Snapshot& snap() { return state().s; }
const Settings& sett() { return state().st; }

bool roastingLike(Phase p) { return p == Phase::Roasting || p == Phase::Stopped || p == Phase::EStop; }

void refreshProfile() {
    const std::string key = snap().profileId + "#" + std::to_string(app().profilesVersion());
    if (key == in.profileKey) return;
    in.profileKey = key;
    in.profile = app().profile();
    if (in.profilesVersion != app().profilesVersion()) {
        in.profilesVersion = app().profilesVersion();
        in.profiles = app().storage().listProfiles();
    }
}

// ------------------------------------------------------------------------------------------------ values
int rpm(int pct, float maxRpm) { return int(std::lround(pct * maxRpm / 100)); }

std::string pctOrRpm(int pct, TileMode mode, float maxRpm) {
    char b[16];
    if (mode == TileMode::Value) {
        if (maxRpm <= 0) return "--";
        snprintf(b, sizeof b, "%d", rpm(pct, maxRpm));
    } else {
        snprintf(b, sizeof b, "%d%%", pct);
    }
    return b;
}

std::string offsetText(float c) {
    char b[16];
    snprintf(b, sizeof b, "%+.1f\xC2\xB0", double(deltaToUnits(c, sett())));
    return b;
}

std::string moreValue(More m) {
    const Snapshot& s = snap();
    const DisplaySettings& d = sett().display;
    char b[16];
    switch (m) {
    case More::Conv: return pctOrRpm(s.out.convectionFan, d.conv, d.convMaxRpm);
    case More::CoolFan: snprintf(b, sizeof b, "%d%%", s.out.coolFan); return b;
    case More::Stirrer: snprintf(b, sizeof b, "%d%%", s.out.coolMotor); return b;
    case More::Light: snprintf(b, sizeof b, "%d%%", s.out.light); return b;
    case More::Eject: return s.out.eject ? "open" : "closed";
    case More::Offset: return offsetText(s.setpointOffset);
    default: return "";
    }
}

int morePct(More m) {
    const Outputs& o = snap().out;
    switch (m) {
    case More::Conv: return o.convectionFan;
    case More::CoolFan: return o.coolFan;
    case More::Stirrer: return o.coolMotor;
    case More::Light: return o.light;
    case More::Eject: return o.eject ? 100 : 0;
    default: return 0;
    }
}

// Turns a knob that sets a percentage. The target runs ahead of the readback, so quick turns add up.
void nudge(int knob, CommandType c, float current, int steps) {
    const uint32_t now = millis();
    auto& t = in.target[size_t(c) % 32];
    if (now - t.at > kKnobHoldMs) t.v = current;
    const int mult = now - in.lastTurn[knob] < 80 ? 5 : 1;  // fast turns: 5 % per detent
    in.lastTurn[knob] = now;
    t.v = std::clamp(t.v + float(steps * mult), 0.0f, 100.0f);
    t.at = now;
    send(c, t.v);
}

void select(int tile) {
    in.selected = tile;
    in.selectedAt = millis();
}

void turnMore(More m, int steps) {
    switch (m) {
    case More::Conv: nudge(3, CommandType::SetConvection, snap().out.convectionFan, steps); break;
    case More::CoolFan: nudge(3, CommandType::SetCoolFan, snap().out.coolFan, steps); break;
    case More::Stirrer: nudge(3, CommandType::SetCoolMotor, snap().out.coolMotor, steps); break;
    case More::Light: nudge(3, CommandType::SetLight, snap().out.light, steps); break;
    case More::Eject: send(CommandType::SetEject, steps > 0 ? 1 : 0); break;
    case More::Offset: send(CommandType::AdjustSetpoint, float(steps)); break;
    default: break;
    }
}

// ------------------------------------------------------------------------------------------------ actions
void nextMark() {
    for (Mark m : {Mark::DryEnd, Mark::FirstCrack, Mark::FirstCrackEnd, Mark::SecondCrack})
        if (snap().marks[size_t(m)] < 0) {
            send(CommandType::MarkEvent, 0, m);
            return;
        }
}

void ask(Confirm c) {
    in.confirm = c;
    in.confirmAt = millis();
}

// START: Preheat > Charge > Drop; Resume after a stop; Reset after a fault.
void startKey() {
    const Snapshot& s = snap();
    switch (s.phase) {
    case Phase::Idle:
    case Phase::Done: send(CommandType::Preheat); break;
    case Phase::Preheat:
    case Phase::Ready: send(CommandType::Charge); break;
    case Phase::Roasting: send(CommandType::Drop); break;
    case Phase::Fault: send(CommandType::Reset); break;
    case Phase::Stopped:
        if (s.canResume) send(CommandType::Resume);
        else toast("resume window passed");
        break;
    case Phase::EStop:
        if (!s.canResume) toast("resume window passed");
        else if (in.confirm == Confirm::ResumeEStop) {
            in.confirm = Confirm::None;
            send(CommandType::Resume);
        } else {
            ask(Confirm::ResumeEStop);
        }
        break;
    default: break;
    }
}

// STOP: silence an alarm first; during a roast ask before stopping.
void stopKey() {
    const Snapshot& s = snap();
    if (s.alarm) {
        send(CommandType::Silence);
        return;
    }
    if (in.confirm == Confirm::Stop || in.confirm == Confirm::Off) {
        in.confirm = Confirm::None;
        send(CommandType::Stop);
        return;
    }
    if (in.chooser != Chooser::Closed) {
        in.chooser = Chooser::Closed;
        return;
    }
    if (s.phase == Phase::Roasting) ask(Confirm::Stop);
    else if (s.phase == Phase::Stopped) ask(Confirm::Off);
    else if (s.phase != Phase::Idle && s.phase != Phase::Done) send(CommandType::Stop);
}

void eStop() {
    closeOverlays();
    menu::close();
    if (snap().phase != Phase::Fault) send(CommandType::EStop);
}

// A knob push (or a tap on its tile).
void push(int knob) {
    const Snapshot& s = snap();
    if (s.alarm) {
        send(CommandType::Silence);
        return;
    }
    if (in.idle) {
        switch (knob) {
        case 0: menu::open(menu::Profiles); break;
        case 1: send(CommandType::Preheat); break;
        case 2: send(CommandType::Manual, 1); break;
        default: menu::open(menu::Root); break;
        }
        return;
    }
    select(knob);
    switch (knob) {
    case 0:
        if (s.phase == Phase::Manual) send(CommandType::Manual, 0);
        else if (send(CommandType::HeatMode, s.heatManual ? 0 : 1)) toast(s.heatManual ? "heat: automatic (PID)" : "heat: manual, turn to set %");
        break;
    case 1: in.airConv = !in.airConv; break;
    case 2: in.drumStir = !in.drumStir; break;
    default:
        if (in.chooser == Chooser::Open) {
            in.more = More(in.chooserSel);
            in.chooser = Chooser::Adjust;
            in.chooserAt = millis();
        } else if (in.chooser == Chooser::Adjust) {
            in.chooser = Chooser::Closed;
        } else {
            menu::open(menu::Root);
        }
        break;
    }
}

void turn(int knob, int steps) {
    const Snapshot& s = snap();
    if (in.idle) {
        if (knob != 0 || in.profiles.empty()) return;
        // HEAT knob on the idle screen: choose the profile.
        int i = 0;
        for (size_t k = 0; k < in.profiles.size(); ++k)
            if (in.profiles[k].id == s.profileId) i = int(k);
        const int n = int(in.profiles.size());
        i = ((i + steps) % n + n) % n;
        std::string why;
        if (!app().selectProfile(in.profiles[size_t(i)].id, why)) toast(why);
        return;
    }
    select(knob);
    switch (knob) {
    case 0:
        if (s.phase == Phase::Manual || s.heatManual) nudge(0, CommandType::SetHeat, s.out.heatPct, steps);
        else send(CommandType::AdjustSetpoint, float(steps));  // 1 C per detent
        break;
    case 1:
        if (in.airConv) nudge(1, CommandType::SetConvection, s.out.convectionFan, steps);
        else nudge(1, CommandType::SetFan, s.out.exhaustFan, steps);
        break;
    case 2:
        if (in.drumStir) nudge(2, CommandType::SetCoolMotor, s.out.coolMotor, steps);
        else nudge(2, CommandType::SetDrum, s.out.drum, steps);
        break;
    default:
        if (in.chooser == Chooser::Adjust) {
            in.chooserAt = millis();
            turnMore(in.more, steps);
        } else {
            if (in.chooser == Chooser::Closed) in.chooserSel = int(in.more);
            in.chooser = Chooser::Open;
            in.chooserAt = millis();
            in.chooserSel = std::clamp(in.chooserSel + steps, 0, kMoreCount - 1);
            in.more = More(in.chooserSel);
        }
        break;
    }
}

// ------------------------------------------------------------------------------------------------ events (touch)
void onTile(lv_event_t* e) {
    const int i = int(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
    if (!in.idle && i == 3 && in.chooser == Chooser::Closed) {
        in.chooser = Chooser::Open;
        in.chooserSel = int(in.more);
        in.chooserAt = millis();
        return;
    }
    push(i);
}
void onChooserRow(lv_event_t* e) {
    in.chooserSel = int(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
    in.more = More(in.chooserSel);
    in.chooser = Chooser::Adjust;
    in.chooserAt = millis();
    select(3);
}
void onConfirmYes(lv_event_t*) {
    const Confirm c = in.confirm;
    in.confirm = Confirm::None;
    send(c == Confirm::ResumeEStop ? CommandType::Resume : CommandType::Stop);
}
void onConfirmNo(lv_event_t*) { in.confirm = Confirm::None; }
void onResume(lv_event_t*) {
    if (snap().phase == Phase::EStop) ask(Confirm::ResumeEStop);
    else send(CommandType::Resume);
}
void onDrop(lv_event_t*) { send(CommandType::Drop); }
void onOff(lv_event_t*) { ask(Confirm::Off); }
void onTopBar(lv_event_t*) { show(g.actions, true); }
void closeActions() { show(g.actions, false); }
void onActPrimary(lv_event_t*) {
    closeActions();
    startKey();
}
void onActMark(lv_event_t*) {
    closeActions();
    nextMark();
}
void onActStop(lv_event_t*) {
    closeActions();
    stopKey();
}
void onActEStop(lv_event_t*) {
    closeActions();
    eStop();
}
void onActMenu(lv_event_t*) {
    closeActions();
    menu::open(menu::Root);
}
void onActClose(lv_event_t*) { closeActions(); }

// ------------------------------------------------------------------------------------------------ build
lv_obj_t* caption(lv_obj_t* parent, const char* t) { return label(parent, t, fonts().small, theme::muted()); }

lv_obj_t* column(lv_obj_t* parent, int x, int y, int w, int h) {
    lv_obj_t* c = box(parent, x, y, w, h, theme::bg(), 0);
    lv_obj_set_style_bg_opa(c, LV_OPA_TRANSP, 0);
    lv_obj_set_flex_flow(c, LV_FLEX_FLOW_COLUMN);
    return c;
}

lv_obj_t* makeChart(lv_obj_t* parent, int w, int h, int points) {
    lv_obj_t* c = lv_chart_create(parent);
    lv_obj_set_size(c, w, h);
    lv_chart_set_type(c, LV_CHART_TYPE_LINE);
    lv_chart_set_point_count(c, points);
    lv_chart_set_range(c, LV_CHART_AXIS_PRIMARY_Y, kChartMinC, kChartMaxC);
    lv_chart_set_range(c, LV_CHART_AXIS_SECONDARY_Y, 0, kRorMax);
    lv_chart_set_div_line_count(c, 5, 0);
    lv_obj_set_style_size(c, 0, 0, LV_PART_INDICATOR);
    lv_obj_set_style_line_width(c, 2, LV_PART_ITEMS);
    lv_obj_set_style_line_color(c, theme::panel2(), LV_PART_MAIN);
    lv_obj_set_style_bg_color(c, theme::panel(), 0);
    lv_obj_set_style_bg_opa(c, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(c, 0, 0);
    lv_obj_set_style_radius(c, 6, 0);
    lv_obj_set_style_pad_all(c, kChartPad, 0);
    lv_obj_remove_flag(c, LV_OBJ_FLAG_CLICKABLE);
    return c;
}

void buildTopBar(lv_obj_t* scr) {
    const Fonts& f = fonts();
    lv_obj_t* bar = box(scr, 0, 0, 480, kTopH, theme::bg(), 0);
    lv_obj_add_flag(bar, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(bar, onTopBar, LV_EVENT_CLICKED, nullptr);
    g.chip = box(bar, 6, 3, 96, 20, theme::muted(), 10);
    g.chipText = label(g.chip, "IDLE", f.small, theme::bg());
    lv_obj_center(g.chipText);
    g.profile = label(bar, "", f.small, theme::muted());
    lv_obj_set_pos(g.profile, 110, 6);
    lv_obj_set_width(g.profile, 150);
    lv_label_set_long_mode(g.profile, LV_LABEL_LONG_DOT);
    g.status = label(bar, "", f.small, theme::muted());
    lv_obj_set_pos(g.status, 266, 6);
    lv_obj_set_width(g.status, 130);
    lv_label_set_long_mode(g.status, LV_LABEL_LONG_CLIP);
    g.clock = label(bar, "--:--", f.mid, theme::text());
    lv_obj_align(g.clock, LV_ALIGN_RIGHT_MID, -6, 0);
}

void buildRoastView(lv_obj_t* scr) {
    const Fonts& f = fonts();
    g.roastView = box(scr, 0, kBodyY, 480, kBodyH, theme::bg(), 0);
    lv_obj_set_style_bg_opa(g.roastView, LV_OPA_TRANSP, 0);

    lv_obj_t* left = column(g.roastView, 6, 0, kLeftW, kBodyH);
    caption(left, "BEAN");
    g.bt = label(left, "--", f.huge, theme::bt());
    g.beans = caption(left, "");
    caption(left, "ENV");
    g.et = label(left, "--", f.mid, theme::et());
    caption(left, "RoR");
    g.ror = label(left, "--", f.mid, theme::ror());
    caption(left, "TARGET");
    g.target = label(left, "--", f.body, theme::text());
    g.note = label(left, "", f.small, theme::accent());
    for (lv_obj_t* l : {g.bt, g.beans, g.et, g.ror, g.target, g.note}) {
        lv_obj_set_width(l, kLeftW);
        lv_label_set_long_mode(l, LV_LABEL_LONG_CLIP);
    }
    lv_label_set_long_mode(g.note, LV_LABEL_LONG_SCROLL_CIRCULAR);  // long notices scroll in the narrow column

    g.chartBox = box(g.roastView, kChartX, 0, kChartW, kChartH, theme::panel());
    g.chart = makeChart(g.chartBox, kChartW, kChartH, kChartPoints);
    g.sSp = lv_chart_add_series(g.chart, theme::sp(), LV_CHART_AXIS_PRIMARY_Y);
    g.sB1 = lv_chart_add_series(g.chart, theme::bean1(), LV_CHART_AXIS_PRIMARY_Y);
    g.sB2 = lv_chart_add_series(g.chart, theme::bean2(), LV_CHART_AXIS_PRIMARY_Y);
    g.sRor = lv_chart_add_series(g.chart, theme::ror(), LV_CHART_AXIS_SECONDARY_Y);
    g.sEt = lv_chart_add_series(g.chart, theme::et(), LV_CHART_AXIS_PRIMARY_Y);
    g.sBt = lv_chart_add_series(g.chart, theme::bt(), LV_CHART_AXIS_PRIMARY_Y);
    const char* names[5] = {"TP", "DE", "FC", "FCe", "SC"};
    for (int i = 0; i < 5; ++i) {
        g.markLine[i] = box(g.chartBox, 0, kChartPad, 1, kChartH - 2 * kChartPad, theme::accent(), 0);
        g.markLabel[i] = label(g.chartBox, names[i], &lv_font_montserrat_12, theme::accent());
        show(g.markLine[i], false);
        show(g.markLabel[i], false);
    }
    g.nowLine = box(g.chartBox, 0, kChartPad, 1, kChartH - 2 * kChartPad, theme::muted(), 0);
    show(g.nowLine, false);

    const char* segNames[3] = {"DRY", "MAI", "DEV"};
    for (int i = 0; i < 3; ++i) {
        g.seg[i] = box(g.roastView, kChartX + i * (kChartW / 3), kStripY - kBodyY, kChartW / 3 - 2, kStripH, theme::chipOff(), 3);
        g.segLabel[i] = label(g.seg[i], segNames[i], &lv_font_montserrat_12, theme::text());
        lv_obj_align(g.segLabel[i], LV_ALIGN_LEFT_MID, 5, 0);
    }
}

void buildIdleView(lv_obj_t* scr) {
    const Fonts& f = fonts();
    g.idleView = box(scr, 0, kBodyY, 480, kBodyH, theme::bg(), 0);
    lv_obj_set_style_bg_opa(g.idleView, LV_OPA_TRANSP, 0);
    lv_obj_t* c = column(g.idleView, 8, 0, 464, 92);
    lv_obj_set_style_pad_row(c, 2, 0);
    g.idleTitle = label(c, "", f.huge, theme::text());
    g.idleDetails = label(c, "", f.body, theme::muted());
    g.idleReadings = label(c, "", f.body, theme::text());
    g.idleLast = label(c, "", f.small, theme::muted());
    for (lv_obj_t* l : {g.idleTitle, g.idleDetails, g.idleReadings, g.idleLast}) {
        lv_obj_set_width(l, 464);
        lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
    }
    lv_obj_t* cb = box(g.idleView, 6, 96, 468, kBodyH - 96, theme::panel());
    g.idleChart = makeChart(cb, 468, kBodyH - 96, 60);
    g.idleSp = lv_chart_add_series(g.idleChart, theme::sp(), LV_CHART_AXIS_PRIMARY_Y);
}

void buildTiles(lv_obj_t* scr) {
    const Fonts& f = fonts();
    for (int i = 0; i < 4; ++i) {
        Tile& t = g.tiles[i];
        t.box = box(scr, 6 + i * (kTileW + kTileGap), kTileY, kTileW, kTileH, theme::panel());
        lv_obj_set_style_border_width(t.box, 0, 0);
        lv_obj_add_flag(t.box, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(t.box, onTile, LV_EVENT_CLICKED, reinterpret_cast<void*>(intptr_t(i)));
        t.name = label(t.box, "", f.small, theme::muted());
        lv_obj_set_pos(t.name, 8, 6);
        t.dot = box(t.box, kTileW - 16, 8, 8, 8, theme::text(), 4);
        show(t.dot, false);
        t.value = label(t.box, "", f.value, theme::text());
        lv_obj_set_pos(t.value, 8, 22);
        lv_obj_set_width(t.value, kTileW - 12);
        lv_label_set_long_mode(t.value, LV_LABEL_LONG_CLIP);
        t.sub = label(t.box, "", &lv_font_montserrat_12, theme::muted());
        lv_obj_set_width(t.sub, kTileW - 12);
        lv_label_set_long_mode(t.sub, LV_LABEL_LONG_CLIP);
        lv_obj_align(t.sub, LV_ALIGN_BOTTOM_LEFT, 8, -14);
        t.bar = lv_bar_create(t.box);
        lv_obj_set_size(t.bar, kTileW - 16, 4);
        lv_obj_align(t.bar, LV_ALIGN_BOTTOM_MID, 0, -6);
        lv_bar_set_range(t.bar, 0, 100);
        lv_obj_set_style_bg_color(t.bar, theme::chipOff(), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(t.bar, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_remove_flag(t.bar, LV_OBJ_FLAG_CLICKABLE);
    }
}

void buildOverlays(lv_obj_t* scr) {
    const Fonts& f = fonts();
    // Stopped / e-stop (over the chart; the readouts stay visible)
    g.stopView = box(scr, kChartX, kBodyY, kChartW, kBodyH, theme::panel());
    lv_obj_set_style_border_width(g.stopView, 2, 0);
    lv_obj_t* c = column(g.stopView, 10, 8, kChartW - 20, kBodyH - 60);
    lv_obj_set_style_pad_row(c, 4, 0);
    g.stopTitle = label(c, "STOPPED", f.mid, theme::yellow());
    g.stopInfo = label(c, "", f.body, theme::text());
    g.stopResume = label(c, "", f.body, theme::muted());
    for (lv_obj_t* l : {g.stopInfo, g.stopResume}) {
        lv_obj_set_width(l, kChartW - 20);
        lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
    }
    g.btnResume = button(g.stopView, "Resume", onResume, nullptr, 108, 40);
    lv_obj_set_style_bg_color(g.btnResume, theme::green(), 0);
    lv_obj_align(g.btnResume, LV_ALIGN_BOTTOM_LEFT, 8, -8);
    g.btnDrop = button(g.stopView, "Drop", onDrop, nullptr, 108, 40);
    lv_obj_set_style_bg_color(g.btnDrop, theme::blue(), 0);
    lv_obj_align(g.btnDrop, LV_ALIGN_BOTTOM_MID, 0, -8);
    g.btnOff = button(g.stopView, "Off", onOff, nullptr, 108, 40);
    lv_obj_set_style_bg_color(g.btnOff, theme::chipOff(), 0);
    lv_obj_align(g.btnOff, LV_ALIGN_BOTTOM_RIGHT, -8, -8);
    show(g.stopView, false);

    // MORE chooser
    g.chooser = box(scr, 246, kBodyY, 228, kBodyH, theme::panel());
    lv_obj_set_style_border_width(g.chooser, 2, 0);
    lv_obj_set_style_border_color(g.chooser, theme::more(), 0);
    lv_obj_t* head = label(g.chooser, "TILE 4", f.small, theme::more());
    lv_obj_set_pos(head, 10, 5);
    lv_obj_t* hint = label(g.chooser, "turn \xE2\x80\xA2 push", f.small, theme::muted());
    lv_obj_align(hint, LV_ALIGN_TOP_RIGHT, -10, 5);
    const int rowH = (kBodyH - 28) / kMoreCount;
    for (int i = 0; i < kMoreCount; ++i) {
        lv_obj_t* r = box(g.chooser, 4, 24 + i * rowH, 220, rowH - 1, theme::panel());
        lv_obj_add_flag(r, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(r, onChooserRow, LV_EVENT_CLICKED, reinterpret_cast<void*>(intptr_t(i)));
        lv_obj_t* n = label(r, kMoreName[i], f.body, theme::text());
        lv_obj_align(n, LV_ALIGN_LEFT_MID, 6, 0);
        g.chooserValue[i] = label(r, "", f.small, theme::muted());
        lv_obj_align(g.chooserValue[i], LV_ALIGN_RIGHT_MID, -6, 0);
        g.chooserRow[i] = r;
    }
    show(g.chooser, false);

    // Actions (tap the top bar): the keys on the screen, for boards without them
    g.actions = box(scr, 40, 40, 400, 170, theme::panel2());
    lv_obj_set_style_border_width(g.actions, 2, 0);
    lv_obj_set_style_border_color(g.actions, theme::muted(), 0);
    lv_obj_set_flex_flow(g.actions, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(g.actions, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_SPACE_EVENLY);
    lv_obj_set_style_pad_all(g.actions, 8, 0);
    g.actPrimary = button(g.actions, "Start", onActPrimary, nullptr, 118, 64);
    lv_obj_set_style_bg_color(g.actPrimary, theme::green(), 0);
    g.actMark = button(g.actions, "Mark", onActMark, nullptr, 118, 64);
    lv_obj_set_style_bg_color(g.actMark, theme::blue(), 0);
    lv_obj_t* st = button(g.actions, "Stop", onActStop, nullptr, 118, 64);
    lv_obj_set_style_bg_color(st, theme::danger(), 0);
    lv_obj_t* es = button(g.actions, "E-STOP", onActEStop, nullptr, 118, 64);
    lv_obj_set_style_bg_color(es, lv_color_hex(0x8b1a12), 0);
    button(g.actions, LV_SYMBOL_LIST " Menu", onActMenu, nullptr, 118, 64);
    button(g.actions, LV_SYMBOL_CLOSE, onActClose, nullptr, 118, 64);
    show(g.actions, false);

    // Confirmation
    g.confirm = box(scr, 70, 70, 340, 130, theme::panel2());
    lv_obj_set_style_border_width(g.confirm, 2, 0);
    lv_obj_set_style_border_color(g.confirm, theme::danger(), 0);
    g.confirmText = label(g.confirm, "", f.mid, theme::text());
    lv_obj_set_width(g.confirmText, 320);
    lv_label_set_long_mode(g.confirmText, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(g.confirmText, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(g.confirmText, LV_ALIGN_TOP_MID, 0, 10);
    g.confirmYes = button(g.confirm, "Stop", onConfirmYes, nullptr, 130, 40);
    lv_obj_set_style_bg_color(g.confirmYes, theme::danger(), 0);
    lv_obj_align(g.confirmYes, LV_ALIGN_BOTTOM_LEFT, 16, -10);
    lv_obj_t* no = button(g.confirm, "Cancel", onConfirmNo, nullptr, 130, 40);
    lv_obj_set_style_bg_color(no, theme::chipOff(), 0);
    lv_obj_align(no, LV_ALIGN_BOTTOM_RIGHT, -16, -10);
    show(g.confirm, false);

    g.toast = label(scr, "", f.body, theme::text());
    lv_obj_set_style_bg_color(g.toast, theme::panel2(), 0);
    lv_obj_set_style_bg_opa(g.toast, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(g.toast, 8, 0);
    lv_obj_set_style_radius(g.toast, 6, 0);
    lv_obj_set_style_border_width(g.toast, 1, 0);
    lv_obj_set_style_border_color(g.toast, theme::accent(), 0);
    lv_obj_align(g.toast, LV_ALIGN_TOP_MID, 0, 34);
    show(g.toast, false);
}

// ------------------------------------------------------------------------------------------------ update
void setTile(int i, const char* name, lv_color_t color, const std::string& value, const std::string& sub, int bar, bool sel) {
    Tile& t = g.tiles[i];
    setText(t.name, name);
    lv_obj_set_style_text_color(t.name, color, 0);
    setText(t.value, value);
    setText(t.sub, sub);
    if (bar < 0) show(t.bar, false);
    else {
        show(t.bar, true);
        lv_bar_set_value(t.bar, std::clamp(bar, 0, 100), LV_ANIM_OFF);
        lv_obj_set_style_bg_color(t.bar, color, LV_PART_INDICATOR);
    }
    lv_obj_set_style_border_width(t.box, sel ? 2 : 0, 0);
    lv_obj_set_style_border_color(t.box, color, 0);
    show(t.dot, sel);
    lv_obj_set_style_bg_color(t.dot, color, 0);
}

void updateTiles() {
    const Snapshot& s = snap();
    const Settings& st = sett();
    const DisplaySettings& d = st.display;
    const uint32_t now = millis();
    if (in.selected >= 0 && now - in.selectedAt > kSelectMs) in.selected = -1;
    char b[24];
    if (in.idle) {
        const Profile& p = in.profile;
        std::string shortName = p.name.substr(0, p.name.find(' '));
        setTile(0, "PROFILE", theme::blue(), shortName.empty() ? "--" : shortName, "turn: choose", -1, in.selected == 0);
        setTile(1, "PREHEAT", theme::green(), temp(p.preheat.temp, st, true, false), "push: start", -1, false);
        setTile(2, "MANUAL", theme::yellow(), "off", "push: on", -1, false);
        setTile(3, "MENU", theme::drum(), LV_SYMBOL_LIST, "settings, logs", -1, false);
        return;
    }
    const int heatPct = int(std::lround(s.out.heatPct));
    std::string heatValue;
    const bool heatByHand = s.phase == Phase::Manual || s.heatManual;
    if (d.heat == TileMode::Value && !heatByHand) heatValue = s.setpoint > 0 ? temp(s.setpoint, st, true, false) : "--";
    else {
        snprintf(b, sizeof b, "%d%%", heatPct);
        heatValue = b;
    }
    const char* heatSub = heatByHand ? "manual" : s.setpoint > 0 ? "auto \xE2\x80\xA2 PID" : "off";
    if (d.heat == TileMode::Value && !heatByHand) {
        snprintf(b, sizeof b, "%s \xE2\x80\xA2 %d%%", heatSub, heatPct);
        setTile(0, "HEAT", theme::heat(), heatValue, b, heatPct, in.selected == 0);
    } else {
        setTile(0, "HEAT", theme::heat(), heatValue, heatSub, heatPct, in.selected == 0);
    }

    // "manual": the user took this output over (follows the profile again on the next phase or "follow").
    auto ovr = [&](Override o) { return (s.overrides & (1u << o)) != 0; };
    if (in.airConv)
        setTile(1, "CONV", theme::air(), pctOrRpm(s.out.convectionFan, d.conv, d.convMaxRpm),
                ovr(OvConvection) ? "convection \xE2\x80\xA2 manual" : d.conv == TileMode::Value ? "rpm \xE2\x80\xA2 convection" : "convection",
                s.out.convectionFan, in.selected == 1);
    else
        setTile(1, "AIR", theme::air(), pctOrRpm(s.out.exhaustFan, d.air, d.airMaxRpm),
                ovr(OvFan) ? "exhaust \xE2\x80\xA2 manual" : d.air == TileMode::Value ? "rpm \xE2\x80\xA2 exhaust" : "exhaust fan", s.out.exhaustFan,
                in.selected == 1);

    if (in.drumStir) {
        snprintf(b, sizeof b, "%d%%", s.out.coolMotor);
        setTile(2, "STIRRER", theme::drum(), b, ovr(OvCoolMotor) ? "stirrer \xE2\x80\xA2 manual" : "cooling tray", s.out.coolMotor,
                in.selected == 2);
    } else {
        const char* sub = app().board().caps().drumSpeed ? "drum motor" : s.out.drum ? "relay: on" : "relay: off";
        if (d.drum == TileMode::Value) sub = "rpm \xE2\x80\xA2 drum";
        if (ovr(OvDrum)) sub = "drum \xE2\x80\xA2 manual";
        setTile(2, "DRUM", theme::drum(), pctOrRpm(s.out.drum, d.drum, d.drumMaxRpm), sub, s.out.drum, in.selected == 2);
    }

    const char* moreSub = in.chooser == Chooser::Adjust ? "turn: adjust" : in.chooser == Chooser::Open ? "push: adjust" : "turn: choose " LV_SYMBOL_RIGHT;
    setTile(3, kMoreTile[int(in.more)], theme::more(), moreValue(in.more), moreSub, in.more == More::Offset ? -1 : morePct(in.more),
            in.selected == 3 || in.chooser == Chooser::Adjust);
}

void updateTopBar() {
    const Snapshot& s = snap();
    std::string ph = phaseName(s.phase);
    for (char& c : ph) c = char(toupper(c));
    if (s.phase == Phase::EStop) ph = "E-STOP";
    setText(g.chipText, ph);
    lv_obj_set_style_bg_color(g.chip, theme::phase(s.phase), 0);
    setText(g.profile, s.profileName);

    std::string status;
    const float fc = s.marks[size_t(Mark::FirstCrack)];
    if (fc >= 0 && s.roastSec > 0) {
        char b[16];
        const float end = s.marks[size_t(Mark::Drop)] >= 0 ? s.marks[size_t(Mark::Drop)] : s.roastSec;
        snprintf(b, sizeof b, "DTR %d%%  ", int(std::lround(100 * std::max(0.0f, end - fc) / std::max(1.0f, end))));
        status = b;
    }
    bool usb = false, ble = false;
    for (services::Link* l : app().links()) {
        if (!strcmp(l->name(), "ble")) ble = l->connected();
        if (!strcmp(l->name(), "usb")) usb = l->connected();
    }
    if (usb) status += "USB ";
    if (usb && ble) status += "\xE2\x80\xA2 ";
    if (ble) status += "BLE";
    setText(g.status, status);

    if (s.roastSec > 0) setText(g.clock, clock(s.roastSec));
    else if (s.phase == Phase::Preheat || s.phase == Phase::Ready || s.phase == Phase::Manual) setText(g.clock, clock(s.phaseSec));
    else setText(g.clock, "--:--");
}

void updateReadouts() {
    const Snapshot& s = snap();
    const Settings& st = sett();
    setText(g.bt, temp(s.in.bt, st, s.in.btOk));
    const bool two = s.beanProbes == 2;
    show(g.beans, two);
    if (two) {
        const char* m1 = s.beanMode == BeanMode::Bean1 ? "*" : "";
        const char* m2 = s.beanMode == BeanMode::Bean2 ? "*" : "";
        setText(g.beans, std::string("B1") + m1 + " " + temp(s.in.probe[kBean1], st, s.in.probeOk[kBean1]) + " \xE2\x80\xA2 B2" + m2 + " " +
                             temp(s.in.probe[kBean2], st, s.in.probeOk[kBean2]));
        lv_obj_set_style_text_color(g.beans, s.beanSplit ? theme::danger() : theme::muted(), 0);
    }
    setText(g.et, temp(s.in.et, st, s.in.etOk));

    const uint32_t now = millis();
    if (now - in.rorPrevAt >= 5000) {
        in.rorTrend = s.ror > in.rorPrev + 0.3f ? 1 : s.ror < in.rorPrev - 0.3f ? -1 : 0;
        in.rorPrev = s.ror;
        in.rorPrevAt = now;
    }
    char b[40];
    snprintf(b, sizeof b, "%.1f %s", double(deltaToUnits(s.ror, st)), in.rorTrend > 0 ? LV_SYMBOL_UP : in.rorTrend < 0 ? LV_SYMBOL_DOWN : "");
    setText(g.ror, s.in.btOk ? b : "--");

    if (s.setpoint > 0) {
        std::string t = temp(s.setpoint, st, true, false);
        if (s.setpointOffset != 0) t += " " + offsetText(s.setpointOffset);
        setText(g.target, t);
    } else {
        setText(g.target, "--");
    }

    // Note: fault, first-crack estimate, development time, or the controller's notice.
    std::string note;
    lv_color_t color = theme::accent();
    const float fc = s.marks[size_t(Mark::FirstCrack)];
    if (s.phase == Phase::Fault) {
        note = std::string("FAULT: ") + faultName(s.fault);
        color = theme::danger();
    } else if (s.phase == Phase::Roasting && fc < 0 && in.profile.fcTemp > 0 && s.ror > 1 &&
               s.in.bt < in.profile.fcTemp && s.marks[size_t(Mark::DryEnd)] >= 0) {
        const float eta = (in.profile.fcTemp - s.in.bt) / s.ror * 60;
        if (eta < 600) note = "FC ~" + clock(eta);
    } else if (s.phase == Phase::Roasting && fc >= 0) {
        note = "DEV " + clock(s.roastSec - fc);
    }
    if (note.empty()) {
        note = s.notice;
        color = theme::muted();
    }
    setText(g.note, note);
    lv_obj_set_style_text_color(g.note, color, 0);
}

void updateIdle() {
    const Snapshot& s = snap();
    const Settings& st = sett();
    const Profile& p = in.profile;
    setText(g.idleTitle, p.name.empty() ? "No profile" : p.name);
    char b[96];
    snprintf(b, sizeof b, "Charge %s \xE2\x80\xA2 drop %s \xE2\x80\xA2 %s \xE2\x80\xA2 %d points", temp(p.preheat.temp, st, true, false).c_str(),
             p.drop.temp > 0 ? temp(p.drop.temp, st, true, false).c_str() : "by time", clock(p.drop.maxSec).c_str(),
             int(p.temp.points.size()));
    setText(g.idleDetails, b);
    snprintf(b, sizeof b, "BEAN %s   ENV %s   board %s", temp(s.in.bt, st, s.in.btOk).c_str(), temp(s.in.et, st, s.in.etOk).c_str(),
             temp(s.in.boardTemp, st, true, false).c_str());
    setText(g.idleReadings, b);
    const std::string last = app().lastLogName();
    if (s.phase == Phase::Fault) setText(g.idleLast, std::string("FAULT: ") + faultName(s.fault));
    else if (!s.notice.empty()) setText(g.idleLast, s.notice);
    else setText(g.idleLast, last.empty() ? "" : "Last roast: " + last);
}

void updateIdleChart() {
    const Profile& p = in.profile;
    for (int i = 0; i < 60; ++i) {
        const float t = p.drop.maxSec * float(i) / 59;
        lv_chart_set_value_by_id(g.idleChart, g.idleSp, i, int32_t(p.setpointAt(t)));
    }
    lv_chart_refresh(g.idleChart);
}

void updateStopView() {
    const Snapshot& s = snap();
    const bool stopped = s.phase == Phase::Stopped, estop = s.phase == Phase::EStop;
    show(g.stopView, stopped || estop);
    if (!stopped && !estop) return;
    setText(g.stopTitle, estop ? "EMERGENCY STOP" : "STOPPED");
    lv_obj_set_style_text_color(g.stopTitle, estop ? theme::danger() : theme::yellow(), 0);
    lv_obj_set_style_border_color(g.stopView, estop ? theme::danger() : theme::yellow(), 0);
    setText(g.stopInfo, std::string(estop ? "Every output is off." : "Heater off, drum and exhaust running, clock running.") +
                            "\nStopped " + clock(s.stoppedSec) + " ago.");
    std::string r;
    if (!s.canResume) r = "Resume window passed: Drop or Off.";
    else if (s.resumeLeftSec < 0) r = "Resume: no time limit.  START = resume";
    else r = "Resume within " + clock(s.resumeLeftSec) + ".  START = resume";
    setText(g.stopResume, r);
    setDisabled(g.btnResume, !s.canResume);
}

void updateOverlays() {
    const uint32_t now = millis();
    if (in.confirm != Confirm::None && now - in.confirmAt > kConfirmMs) in.confirm = Confirm::None;
    const Phase ph = snap().phase;
    if ((in.confirm == Confirm::Stop && ph != Phase::Roasting) || (in.confirm == Confirm::Off && ph != Phase::Stopped) ||
        (in.confirm == Confirm::ResumeEStop && ph != Phase::EStop))
        in.confirm = Confirm::None;
    show(g.confirm, in.confirm != Confirm::None);
    if (in.confirm != Confirm::None) {
        const int left = int((kConfirmMs - (now - in.confirmAt) + 999) / 1000);
        char b[80];
        switch (in.confirm) {
        case Confirm::Stop: snprintf(b, sizeof b, "Stop roast?\nPress STOP again (%d)", left); break;
        case Confirm::Off: snprintf(b, sizeof b, "Turn everything off?\nPress STOP again (%d)", left); break;
        default: snprintf(b, sizeof b, "Resume after E-STOP?\nPress START again (%d)", left); break;
        }
        setText(g.confirmText, b);
        setText(lv_obj_get_child(g.confirmYes, 0), in.confirm == Confirm::ResumeEStop ? "Resume" : in.confirm == Confirm::Off ? "Off" : "Stop");
        lv_obj_set_style_bg_color(g.confirmYes, in.confirm == Confirm::ResumeEStop ? theme::green() : theme::danger(), 0);
        lv_obj_move_foreground(g.confirm);
    }

    if (in.chooser == Chooser::Open && now - in.chooserAt > kChooserMs) in.chooser = Chooser::Closed;
    if (in.chooser == Chooser::Adjust && now - in.chooserAt > kAdjustMs) in.chooser = Chooser::Closed;
    if (in.idle) in.chooser = Chooser::Closed;
    show(g.chooser, in.chooser == Chooser::Open);
    if (in.chooser == Chooser::Open) {
        for (int i = 0; i < kMoreCount; ++i) {
            setText(g.chooserValue[i], moreValue(More(i)));
            lv_obj_set_style_bg_color(g.chooserRow[i], i == in.chooserSel ? theme::panel2() : theme::panel(), 0);
        }
        lv_obj_move_foreground(g.chooser);
    }

    if (!lv_obj_has_flag(g.actions, LV_OBJ_FLAG_HIDDEN)) {
        const char* primary = "Preheat";
        switch (ph) {
        case Phase::Preheat:
        case Phase::Ready: primary = "Charge"; break;
        case Phase::Roasting: primary = "Drop"; break;
        case Phase::Fault: primary = "Reset"; break;
        case Phase::Stopped:
        case Phase::EStop: primary = "Resume"; break;
        default: break;
        }
        setText(lv_obj_get_child(g.actPrimary, 0), primary);
        setDisabled(g.actMark, ph != Phase::Roasting);
        lv_obj_move_foreground(g.actions);
    }
    if (in.toastAt && now - in.toastAt > kToastMs) {
        in.toastAt = 0;
        show(g.toast, false);
    }
}

// ------------------------------------------------------------------------------------------------ chart
int chartX(float t, float start, float span) {
    const int plotW = kChartW - 2 * kChartPad;
    return kChartPad + int((t - start) / span * plotW);
}

void placeMark(int i, float t, float start, float span) {
    const bool inside = t >= start && t <= start + span;
    show(g.markLine[i], inside);
    show(g.markLabel[i], inside);
    if (!inside) return;
    const int x = chartX(t, start, span);
    lv_obj_set_x(g.markLine[i], x);
    lv_obj_set_pos(g.markLabel[i], x + 2, kChartH - kChartPad - 14);
}

void updateStrip(const Snapshot& s) {
    const float de = s.marks[size_t(Mark::DryEnd)], fc = s.marks[size_t(Mark::FirstCrack)];
    const float drop = s.marks[size_t(Mark::Drop)];
    const float end = drop >= 0 ? drop : s.roastSec;
    const bool charged = s.roastSec > 0;
    float dur[3] = {0, 0, 0};
    bool active[3] = {false, false, false};
    if (charged) {
        dur[0] = de >= 0 ? de : end;
        active[0] = true;
        if (de >= 0) {
            dur[1] = (fc >= 0 ? fc : end) - de;
            active[1] = true;
        }
        if (fc >= 0) {
            dur[2] = end - fc;
            active[2] = true;
        }
    }
    const char* names[3] = {"DRY", "MAI", "DEV"};
    const lv_color_t colors[3] = {theme::dry(), theme::maillard(), theme::dev()};
    constexpr int kMin = 64, kGap = 2;
    const float total = dur[0] + dur[1] + dur[2];
    int w[3];
    const int room = kChartW - 2 * kGap - 3 * kMin;
    for (int i = 0; i < 3; ++i) w[i] = kMin + (total > 0 ? int(room * dur[i] / total) : room / 3);
    int x = kChartX;
    for (int i = 0; i < 3; ++i) {
        if (i == 2) w[i] = kChartX + kChartW - x;
        lv_obj_set_pos(g.seg[i], x, kStripY - kBodyY);
        lv_obj_set_width(g.seg[i], w[i]);
        x += w[i] + kGap;
        lv_obj_set_style_bg_color(g.seg[i], active[i] ? colors[i] : theme::chipOff(), 0);
        std::string t = names[i];
        t += " ";
        if (!active[i]) t += "-";
        else {
            t += clock(dur[i]);
            if (i == 2 && end > 0) t += " " + std::to_string(int(std::lround(100 * dur[2] / end))) + "%";
        }
        setText(g.segLabel[i], t);
    }
}

}  // namespace

// ------------------------------------------------------------------------------------------------ public
void build(lv_obj_t* scr) {
    g = Ui{};
    in.profileKey.clear();
    buildTopBar(scr);
    buildRoastView(scr);
    buildIdleView(scr);
    buildTiles(scr);
    buildOverlays(scr);
}

void showToast(const char* text) {
    if (!g.toast) return;
    lv_label_set_text(g.toast, text);
    show(g.toast, true);
    lv_obj_move_foreground(g.toast);
    in.toastAt = millis();
}

void emergencyStop() { eStop(); }

void closeOverlays() {
    in.confirm = Confirm::None;
    in.chooser = Chooser::Closed;
    if (g.actions) show(g.actions, false);
}

void update() {
    const Snapshot& s = snap();
    refreshProfile();
    const bool idle = s.phase == Phase::Idle || s.phase == Phase::Done;
    if (idle != in.idle) {
        in.idle = idle;
        in.selected = -1;
        if (idle) updateIdleChart();
    }
    show(g.idleView, idle);
    show(g.roastView, !idle);
    updateTopBar();
    if (idle) updateIdle();
    else updateReadouts();
    updateTiles();
    updateStopView();
    updateOverlays();
}

void updateChart() {
    const Snapshot& s = snap();
    const Settings& st = sett();
    if (in.idle) {
        static std::string shown;
        if (shown != in.profileKey) {
            shown = in.profileKey;
            updateIdleChart();
        }
        return;
    }
    const Profile& p = in.profile;
    const float span = float(std::clamp(st.display.chartMinutes, 5, 30) * 60);
    const bool two = s.beanProbes == 2;
    lv_chart_hide_series(g.chart, g.sB1, !two);
    lv_chart_hide_series(g.chart, g.sB2, !two);
    float tp = -1;
    app().withLog([&](const RoastLog& log) {
        const size_t n = log.samples.size();
        const float logEnd = n ? float(log.samples.back().t) : 0;
        const bool charged = log.chargeAt >= 0;
        // Roasting: 0..span from charge, scrolling once the roast passes span - 1 min. Before charge: the recent preheat.
        float start;
        if (charged) start = log.chargeAt + std::max(0.0f, (logEnd - log.chargeAt) - (span - 60));
        else start = std::max(0.0f, logEnd - span * 0.8f);
        // Turning point: lowest BT in the first 3 minutes, once BT is clearly rising again.
        if (charged) {
            int16_t lo = INT16_MAX;
            float loT = -1;
            for (const LogSample& x : log.samples) {
                if (x.t < log.chargeAt || x.t > log.chargeAt + 180 || !x.bt) continue;
                if (x.bt < lo) {
                    lo = x.bt;
                    loT = float(x.t) - log.chargeAt;
                }
            }
            if (loT >= 0 && n && log.samples.back().bt > lo + 30) tp = loT;
        }
        size_t j = 0;
        auto clampC = [](int32_t v10) { return std::clamp<int32_t>(v10 / 10, kChartMinC, kChartMaxC); };
        for (int i = 0; i < kChartPoints; ++i) {
            const float t = start + span * float(i) / float(kChartPoints - 1);
            while (j + 1 < n && log.samples[j + 1].t <= t) ++j;
            const bool have = n && t <= logEnd && float(log.samples[0].t) <= t;
            const LogSample* x = have ? &log.samples[j] : nullptr;
            lv_chart_set_value_by_id(g.chart, g.sBt, i, x && x->bt ? clampC(x->bt) : LV_CHART_POINT_NONE);
            lv_chart_set_value_by_id(g.chart, g.sEt, i, x && x->et ? clampC(x->et) : LV_CHART_POINT_NONE);
            lv_chart_set_value_by_id(g.chart, g.sB1, i, x && two && x->b1 ? clampC(x->b1) : LV_CHART_POINT_NONE);
            lv_chart_set_value_by_id(g.chart, g.sB2, i, x && two && x->b2 ? clampC(x->b2) : LV_CHART_POINT_NONE);
            int32_t ror = LV_CHART_POINT_NONE;
            if (x && charged && t >= log.chargeAt + 30 && j >= 30 && x->bt && log.samples[j - 30].bt) {
                const float dt = float(x->t - log.samples[j - 30].t);
                if (dt > 0) ror = std::clamp<int32_t>(int32_t((x->bt - log.samples[j - 30].bt) / 10.0f / dt * 60), 0, kRorMax);
            }
            lv_chart_set_value_by_id(g.chart, g.sRor, i, ror);
            float sp;
            if (charged) sp = t < log.chargeAt ? p.preheat.temp : p.setpointAt(t - log.chargeAt) + s.setpointOffset;
            else sp = p.preheat.temp;
            lv_chart_set_value_by_id(g.chart, g.sSp, i, n ? std::clamp<int32_t>(int32_t(sp), kChartMinC, kChartMaxC) : LV_CHART_POINT_NONE);
        }
        // Marks (seconds since charge -> log time)
        const float c = charged ? log.chargeAt : -1e9f;
        placeMark(0, charged && tp >= 0 ? c + tp : -1, start, span);
        const Mark ms[4] = {Mark::DryEnd, Mark::FirstCrack, Mark::FirstCrackEnd, Mark::SecondCrack};
        for (int i = 0; i < 4; ++i) {
            const float m = s.marks[size_t(ms[i])];
            placeMark(i + 1, charged && m >= 0 ? c + m : -1, start, span);
        }
        const bool nowIn = n && logEnd >= start && logEnd <= start + span;
        show(g.nowLine, nowIn && charged);
        if (nowIn) lv_obj_set_x(g.nowLine, chartX(logEnd, start, span));
    });
    lv_chart_refresh(g.chart);
    updateStrip(s);
}

void tick() {
    const uint32_t now = millis();
    if (in.toastAt && now - in.toastAt > kToastMs) {
        in.toastAt = 0;
        show(g.toast, false);
    }
}

void onPanel(const board::PanelInput& p) {
    auto hit = [&](pnl::Button b) { return (p.pressed & (1u << b)) != 0; };
    for (int k = 0; k < pnl::kKnobCount; ++k)
        if (p.steps[k]) turn(k, p.steps[k]);
    if (hit(pnl::Knob1)) push(0);
    if (hit(pnl::Knob2)) push(1);
    if (hit(pnl::Knob3)) push(2);
    if (hit(pnl::Knob4)) push(3);
    if (hit(pnl::Start)) startKey();
    if (hit(pnl::Mark) && snap().phase == Phase::Roasting) nextMark();
    if (hit(pnl::Stop)) stopKey();
    // Rev A keys
    const Snapshot& s = snap();
    if (hit(pnl::Drum) && s.phase == Phase::Manual) send(CommandType::SetDrum, s.out.drum ? 0 : 100);
    if (hit(pnl::Fan) && s.phase == Phase::Manual) send(CommandType::SetFan, float((s.out.exhaustFan + 25) % 125));
    if (hit(pnl::Cool)) send(CommandType::Cool);
    if (hit(pnl::Eject) && (s.phase == Phase::Roasting || s.phase == Phase::Stopped)) send(CommandType::Drop);
    if (p.pressed || p.steps[0] || p.steps[1] || p.steps[2] || p.steps[3]) update();
}

}  // namespace ui::mainscreen

namespace ui {
void toast(const std::string& text) { mainscreen::showToast(text.c_str()); }
}  // namespace ui
