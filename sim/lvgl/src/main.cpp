// Coffee Roaster LVGL simulator. The firmware's UI (firmware/src/ui) runs unchanged in an SDL2 window; the
// keyboard is the E2 front panel; the real roast controller drives a simulated roaster.
// Keys: see README.md or press F1.
#include <SDL2/SDL.h>
#include <lvgl.h>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include "Arduino.h"
#include "Sim.h"
#include "app/App.h"
#include "ui/Ui.h"

using namespace roaster;
namespace pnl = board::panel;

namespace {

const auto kStart = std::chrono::steady_clock::now();
lv_display_t* gDisplay = nullptr;
int gZoom = 2;
int gBacklight = 100;
const int kSpeeds[] = {1, 2, 5, 10, 20};
int gSpeed = 0;           // index into kSpeeds
uint32_t gSimAccMs = 0;   // simulated ms not yet stepped
uint32_t gTitleAt = 0;

// Panel input collected from SDL events between two Board::readPanel calls.
struct Keys {
    uint16_t held = 0, pressed = 0, longPressed = 0, longDone = 0;
    uint32_t downAt[pnl::ButtonCount] = {};
    int steps[pnl::kKnobCount] = {};
} gKeys;

void help() {
    printf(
        "\nRoaster simulator keys (front panel E2)\n"
        "  HEAT knob   Q / W turn   E push\n"
        "  AIR knob    A / S turn   D push\n"
        "  DRUM knob   Z / X turn   C push\n"
        "  MORE knob   Left / Right or mouse wheel turn   Enter push\n"
        "  START 1    MARK 2    STOP 3 (hold 2 s = emergency stop)\n"
        "  Touch screen: the mouse\n"
        "  Simulator:  T time speed x1/x2/x5/x10/x20   F5/F6/F7 bean 1 / bean 2 / env probe fault\n"
        "              F8 cold room on / off   F1 this help\n\n");
    fflush(stdout);
}

void turn(int knob, int dir) { gKeys.steps[knob] += dir; }

void buttonDown(pnl::Button b, bool repeat) {
    if (repeat) return;
    const uint16_t bit = uint16_t(1u << b);
    gKeys.held |= bit;
    gKeys.pressed |= bit;
    gKeys.longDone &= uint16_t(~bit);
    gKeys.downAt[b] = millis();
}

void buttonUp(pnl::Button b) { gKeys.held &= uint16_t(~(1u << b)); }

bool button(SDL_Keycode k, pnl::Button& b) {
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

void toggleProbe(int i, const char* name) {
    bool& ok = App::instance().plant().probeOk[i];
    ok = !ok;
    printf("[sim] %s probe %s\n", name, ok ? "connected" : "disconnected");
    fflush(stdout);
}

// Watches events without taking them from LVGL's SDL driver (it polls the queue in lv_timer_handler).
int onEvent(void*, SDL_Event* e) {
    if (e->type == SDL_MOUSEWHEEL) {
        if (e->wheel.y) turn(3, e->wheel.y > 0 ? 1 : -1);
        return 0;
    }
    if (e->type != SDL_KEYDOWN && e->type != SDL_KEYUP) return 0;
    const SDL_Keycode k = e->key.keysym.sym;
    pnl::Button b;
    if (button(k, b)) {
        if (e->type == SDL_KEYDOWN) buttonDown(b, e->key.repeat);
        else buttonUp(b);
        return 0;
    }
    if (e->type != SDL_KEYDOWN) return 0;
    switch (k) {  // knob turns: key repeat turns on while held
        case SDLK_q: turn(0, -1); break;
        case SDLK_w: turn(0, 1); break;
        case SDLK_a: turn(1, -1); break;
        case SDLK_s: turn(1, 1); break;
        case SDLK_z: turn(2, -1); break;
        case SDLK_x: turn(2, 1); break;
        case SDLK_LEFT: turn(3, -1); break;
        case SDLK_RIGHT: turn(3, 1); break;
        default: break;
    }
    if (e->key.repeat) return 0;
    switch (k) {
        case SDLK_t:
            gSpeed = (gSpeed + 1) % int(sizeof kSpeeds / sizeof kSpeeds[0]);
            printf("[sim] time x%d\n", kSpeeds[gSpeed]);
            fflush(stdout);
            break;
        case SDLK_F5: toggleProbe(kBean1, "bean 1"); break;
        case SDLK_F6: toggleProbe(kBean2, "bean 2"); break;
        case SDLK_F7: toggleProbe(kEnv, "environment"); break;
        case SDLK_F8: {
            float& a = App::instance().plant().ambient;
            a = a > 20 ? 10 : 24;
            printf("[sim] room %.0f C\n", double(a));
            fflush(stdout);
            break;
        }
        case SDLK_F1: help(); break;
        default: break;
    }
    return 0;
}

void updateTitle() {
    App& app = App::instance();
    const uint8_t leds = app.board().leds();
    Snapshot s;
    app.snapshot(s);
    char t[160];
    snprintf(t, sizeof t, "Roaster sim  x%d  |  HEAT %s  ALARM %s  |  %s  BT %.1f  ET %.1f  |  backlight %d%%",
             kSpeeds[gSpeed], (leds >> pnl::LedHeat) & 1 ? "(*)" : "( )", (leds >> pnl::LedAlarm) & 1 ? "(!)" : "( )",
             phaseName(s.phase), double(app.plant().bt), double(app.plant().et), gBacklight);
    lv_sdl_window_set_title(gDisplay, t);
}


// ------------------------------------------------------------------ --shot and --script (screenshots, demos, checks)

// Saves the screen (LVGL's frame buffer, 480 x 320, RGB565) as a 24-bit BMP.
bool saveShot(const std::string& path) {
    lv_draw_buf_t* b = gDisplay ? lv_display_get_buf_active(gDisplay) : nullptr;
    if (!b || !b->data) return false;
    const int w = b->header.w, h = b->header.h, stride = b->header.stride;
    const int row = (w * 3 + 3) & ~3;
    const uint32_t size = 54 + uint32_t(row) * h;
    uint8_t hdr[54] = {'B', 'M'};
    auto put = [&](int at, uint32_t v, int n) {
        for (int i = 0; i < n; ++i) hdr[at + i] = uint8_t(v >> (8 * i));
    };
    put(2, size, 4), put(10, 54, 4), put(14, 40, 4), put(18, uint32_t(w), 4), put(22, uint32_t(h), 4);
    put(26, 1, 2), put(28, 24, 2), put(34, uint32_t(row) * h, 4);
    std::ofstream f(path, std::ios::binary);
    f.write(reinterpret_cast<const char*>(hdr), 54);
    std::vector<uint8_t> line(size_t(row), 0);
    for (int y = h - 1; y >= 0; --y) {
        const uint16_t* px = reinterpret_cast<const uint16_t*>(b->data + size_t(y) * stride);
        for (int x = 0; x < w; ++x) {
            const uint16_t c = px[x];
            line[x * 3 + 0] = uint8_t((c & 0x1F) << 3);
            line[x * 3 + 1] = uint8_t(((c >> 5) & 0x3F) << 2);
            line[x * 3 + 2] = uint8_t(((c >> 11) & 0x1F) << 3);
        }
        f.write(reinterpret_cast<const char*>(line.data()), row);
    }
    printf("[sim] screenshot %s\n", path.c_str());
    fflush(stdout);
    return bool(f);
}

// Touch at screen point (x, y): a left click sent through SDL, so LVGL's mouse driver sees it.
void click(int x, int y, bool down) {
    SDL_Window* win = SDL_RenderGetWindow(static_cast<SDL_Renderer*>(lv_sdl_window_get_renderer(gDisplay)));
    SDL_Event e = {};
    e.type = down ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP;
    e.button.windowID = SDL_GetWindowID(win);
    e.button.button = SDL_BUTTON_LEFT;
    e.button.state = down ? SDL_PRESSED : SDL_RELEASED;
    e.button.x = x * gZoom;
    e.button.y = y * gZoom;
    SDL_PushEvent(&e);
}

// Script: space-separated steps, run in order (see README.md).
std::vector<std::string> gScript;
size_t gStep = 0;
uint32_t gWaitUntil = 0;
pnl::Button gHeld = pnl::ButtonCount;
uint32_t gReleaseAt = 0;
bool gClickUp = false;
int gClickX = 0, gClickY = 0;

bool buttonByName(const std::string& n, pnl::Button& b) {
    static const struct {
        const char* name;
        pnl::Button b;
    } kNames[] = {{"start", pnl::Start}, {"mark", pnl::Mark}, {"stop", pnl::Stop}, {"heat", pnl::Knob1},
                  {"air", pnl::Knob2},   {"drum", pnl::Knob3}, {"more", pnl::Knob4}};
    for (const auto& k : kNames)
        if (n == k.name) {
            b = k.b;
            return true;
        }
    return false;
}

int knobByName(const std::string& n) {
    if (n == "heat") return 0;
    if (n == "air") return 1;
    if (n == "drum") return 2;
    if (n == "more") return 3;
    return -1;
}

void runScript() {
    const uint32_t now = millis();
    if (gHeld != pnl::ButtonCount && now >= gReleaseAt) {
        buttonUp(gHeld);
        gHeld = pnl::ButtonCount;
    }
    if (gClickUp && now >= gReleaseAt) {
        click(gClickX, gClickY, false);
        gClickUp = false;
    }
    while (gStep < gScript.size() && now >= gWaitUntil && gHeld == pnl::ButtonCount && !gClickUp) {
        std::string step = gScript[gStep++];
        std::vector<std::string> a;
        std::stringstream ss(step);
        for (std::string part; std::getline(ss, part, ':');) a.push_back(part);
        pnl::Button b;
        if (a[0] == "wait" && a.size() == 2) gWaitUntil = now + uint32_t(atof(a[1].c_str()) * 1000);
        else if (a[0] == "press" && a.size() >= 2 && buttonByName(a[1], b)) {  // press:stop[:seconds held]
            buttonDown(b, false);
            gHeld = b;
            gReleaseAt = now + (a.size() == 3 ? uint32_t(atof(a[2].c_str()) * 1000) : 150);
            gWaitUntil = gReleaseAt + 100;
        } else if (a[0] == "turn" && a.size() == 3 && knobByName(a[1]) >= 0) {  // turn:air:+3
            turn(knobByName(a[1]), atoi(a[2].c_str()));
            gWaitUntil = now + 100;
        } else if (a[0] == "click" && a.size() == 3) {  // click:x:y (screen pixels)
            gClickX = atoi(a[1].c_str()), gClickY = atoi(a[2].c_str());
            click(gClickX, gClickY, true);
            gClickUp = true;
            gReleaseAt = now + 120;
            gWaitUntil = gReleaseAt + 150;
        } else if (a[0] == "speed" && a.size() == 2) {
            for (int s = 0; s < int(sizeof kSpeeds / sizeof kSpeeds[0]); ++s)
                if (kSpeeds[s] <= atoi(a[1].c_str())) gSpeed = s;
        } else if (a[0] == "probe" && a.size() == 2) {  // probe:bean1 | bean2 | env (toggles a fault)
            if (a[1] == "bean1") toggleProbe(kBean1, "bean 1");
            else if (a[1] == "bean2") toggleProbe(kBean2, "bean 2");
            else if (a[1] == "env") toggleProbe(kEnv, "environment");
        } else if (a[0] == "shot" && a.size() == 2) {
            lv_refr_now(gDisplay);
            saveShot(a[1]);
        } else if (a[0] == "quit") {
            exit(0);
        } else {
            printf("[sim] bad script step: %s\n", step.c_str());
            exit(2);
        }
    }
}

}  // namespace

// ------------------------------------------------------------------ hooks the firmware's UI files call

uint32_t millis() {
    return uint32_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - kStart).count());
}

