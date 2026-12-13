#include "Ui.h"
#include <Arduino.h>
#include <lvgl.h>
#include <algorithm>
#include "Display.h"
#include "MainScreen.h"
#include "Menu.h"
#include "Widgets.h"
#include "app/App.h"

namespace ui {

using namespace roaster;

namespace {

constexpr uint32_t kPanelMs = 20, kChartMs = 1000;
constexpr int kDimPct = 20;

int gBuiltScale = -1;

void build() {
    lv_obj_t* scr = lv_screen_active();
    lv_obj_clean(scr);
    gBuiltScale = state().st.display.fontScale;
    setFontScale(gBuiltScale);
    theme::apply(fonts().body);
    mainscreen::build(scr);
    menu::build(scr);
    mainscreen::update();
    mainscreen::updateChart();
    menu::reopenAfterRebuild();
}

void setLeds(const Snapshot& s) {
    using namespace board::panel;
    uint8_t leds = 0;
    const bool running = s.phase != Phase::Idle && s.phase != Phase::Done && s.phase != Phase::Fault;
    if (running) leds |= 1u << LedStart;
    if (s.out.heat1 || s.out.heat2) leds |= 1u << LedHeat;
    if (s.out.drum) leds |= 1u << LedDrum;
    if (s.out.exhaustFan) leds |= 1u << LedFan;
    if (s.out.coolMotor || s.out.coolFan) leds |= 1u << LedCool;
    if (s.out.eject) leds |= 1u << LedEject;
    const bool alarm = s.alarm || s.phase == Phase::Fault || s.phase == Phase::EStop;
    if (alarm && (millis() / 400) % 2) leds |= 1u << LedAlarm;
    app().board().setLeds(leds);
}

// Returns true when anything was touched on the panel.
bool pollPanel(bool screen) {
    using namespace board::panel;
    board::PanelInput in;
    if (!app().board().readPanel(in)) return false;
    const bool active = in.pressed || in.longPressed || in.steps[0] || in.steps[1] || in.steps[2] || in.steps[3];
    if (!screen) {  // no display: the keys still work
        if (in.longPressed & (1u << Stop)) send(CommandType::EStop);
        else if (in.pressed & (1u << Stop)) send(state().s.alarm ? CommandType::Silence : CommandType::Stop);
        if (in.pressed & (1u << Start)) send(CommandType::Preheat);
        return active;
    }
    if (in.longPressed & (1u << Stop)) {
        mainscreen::emergencyStop();
        return true;
    }
    if (menu::isOpen()) menu::onPanel(in);
    else mainscreen::onPanel(in);
    return active;
}

void task(void*) {
    state().st = app().settings();
    const bool screen = beginDisplay();
    if (screen) build();
    uint32_t lastRefresh = 0, lastChart = 0, lastPanel = 0, lastInput = millis();
    int backlight = -1;
    for (;;) {
        const uint32_t now = millis();
        if (now - lastPanel >= kPanelMs) {
            lastPanel = now;
            app().snapshot(state().s);
            if (pollPanel(screen)) lastInput = now;
            setLeds(state().s);
        }
        if (screen) {
            const int refreshMs = std::clamp(state().st.display.refreshMs, 100, 1000);
            if (now - lastRefresh >= uint32_t(refreshMs)) {
                lastRefresh = now;
                state().st = app().settings();
                if (state().st.display.fontScale != gBuiltScale) build();
                mainscreen::update();
                menu::update();

                // Backlight: brightness, dimmed after dimAfterMin idle minutes (idle / done only).
                const DisplaySettings& d = state().st.display;
                const uint32_t idleMs = std::min<uint32_t>(now - lastInput, lv_display_get_inactive_time(nullptr));
                const Phase ph = state().s.phase;
                const bool dim = d.dimAfterMin > 0 && (ph == Phase::Idle || ph == Phase::Done) && !state().s.alarm &&
                                 idleMs >= uint32_t(d.dimAfterMin) * 60000u;
                const int want = dim ? std::min(kDimPct, d.brightness) : std::clamp(d.brightness, 10, 100);
                if (want != backlight) {
                    backlight = want;
                    setBacklight(uint8_t(want));
                }
            }
            if (now - lastChart >= kChartMs) {
                lastChart = now;
                mainscreen::updateChart();
            }
            menu::tick();
            mainscreen::tick();
            lv_timer_handler();
        }
        vTaskDelay(pdMS_TO_TICKS(5));
    }
}

}  // namespace

void start() { xTaskCreatePinnedToCore(task, "ui", 16384, nullptr, 2, nullptr, 0); }

}  // namespace ui
