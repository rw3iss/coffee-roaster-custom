// --script: steps run in order on the UI task, against simulated time (README.md lists them). Also the
// screenshot and click helpers they use.
#include <SDL2/SDL.h>
#include <lvgl.h>
#include <unistd.h>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include "Arduino.h"
#include "Plant.h"
#include "Sim.h"
#include "services/Api.h"

namespace pnl = board::panel;
using namespace roaster;

namespace {

std::vector<std::string> gSteps;
size_t gNext = 0;
uint32_t gWaitUntil = 0;
pnl::Button gHeld = pnl::ButtonCount;
uint32_t gReleaseAt = 0;
bool gClickUp = false;
int gClickX = 0, gClickY = 0;
bool gClickPlant = false;

// A link that prints what the API answers (api:{...} steps).
class PrintLink final : public services::Link {
public:
    const char* name() const override { return "script"; }
    void begin() override {}
    void poll() override {}
    void send(const std::string& line) override { printf("[api] %s\n", line.c_str()); }
    bool connected() const override { return true; }
} gPrint;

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

void setParam(const std::string& what, const std::string& value) {
    sim::PlantParams p = sim::Plant::get().params();
    const float v = float(atof(value.c_str()));
    if (what == "room") p.roomC = v;
    else if (what == "batch") p.batchG = v;
    else if (what == "mains") p.mainsV = v;
    sim::Plant::get().setParams(p);
}

void fault(const std::string& name) {
    sim::PlantParams p = sim::Plant::get().params();
    bool* f = name == "bean1" ? &p.openProbe[kBean1] : name == "bean2" ? &p.openProbe[kBean2] : name == "env" ? &p.openProbe[kEnv]
            : name == "stuck" ? &p.heaterStuckOn : name == "dead" ? &p.heaterDead : name == "noisy" ? &p.noisyProbes : nullptr;
    if (!f) {
        sim::log("bad fault: %s", name.c_str());
        return;
    }
    *f = !*f;
    sim::Plant::get().setParams(p);
    sim::log("fault %s %s", name.c_str(), *f ? "ON" : "off");
}

void run(lv_timer_t*) {
    const uint32_t now = millis();
    if (gHeld != pnl::ButtonCount && int32_t(now - gReleaseAt) >= 0) {
        sim::keyUp(gHeld);
        gHeld = pnl::ButtonCount;
    }
    if (gClickUp && int32_t(now - gReleaseAt) >= 0) {
        sim::click(gClickX, gClickY, false, gClickPlant);
        gClickUp = false;
    }
    while (gNext < gSteps.size() && int32_t(now - gWaitUntil) >= 0 && gHeld == pnl::ButtonCount && !gClickUp) {
        const std::string step = gSteps[gNext++];
        if (step.rfind("api:", 0) == 0) {  // api:{"id":1,"cmd":"status"} (no spaces)
            const std::string out = services::Api::handle(step.substr(4), gPrint);
            if (!out.empty()) gPrint.send(out);
            continue;
        }
        std::vector<std::string> a;
        std::stringstream ss(step);
        for (std::string part; std::getline(ss, part, ':');) a.push_back(part);
        pnl::Button b;
        if (a[0] == "wait" && a.size() == 2) {
            gWaitUntil = now + uint32_t(atof(a[1].c_str()) * 1000);
        } else if (a[0] == "press" && a.size() >= 2 && buttonByName(a[1], b)) {  // press:stop[:seconds held]
            sim::keyDown(b);
            gHeld = b;
            gReleaseAt = now + (a.size() == 3 ? uint32_t(atof(a[2].c_str()) * 1000) : 150);
            gWaitUntil = gReleaseAt + 100;
        } else if (a[0] == "turn" && a.size() == 3 && knobByName(a[1]) >= 0) {  // turn:air:+3
            sim::knobTurn(knobByName(a[1]), atoi(a[2].c_str()));
            gWaitUntil = now + 100;
        } else if ((a[0] == "click" || (a[0] == "plantclick" && sim::plantDisplay())) && a.size() == 3) {
            // click:x:y on the screen, plantclick:x:y on the plant window (window pixels)
            gClickX = atoi(a[1].c_str()), gClickY = atoi(a[2].c_str());
            gClickPlant = a[0] == "plantclick";
            sim::click(gClickX, gClickY, true, gClickPlant);
            gClickUp = true;
            gReleaseAt = now + 120;
            gWaitUntil = gReleaseAt + 150;
        } else if (a[0] == "speed" && a.size() == 2) {
            sim::setSpeed(atoi(a[1].c_str()));
        } else if (a[0] == "pause") {
            sim::setPaused(true);
        } else if (a[0] == "run") {
            sim::setPaused(false);
        } else if ((a[0] == "probe" || a[0] == "fault") && a.size() == 2) {  // probe:bean1, fault:stuck
            fault(a[1]);
        } else if (a[0] == "beans") {
            sim::Plant::get().beansButton();
        } else if ((a[0] == "room" || a[0] == "batch" || a[0] == "mains") && a.size() == 2) {
            setParam(a[0], a[1]);
        } else if (a[0] == "shot" && a.size() == 2) {
            lv_refr_now(sim::mainDisplay());
            sim::saveShot(sim::mainDisplay(), a[1]);
        } else if (a[0] == "plantshot" && a.size() == 2 && sim::plantDisplay()) {
            sim::plantWindowUpdate();
            lv_refr_now(sim::plantDisplay());
            sim::saveShot(sim::plantDisplay(), a[1]);
        } else if (a[0] == "quit") {
            fflush(stdout);
            _exit(0);
        } else {
            sim::log("bad script step: %s", step.c_str());
            fflush(stdout);
            _exit(2);
        }
    }
}

}  // namespace

namespace sim {

void scriptStart(const std::string& steps) {
    std::stringstream ss(steps);
    for (std::string s; ss >> s;) gSteps.push_back(s);
    lv_timer_create(run, 10, nullptr);
}

// Saves a display (LVGL's frame buffer, RGB565) as a 24-bit BMP.
bool saveShot(lv_display_t* d, const std::string& path) {
    lv_draw_buf_t* b = d ? lv_display_get_buf_active(d) : nullptr;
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
    log("screenshot %s", path.c_str());
    return bool(f);
}

// Touch at screen point (x, y): a left click through SDL, so LVGL's mouse driver sees it.
void click(int x, int y, bool down, bool plant) {
    lv_display_t* d = plant ? plantDisplay() : mainDisplay();
    const int zoom = plant ? 1 : options().zoom;
    SDL_Window* win = SDL_RenderGetWindow(static_cast<SDL_Renderer*>(lv_sdl_window_get_renderer(d)));
    SDL_Event e = {};
    e.type = down ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP;
    e.button.windowID = SDL_GetWindowID(win);
    e.button.button = SDL_BUTTON_LEFT;
    e.button.state = down ? SDL_PRESSED : SDL_RELEASED;
    e.button.x = x * zoom;
    e.button.y = y * zoom;
    SDL_PushEvent(&e);
}

}  // namespace sim