int xTaskCreatePinnedToCore(TaskFunction_t fn, const char*, uint32_t, void* arg, unsigned, void*, int) {
    fn(arg);  // the UI task loops forever; vTaskDelay runs everything else
    return 1;
}

void vTaskDelay(TickType_t ms) {
    static bool watching = false;
    if (!watching && gDisplay) {
        SDL_AddEventWatch(onEvent, nullptr);
        watching = true;
    }
    SDL_Delay(ms);
    gSimAccMs += ms * uint32_t(kSpeeds[gSpeed]);
    while (gSimAccMs >= 100) {  // the control task: 10 Hz of simulated time
        gSimAccMs -= 100;
        App::instance().step(100);
    }
    if (gDisplay && !gScript.empty()) runScript();
    const uint32_t now = millis();
    if (gDisplay && now - gTitleAt >= 250) {
        gTitleAt = now;
        updateTitle();
    }
}

bool board::Board::readPanel(PanelInput& in) {
    const uint32_t now = millis();
    for (int b = 0; b < pnl::ButtonCount; ++b) {
        const uint16_t bit = uint16_t(1u << b);
        if ((gKeys.held & bit) && !(gKeys.longDone & bit) && now - gKeys.downAt[b] >= pnl::kLongPressMs) {
            gKeys.longPressed |= bit;
            gKeys.longDone |= bit;
        }
    }
    in.held = gKeys.held;
    in.pressed = gKeys.pressed;
    in.longPressed = gKeys.longPressed;
    for (int k = 0; k < pnl::kKnobCount; ++k) in.steps[k] = gKeys.steps[k], gKeys.steps[k] = 0;
    gKeys.pressed = gKeys.longPressed = 0;
    return true;
}

