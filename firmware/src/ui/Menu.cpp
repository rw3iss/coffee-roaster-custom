#include "Menu.h"
#include <Arduino.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <vector>
#include "MainScreen.h"
#include "Widgets.h"
#include "app/App.h"

namespace ui::menu {

using namespace roaster;

namespace {

constexpr int kTopH = 26, kHeadH = 36;
constexpr uint32_t kSaveDelayMs = 700;

struct Item {
    enum Kind : uint8_t { Sub, Toggle, Value, Action, Text } kind = Text;
    std::string name;
    std::function<int()> get;
    std::function<void(int)> set;
    std::vector<int> values;  // allowed values (empty: min..max by step)
    int min = 0, max = 100, step = 1;
    std::function<std::string(int)> fmt;
    Page page = Root;
    std::function<void()> action;
    lv_obj_t *row = nullptr, *value = nullptr;
};

struct State {
    lv_obj_t *root = nullptr, *title = nullptr, *list = nullptr;
    bool open = false;
    Page page = Root;
    int sel = 0;
    bool editing = false;
    std::vector<Item> items;
    Settings edit;
    bool dirty = false;
    uint32_t changedAt = 0;
    int tapped = -1;  // touch: handled in tick(), outside the LVGL event (the rows get rebuilt)
    bool backTapped = false;
};
State m;

const char* const kPageTitle[] = {"Menu", "Sound", "Display", "Roast", "Profiles", "Manual", "About"};

Settings& E() { return m.edit; }
void changed() {
    m.dirty = true;
    m.changedAt = millis();
}

void save() {
    if (!m.dirty) return;
    m.dirty = false;
    std::string why;
    if (!app().updateSettings(m.edit, why)) {
        toast(why.empty() ? "not saved" : why);
        m.edit = app().settings();
    }
}

// ------------------------------------------------------------------------------------------------ item makers
Item sub(const char* name, Page p) {
    Item i;
    i.kind = Item::Sub;
    i.name = name;
    i.page = p;
    return i;
}

Item toggle(const char* name, bool* v) {
    Item i;
    i.kind = Item::Toggle;
    i.name = name;
    i.get = [v] { return *v ? 1 : 0; };
    i.set = [v](int x) {
        *v = x != 0;
        changed();
    };
    return i;
}

Item number(const char* name, int* v, int lo, int hi, int step, std::function<std::string(int)> fmt) {
    Item i;
    i.kind = Item::Value;
    i.name = name;
    i.get = [v] { return *v; };
    i.set = [v](int x) {
        *v = x;
        changed();
    };
    i.min = lo;
    i.max = hi;
    i.step = step;
    i.fmt = std::move(fmt);
    return i;
}

Item numberF(const char* name, float* v, int lo, int hi, int step, std::function<std::string(int)> fmt) {
    Item i = number(name, nullptr, lo, hi, step, std::move(fmt));
    i.get = [v] { return int(std::lround(*v)); };
    i.set = [v](int x) {
        *v = float(x);
        changed();
    };
    return i;
}

Item choice(const char* name, std::function<int()> get, std::function<void(int)> set, std::vector<int> values,
            std::function<std::string(int)> fmt) {
    Item i;
    i.kind = Item::Value;
    i.name = name;
    i.get = std::move(get);
    i.set = std::move(set);
    i.values = std::move(values);
    i.fmt = std::move(fmt);
    return i;
}

Item action(const std::string& name, std::function<void()> fn) {
    Item i;
    i.kind = Item::Action;
    i.name = name;
    i.action = std::move(fn);
    return i;
}

Item text(const std::string& t) {
    Item i;
    i.kind = Item::Text;
    i.name = t;
    return i;
}

std::string pct(int v) { return std::to_string(v) + "%"; }
std::string tempFmt(int c) { return temp(float(c), state().st, true, false); }
std::string rpmFmt(int v) { return v ? std::to_string(v) + " rpm" : "unknown"; }
std::string tileFmt(int v) { return v ? "value" : "percent"; }

Item tileMode(const char* name, TileMode* t) {
    return choice(name, [t] { return int(*t); },
                  [t](int x) {
                      *t = TileMode(x);
                      changed();
                  },
                  {0, 1}, tileFmt);
}

// ------------------------------------------------------------------------------------------------ pages
void fill(Page p) {
    std::vector<Item>& v = m.items;
    v.clear();
    Settings& s = E();
    switch (p) {
    case Root:
        v.push_back(sub("Sound", Sound));
        v.push_back(sub("Display", Display));
        v.push_back(sub("Roast", Roast));
        v.push_back(sub("Profiles", Profiles));
        v.push_back(sub("Manual control", Manual));
        v.push_back(sub("About", About));
        v.push_back(action("Close", [] { close(); }));
        break;
    case Sound: {
        v.push_back(toggle("Sound", &s.sound.enabled));
        v.push_back(number("Volume", &s.sound.volume, 0, 100, 5, pct));
        v.push_back(toggle("Voice clips", &s.sound.voice));
        v.push_back(toggle("Preheat done", &s.sound.preheatDone));
        v.push_back(toggle("Drop ready", &s.sound.dropReady));
        v.push_back(toggle("Roast end", &s.sound.roastEnd));
        v.push_back(toggle("Cooling done", &s.sound.coolDone));
        v.push_back(toggle("Stop / resume", &s.sound.stopResume));
        static const char* const kAlert[] = {"Alert 1", "Alert 2", "Alert 3"};
        static const char* const kAlertTemp[] = {"Alert 1 temp", "Alert 2 temp", "Alert 3 temp"};
        static const char* const kAlertProbe[] = {"Alert 1 probe", "Alert 2 probe", "Alert 3 probe"};
        for (int i = 0; i < 3; ++i) {
            auto& a = s.sound.alerts[i];
            v.push_back(toggle(kAlert[i], &a.enabled));
            v.push_back(numberF(kAlertTemp[i], &a.temp, 50, 260, 1, tempFmt));
            v.push_back(choice(kAlertProbe[i], [&a] { return int(a.probe); },
                               [&a](int x) {
                                   a.probe = Probe(x);
                                   changed();
                               },
                               {0, 1}, [](int x) { return std::string(x ? "ENV" : "BEAN"); }));
        }
        v.push_back(action("Test sound", [] {
            save();
            app().playSound(SoundEvent::PreheatDone);
        }));
        break;
    }
    case Display:
        v.push_back(tileMode("Heat tile", &s.display.heat));
        v.push_back(tileMode("Air tile", &s.display.air));
        v.push_back(tileMode("Drum tile", &s.display.drum));
        v.push_back(tileMode("Conv tile", &s.display.conv));
        v.push_back(numberF("Air max rpm", &s.display.airMaxRpm, 0, 6000, 50, rpmFmt));
        v.push_back(numberF("Drum max rpm", &s.display.drumMaxRpm, 0, 300, 1, rpmFmt));
        v.push_back(numberF("Conv max rpm", &s.display.convMaxRpm, 0, 6000, 50, rpmFmt));
        v.push_back(choice("Refresh", [&s] { return s.display.refreshMs; },
                           [&s](int x) {
                               s.display.refreshMs = x;
                               changed();
                           },
                           {100, 250, 500, 1000}, [](int x) { return std::to_string(x) + " ms"; }));
        v.push_back(choice("Font size", [&s] { return s.display.fontScale; },
                           [&s](int x) {
                               s.display.fontScale = x;
                               changed();
                           },
                           {0, 1, 2}, [](int x) { return std::string(x == 0 ? "small" : x == 1 ? "normal" : "large"); }));
        v.push_back(number("Brightness", &s.display.brightness, 10, 100, 10, pct));
        v.push_back(choice("Chart", [&s] { return s.display.chartMinutes; },
                           [&s](int x) {
                               s.display.chartMinutes = x;
                               changed();
                           },
                           {10, 15, 20}, [](int x) { return std::to_string(x) + " min"; }));
        v.push_back(choice("Dim after", [&s] { return s.display.dimAfterMin; },
                           [&s](int x) {
                               s.display.dimAfterMin = x;
                               changed();
                           },
                           {0, 1, 2, 5, 10, 15, 30}, [](int x) { return x ? std::to_string(x) + " min" : std::string("never"); }));
        v.push_back(choice("Decimals", [&s] { return s.display.tempDecimals; },
                           [&s](int x) {
                               s.display.tempDecimals = x;
                               changed();
                           },
                           {0, 1}, [](int x) { return std::string(x ? "196.4\xC2\xB0" : "196\xC2\xB0"); }));
        v.push_back(choice("Units", [&s] { return s.fahrenheit ? 1 : 0; },
                           [&s](int x) {
                               s.fahrenheit = x != 0;
                               changed();
                           },
                           {0, 1}, [](int x) { return std::string(x ? "\xC2\xB0" "F" : "\xC2\xB0" "C"); }));
        break;
    case Roast:
        v.push_back(choice("Resume limit", [&s] { return s.resumeLimitSec; },
                           [&s](int x) {
                               s.resumeLimitSec = x;
                               changed();
                           },
                           {0, 60, 120, 180, 240, 300}, [](int x) { return x ? std::to_string(x / 60) + " min" : std::string("no limit"); }));
        v.push_back(choice("Bean probes", [&s] { return s.beanProbes; },
                           [&s](int x) {
                               s.beanProbes = x;
                               changed();
                           },
                           {1, 2}, [](int x) { return std::to_string(x); }));
        v.push_back(choice("BT from", [&s] { return int(s.beanMode); },
                           [&s](int x) {
                               s.beanMode = BeanMode(x);
                               changed();
                           },
                           {0, 1, 2}, [](int x) { return std::string(x == 0 ? "average" : x == 1 ? "bean 1" : "bean 2"); }));
        v.push_back(choice("Heaters", [&s] { return s.heaterCount; },
                           [&s](int x) {
                               s.heaterCount = x;
                               changed();
                           },
                           {1, 2}, [](int x) { return std::to_string(x); }));
        v.push_back(text("PID, safety limits and probe offsets: in the app."));
        break;
    case Profiles: {
        const std::string active = app().profile().id;
        for (const services::ProfileInfo& pi : app().storage().listProfiles()) {
            const std::string id = pi.id;
            v.push_back(action((id == active ? LV_SYMBOL_OK " " : "    ") + pi.name, [id] {
                std::string why;
                if (app().selectProfile(id, why)) close();
                else toast(why);
            }));
        }
        v.push_back(text("Edit profiles in the app (USB / Bluetooth)."));
        break;
    }
    case Manual: {
        v.push_back(choice("Manual mode", [] { return state().s.phase == Phase::Manual ? 1 : 0; },
                           [](int x) { send(CommandType::Manual, float(x)); }, {0, 1},
                           [](int x) { return std::string(x ? "on" : "off"); }));
        const struct {
            const char* name;
            CommandType cmd;
        } defs[] = {{"Heater", CommandType::SetHeat},      {"Exhaust fan", CommandType::SetFan},
                    {"Drum", CommandType::SetDrum},        {"Convection", CommandType::SetConvection},
                    {"Cool fan", CommandType::SetCoolFan}, {"Cool stirrer", CommandType::SetCoolMotor},
                    {"Light", CommandType::SetLight}};
        for (const auto& d : defs) {
            const CommandType c = d.cmd;
            Item i;
            i.kind = Item::Value;
            i.name = d.name;
            i.min = 0;
            i.max = 100;
            i.step = 5;
            i.fmt = pct;
            i.get = [c] {
                const Outputs& o = state().s.out;
                switch (c) {
                case CommandType::SetHeat: return int(std::lround(o.heatPct));
                case CommandType::SetFan: return int(o.exhaustFan);
                case CommandType::SetDrum: return int(o.drum);
                case CommandType::SetConvection: return int(o.convectionFan);
                case CommandType::SetCoolFan: return int(o.coolFan);
                case CommandType::SetCoolMotor: return int(o.coolMotor);
                default: return int(o.light);
                }
            };
            i.set = [c](int x) { send(c, float(x)); };
            v.push_back(i);
        }
        v.push_back(choice("Eject door", [] { return state().s.out.eject ? 1 : 0; }, [](int x) { send(CommandType::SetEject, float(x)); },
                           {0, 1}, [](int x) { return std::string(x ? "open" : "closed"); }));
        v.push_back(action("Follow the profile again", [] { send(CommandType::FollowProfile); }));
        v.push_back(choice("Aux output", [] { return state().s.out.aux ? 1 : 0; }, [](int x) { send(CommandType::SetAux, float(x)); },
                           {0, 1}, [](int x) { return std::string(x ? "on" : "off"); }));
        break;
    }
    case About: v.push_back(text("")); break;
    default: break;
    }
}

std::string aboutText() {
    const Snapshot& s = state().s;
    const Settings& st = state().st;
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
        probes += !c.probe[i] ? "not fitted" : s.in.probeOk[i] ? temp(s.in.probe[i], st) : "no reading";
        probes += i + 1 < kProbeCount ? "   " : "";
    }
    char amps[16] = "off";
    if (st.currentSensor) snprintf(amps, sizeof amps, "%.1f A", double(s.in.heaterAmps));
    char b[512];
    snprintf(b, sizeof b,
             "%s\nBoard %s (panel %s), firmware %s\nUSB: %s    Bluetooth: %s\n%s\nBoard %s    Heater current: %s\n"
             "PID  kp %.2f  ki %.3f  kd %.1f    Heaters: %d\nLimits: BT %s, ET %s\nSpeaker: %s\n"
             "Storage: %u / %u KB\nLast log: %s",
             st.deviceName.c_str(), board::kPins.name, board::panel::kLayout.name, App::kFirmwareVersion, usb ? "connected" : "-",
             ble ? "connected" : "advertising", probes.c_str(), temp(s.in.boardTemp, st, true, false).c_str(), amps, double(st.pid.kp),
             double(st.pid.ki), double(st.pid.kd), st.heaterCount, temp(st.maxBt, st, true, false).c_str(),
             temp(st.maxEt, st, true, false).c_str(), c.speaker ? "yes" : "no (buzzer)", unsigned(app().storage().usedBytes() / 1024),
             unsigned(app().storage().totalBytes() / 1024), app().lastLogName().empty() ? "-" : app().lastLogName().c_str());
    return b;
}

// ------------------------------------------------------------------------------------------------ view
void adjust(int idx, int steps);
void activate(int idx);

void onRow(lv_event_t* e) { m.tapped = int(reinterpret_cast<intptr_t>(lv_event_get_user_data(e))); }

void tapRow(int i) {
    if (i < 0 || i >= int(m.items.size())) return;
    m.sel = i;
    if (m.items[size_t(i)].kind == Item::Value) {
        m.editing = !m.editing;
        update();
        return;
    }
    m.editing = false;
    activate(i);
}
void onMinus(lv_event_t* e) { adjust(int(reinterpret_cast<intptr_t>(lv_event_get_user_data(e))), -1); }
void onPlus(lv_event_t* e) { adjust(int(reinterpret_cast<intptr_t>(lv_event_get_user_data(e))), 1); }
void back();
void onBack(lv_event_t*) { m.backTapped = true; }

void render() {
    lv_obj_clean(m.list);
    const Fonts& f = fonts();
    const int rowH = lv_font_get_line_height(f.body) + 16;
    setText(m.title, kPageTitle[m.page]);
    for (size_t k = 0; k < m.items.size(); ++k) {
        Item& it = m.items[k];
        void* user = reinterpret_cast<void*>(intptr_t(k));
        if (it.kind == Item::Text) {
            it.row = label(m.list, it.name.c_str(), it.name.size() > 60 || m.page == About ? f.small : f.body, theme::muted());
            lv_obj_set_width(it.row, 452);
            lv_label_set_long_mode(it.row, LV_LABEL_LONG_WRAP);
            it.value = nullptr;
            continue;
        }
        it.row = box(m.list, 0, 0, 456, rowH, theme::panel());
        lv_obj_set_style_border_color(it.row, theme::accent(), 0);
        lv_obj_add_flag(it.row, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(it.row, onRow, LV_EVENT_CLICKED, user);
        lv_obj_t* n = label(it.row, it.name.c_str(), f.body, theme::text());
        lv_obj_align(n, LV_ALIGN_LEFT_MID, 10, 0);
        it.value = nullptr;
        if (it.kind == Item::Sub) {
            lv_obj_t* arrow = label(it.row, LV_SYMBOL_RIGHT, f.body, theme::muted());
            lv_obj_align(arrow, LV_ALIGN_RIGHT_MID, -10, 0);
        } else if (it.kind == Item::Toggle) {
            it.value = label(it.row, "", f.body, theme::muted());
            lv_obj_align(it.value, LV_ALIGN_RIGHT_MID, -12, 0);
        } else if (it.kind == Item::Value) {
            lv_obj_t* plus = button(it.row, LV_SYMBOL_PLUS, onPlus, user, 40, rowH - 8);
            lv_obj_align(plus, LV_ALIGN_RIGHT_MID, -4, 0);
            lv_obj_t* minus = button(it.row, LV_SYMBOL_MINUS, onMinus, user, 40, rowH - 8);
            lv_obj_align(minus, LV_ALIGN_RIGHT_MID, -50, 0);
            for (lv_obj_t* b : {plus, minus}) lv_obj_set_style_bg_color(b, theme::chipOff(), 0);
            it.value = label(it.row, "", f.body, theme::text());
            lv_obj_align(it.value, LV_ALIGN_RIGHT_MID, -100, 0);
        }
    }
    m.sel = std::clamp(m.sel, 0, std::max(0, int(m.items.size()) - 1));
    update();
}

void go(Page p, int sel = 0) {
    m.page = p;
    m.sel = sel;
    m.editing = false;
    fill(p);
    // skip a leading text row for the knob
    while (m.sel < int(m.items.size()) - 1 && m.items[size_t(m.sel)].kind == Item::Text) ++m.sel;
    render();
}

void back() {
    save();
    if (m.page == Root) close();
    else go(Root, int(m.page) - 1);
}

void adjust(int idx, int steps) {
    if (idx < 0 || idx >= int(m.items.size())) return;
    Item& it = m.items[size_t(idx)];
    if (it.kind == Item::Toggle) {
        it.set(it.get() ? 0 : 1);
    } else if (it.kind == Item::Value) {
        const int cur = it.get();
        if (!it.values.empty()) {
            int k = 0;  // nearest allowed value
            for (size_t j = 0; j < it.values.size(); ++j)
                if (std::abs(it.values[j] - cur) < std::abs(it.values[size_t(k)] - cur)) k = int(j);
            k = std::clamp(k + steps, 0, int(it.values.size()) - 1);
            it.set(it.values[size_t(k)]);
        } else {
            it.set(std::clamp(cur + steps * it.step, it.min, it.max));
        }
    }
    update();
}

void activate(int idx) {
    if (idx < 0 || idx >= int(m.items.size())) return;
    Item& it = m.items[size_t(idx)];
    switch (it.kind) {
    case Item::Sub: go(it.page); break;
    case Item::Toggle: adjust(idx, 1); break;
    case Item::Value:
        m.editing = !m.editing;
        update();
        break;
    case Item::Action: {
        const auto fn = it.action;  // the action may rebuild the item list
        fn();
        break;
    }
    default: break;
    }
}

void moveSelection(int steps) {
    const int n = int(m.items.size());
    int s = m.sel;
    const int dir = steps > 0 ? 1 : -1;
    for (int k = 0; k < std::abs(steps); ++k) {
        int t = s + dir;
        while (t >= 0 && t < n && m.items[size_t(t)].kind == Item::Text) t += dir;
        if (t < 0 || t >= n) break;
        s = t;
    }
    m.sel = s;
    update();
}

}  // namespace

// ------------------------------------------------------------------------------------------------ public
void build(lv_obj_t* scr) {
    const Fonts& f = fonts();
    m.root = box(scr, 0, kTopH, 480, 320 - kTopH, theme::bg(), 0);
    lv_obj_add_flag(m.root, LV_OBJ_FLAG_CLICKABLE);  // swallow taps meant for the screen under it
    lv_obj_t* b = button(m.root, LV_SYMBOL_LEFT " Back", onBack, nullptr, 100, kHeadH - 6);
    lv_obj_set_pos(b, 6, 2);
    lv_obj_set_style_bg_color(b, theme::chipOff(), 0);
    m.title = label(m.root, "", f.mid, theme::text());
    lv_obj_align(m.title, LV_ALIGN_TOP_MID, 0, 6);
    m.list = lv_obj_create(m.root);
    lv_obj_remove_style_all(m.list);
    lv_obj_set_pos(m.list, 6, kHeadH + 2);
    lv_obj_set_size(m.list, 468, 320 - kTopH - kHeadH - 4);
    lv_obj_set_flex_flow(m.list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(m.list, 4, 0);
    lv_obj_set_scroll_dir(m.list, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(m.list, LV_SCROLLBAR_MODE_AUTO);
    m.items.clear();
    lv_obj_add_flag(m.root, LV_OBJ_FLAG_HIDDEN);
}

bool isOpen() { return m.open; }

void open(Page p) {
    if (!m.root) return;
    mainscreen::closeOverlays();
    if (!m.dirty) m.edit = app().settings();
    m.open = true;
    show(m.root, true);
    lv_obj_move_foreground(m.root);
    go(p);
}

void close() {
    if (!m.open) return;
    save();
    m.open = false;
    m.editing = false;
    m.items.clear();
    if (m.list) lv_obj_clean(m.list);
    if (m.root) show(m.root, false);
}

void reopenAfterRebuild() {
    if (!m.open) return;
    const int sel = m.sel;
    m.open = false;
    open(m.page);
    m.sel = sel;
    update();
}

void onPanel(const board::PanelInput& in) {
    using namespace board::panel;
    int steps = 0;
    for (int s : in.steps) steps += s;
    if (steps) {
        if (m.editing) adjust(m.sel, steps);
        else moveSelection(steps);
    }
    const uint16_t pushes = (1u << Knob1) | (1u << Knob2) | (1u << Knob3) | (1u << Knob4);
    if (in.pressed & pushes) {
        if (state().s.alarm) send(CommandType::Silence);
        else activate(m.sel);
    }
    if (in.pressed & (1u << Stop)) {
        if (state().s.alarm) send(CommandType::Silence);
        else if (m.editing) {
            m.editing = false;
            update();
        } else {
            back();
        }
    }
}

void update() {
    if (!m.open) return;
    if (!m.dirty) m.edit = state().st;
    for (size_t k = 0; k < m.items.size(); ++k) {
        Item& it = m.items[k];
        if (!it.row) continue;
        if (it.kind == Item::Text) {
            if (m.page == About) setText(it.row, aboutText());
            continue;
        }
        const bool sel = int(k) == m.sel;
        lv_obj_set_style_bg_color(it.row, sel ? theme::panel2() : theme::panel(), 0);
        lv_obj_set_style_border_width(it.row, sel && m.editing ? 2 : 0, 0);
        if (it.value) {
            if (it.kind == Item::Toggle) {
                const bool on = it.get();
                setText(it.value, on ? "ON" : "off");
                lv_obj_set_style_text_color(it.value, on ? theme::accent() : theme::muted(), 0);
            } else {
                const int v = it.get();
                setText(it.value, it.fmt ? it.fmt(v) : std::to_string(v));
            }
        }
    }
    // Keep the knob's row in view (only when it moved, so touch scrolling is left alone).
    static lv_obj_t* shown = nullptr;
    if (m.sel >= 0 && m.sel < int(m.items.size()) && m.items[size_t(m.sel)].row && m.items[size_t(m.sel)].row != shown) {
        shown = m.items[size_t(m.sel)].row;
        lv_obj_scroll_to_view(shown, LV_ANIM_OFF);
    }
}

void tick() {
    if (m.tapped >= 0) {
        const int i = m.tapped;
        m.tapped = -1;
        if (m.open) tapRow(i);
    }
    if (m.backTapped) {
        m.backTapped = false;
        if (m.open) back();
    }
    if (m.dirty && millis() - m.changedAt > kSaveDelayMs) save();
}

}  // namespace ui::menu
