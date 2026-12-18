// The display on the PC: ui::beginDisplay (firmware/src/ui/Display.h) opens an SDL2 window instead of the
// ST7796S; the mouse is the touch screen. Also the keyboard (front panel + simulator keys), the window title
// and the plant window. Runs on the firmware's UI task (a thread here), like every LVGL call.
#include "ui/Display.h"
#include <SDL2/SDL.h>
#include <lvgl.h>
#include <unistd.h>
#include "Arduino.h"
#include "Plant.h"
#include "Sim.h"
#include "app/App.h"

using namespace roaster;
namespace pnl = board::panel;

namespace {

lv_display_t* gMain = nullptr;
int gBacklight = 100;
int gShots = 0;

SDL_Window* windowOf(lv_display_t* d) {
    return d ? SDL_RenderGetWindow(static_cast<SDL_Renderer*>(lv_sdl_window_get_renderer(d))) : nullptr;
}

bool panelButton(SDL_Keycode k, pnl::Button& b) {
    switch (k) {
        case SDLK_1: b = pnl::Start; return true;
        case SDLK_2: b = pnl::Mark; return true;
        case SDLK_3: b = pnl::Stop; return true;
        case SDLK_e: b = pnl::Knob1; return true;
        case SDLK_d: b = pnl::Knob2; return true;
        case SDLK_c: b = pnl::Knob3; return true;
        case SDLK_RETURN:
        case SDLK_KP_ENTER: b = pnl::Knob4; return true;
        default: return false;
    }
}

void toggle(bool sim::PlantParams::*field, const char* what) {
    sim::PlantParams p = sim::Plant::get().params();
    p.*field = !(p.*field);
    sim::Plant::get().setParams(p);
    sim::log("%s %s", what, p.*field ? "ON" : "off");
}

void toggleProbe(int i, const char* name) {
    sim::PlantParams p = sim::Plant::get().params();
    p.openProbe[i] = !p.openProbe[i];
    sim::Plant::get().setParams(p);
    sim::log("%s probe %s", name, p.openProbe[i] ? "OPEN (disconnected)" : "connected");
}

void simKey(SDL_Keycode k) {
    switch (k) {
        case SDLK_t: sim::cycleSpeed(); sim::log("time x%d", sim::speed()); break;
        case SDLK_SPACE: sim::setPaused(!sim::paused()); sim::log(sim::paused() ? "paused" : "running"); break;
        case SDLK_p: sim::togglePlantWindow(); break;
        case SDLK_b: sim::Plant::get().beansButton(); break;
        case SDLK_F5: toggleProbe(kBean1, "bean 1"); break;
        case SDLK_F6: toggleProbe(kBean2, "bean 2"); break;
        case SDLK_F7: toggleProbe(kEnv, "environment"); break;
        case SDLK_F8: {
            sim::PlantParams p = sim::Plant::get().params();
            p.roomC = p.roomC > 15 ? 8 : 22;
            sim::Plant::get().setParams(p);
            sim::log("room %.0f C", double(p.roomC));
            break;
        }
        case SDLK_F9: toggle(&sim::PlantParams::heaterStuckOn, "heater stuck on (shorted SSR)"); break;
        case SDLK_F10: toggle(&sim::PlantParams::heaterDead, "heater dead (open element)"); break;
        case SDLK_F11: toggle(&sim::PlantParams::noisyProbes, "noisy probes"); break;
        case SDLK_F12: {
            char name[32];
            snprintf(name, sizeof name, "screen-%d.bmp", ++gShots);
            sim::saveShot(gMain, name);
            break;
        }
        case SDLK_F1: sim::printHelp(); break;
        default: break;
    }
}

// Sees every SDL event as it is queued (on this thread, inside LVGL's SDL event poll). Returns 0 to drop it.
int filter(void*, SDL_Event* e) {
    switch (e->type) {
        case SDL_QUIT:
            fflush(stdout);
            _exit(0);
        case SDL_WINDOWEVENT:
            if (e->window.event == SDL_WINDOWEVENT_CLOSE) {
                SDL_Window* plant = windowOf(sim::plantDisplay());
                if (plant && e->window.windowID == SDL_GetWindowID(plant)) {
                    SDL_HideWindow(plant);  // P shows it again
                    return 0;
                }
                fflush(stdout);
                _exit(0);
            }
            return 1;
        case SDL_MOUSEWHEEL: {
            SDL_Window* main = windowOf(gMain);
            if (e->wheel.y && main && e->wheel.windowID == SDL_GetWindowID(main)) sim::knobTurn(3, e->wheel.y > 0 ? 1 : -1);
            return 1;
        }
        case SDL_KEYDOWN:
        case SDL_KEYUP: {
            const SDL_Keycode k = e->key.keysym.sym;
            pnl::Button b;
            if (panelButton(k, b)) {
                if (e->type == SDL_KEYDOWN) sim::keyDown(b);
                else sim::keyUp(b);
                return 1;
            }
            if (e->type != SDL_KEYDOWN) return 1;
            switch (k) {  // knob turns repeat while the key is held
                case SDLK_q: sim::knobTurn(0, -1); return 1;
                case SDLK_w: sim::knobTurn(0, 1); return 1;
                case SDLK_a: sim::knobTurn(1, -1); return 1;
                case SDLK_s: sim::knobTurn(1, 1); return 1;
                case SDLK_z: sim::knobTurn(2, -1); return 1;
                case SDLK_x: sim::knobTurn(2, 1); return 1;
                case SDLK_LEFT: sim::knobTurn(3, -1); return 1;
                case SDLK_RIGHT: sim::knobTurn(3, 1); return 1;
                default: break;
            }
            if (!e->key.repeat) simKey(k);
            return 1;
        }
        default: return 1;
    }
}

void updateTitle(lv_timer_t*) {
    const uint8_t leds = sim::leds();
    Snapshot s;
    App::instance().snapshot(s);
    const sim::PlantState p = sim::Plant::get().state();
    char t[200];
    snprintf(t, sizeof t, "Roaster (PC sim)  x%d%s  |  HEAT %s  ALARM %s  |  %s  |  beans %.0f C  drum %.0f C  |  backlight %d%%",
             sim::speed(), sim::paused() ? " PAUSED" : "", (leds >> pnl::LedHeat) & 1 ? "(*)" : "( )",
             (leds >> pnl::LedAlarm) & 1 ? "(!)" : "( )", phaseName(s.phase), double(p.beanC), double(p.drumC), gBacklight);
    lv_sdl_window_set_title(gMain, t);
    sim::plantWindowUpdate();
}

}  // namespace

namespace sim {
lv_display_t* mainDisplay() { return gMain; }
void setBacklight(int pct) { gBacklight = pct; }
int backlight() { return gBacklight; }
}  // namespace sim

namespace ui {

bool beginDisplay() {
    lv_init();
    gMain = lv_sdl_window_create(kWidth, kHeight);  // also sets the LVGL tick (SDL_GetTicks, real time)
    if (!gMain) return false;
    lv_sdl_window_set_zoom(gMain, uint8_t(sim::options().zoom));
    lv_sdl_mouse_create();
    SDL_SetEventFilter(filter, nullptr);
    if (sim::options().plantWindow) sim::plantWindowCreate();
    lv_display_set_default(gMain);
    lv_timer_create(updateTitle, 250, nullptr);
    sim::watchdogStart();
    updateTitle(nullptr);
    if (!sim::options().script.empty()) sim::scriptStart(sim::options().script);
    return true;
}

void setBacklight(uint8_t pct) { sim::setBacklight(pct); }

}  // namespace ui