namespace sim {
int zoom() { return gZoom; }
void setDisplay(lv_display_t* d) { gDisplay = d; }
void setBacklight(int pct) { gBacklight = pct; }
}  // namespace sim

int main(int argc, char** argv) {
    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--zoom") && i + 1 < argc) gZoom = std::max(1, std::min(4, atoi(argv[++i])));
        else if (!strcmp(argv[i], "--speed") && i + 1 < argc) {
            const int want = atoi(argv[++i]);
            for (int s = 0; s < int(sizeof kSpeeds / sizeof kSpeeds[0]); ++s)
                if (kSpeeds[s] <= want) gSpeed = s;
        } else if (!strcmp(argv[i], "--headless")) {
            SDL_setenv("SDL_VIDEODRIVER", "offscreen", 1);  // no window (screenshots, checks)
        } else if (!strcmp(argv[i], "--script") && i + 1 < argc) {
            std::stringstream ss(argv[++i]);
            for (std::string step; ss >> step;) gScript.push_back(step);
        } else {
            printf("usage: %s [--zoom 1..4] [--speed 1|2|5|10|20] [--headless] [--script \"steps\"]\n", argv[0]);
            return 1;
        }
    }
    help();
    App::instance().begin();
    ui::start();  // does not return; closing the window exits
    return 0;
}
