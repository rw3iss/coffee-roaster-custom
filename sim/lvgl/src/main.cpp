// Coffee Roaster PC simulator: the whole firmware (app, services, UI, roast logic) on a virtual LITE board.
// The firmware's setup() / loop() run here; its tasks (control, UI, speaker) are threads; the board's sensors
// and outputs are a simulated roaster (Plant.cpp). Keys: printHelp() below, or F1.
#include <unistd.h>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <string>
#include <LittleFS.h>
#include <SDL2/SDL.h>
#include "Arduino.h"
#include "Sim.h"
#include "WsLink.h"
#include "app/App.h"

void setup();
void loop();

namespace {
char** gArgv = nullptr;
}

EspClass ESP;

void EspClass::restart() {
    sim::log("reboot");
    fflush(stdout);
    execv("/proc/self/exe", gArgv);  // the same options; the data folder keeps settings, profiles and logs
    _exit(1);
}

namespace sim {

Options& options() {
    static Options o;
    return o;
}

void log(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    char buf[512];
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    printf("[sim %3u:%02u] %s\n", unsigned(nowMs() / 60000), unsigned(nowMs() / 1000 % 60), buf);
    fflush(stdout);
}

void printHelp() {
    printf(
        "\nRoaster PC simulator: the firmware on a virtual LITE board\n"
        "  Front panel E2\n"
        "    HEAT knob   Q / W turn   E push        AIR knob   A / S turn   D push\n"
        "    DRUM knob   Z / X turn   C push        MORE knob  Left / Right or mouse wheel   Enter push\n"
        "    START 1     MARK 2     STOP 3 (hold 2 s = emergency stop)\n"
        "    Touch screen: the mouse\n"
        "  Simulator\n"
        "    T time x1/x2/x5/x10/x20   Space pause   P plant window   B load beans / empty the tray\n"
        "    F5 / F6 / F7 bean 1 / bean 2 / env probe open   F8 cold room   F9 heater stuck on\n"
        "    F10 heater dead   F11 noisy probes   F12 screenshot   F1 this help\n\n");
    fflush(stdout);
}

}  // namespace sim

int main(int argc, char** argv) {
    gArgv = argv;
    sim::Options& o = sim::options();
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        const bool more = i + 1 < argc;
        if (a == "--zoom" && more) o.zoom = std::max(1, std::min(4, atoi(argv[++i])));
        else if (a == "--speed" && more) sim::setSpeed(atoi(argv[++i]));
        else if (a == "--headless") o.headless = true;
        else if (a == "--mute") o.mute = true;
        else if (a == "--no-plant") o.plantWindow = false;
        else if (a == "--ws-port" && more) o.wsPort = atoi(argv[++i]);
        else if (a == "--data" && more) o.dataDir = argv[++i];
        else if (a == "--fresh") {
            char tmpl[] = "/tmp/roaster-sim-XXXXXX";
            if (const char* d = mkdtemp(tmpl)) o.dataDir = d;
        } else if (a == "--script" && more) o.script = argv[++i];
        else {
            printf("usage: %s [--zoom 1..4] [--speed 1|2|5|10|20] [--headless] [--mute] [--no-plant]\n"
                   "          [--ws-port N (0 = off)] [--data DIR | --fresh] [--script \"steps\"]\n", argv[0]);
            return 1;
        }
    }
    SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");  // Ctrl+C / kill end the program at once, even if the UI is stuck
    if (o.headless) {
        SDL_setenv("SDL_VIDEODRIVER", "offscreen", 1);  // no windows (screenshots, checks)
        o.mute = true;
    }
    simfs::setRoot(o.dataDir);
    sim::printHelp();
    sim::log("data folder: %s (the board's flash: settings, profiles, logs, sounds)", o.dataDir.c_str());

    static sim::WsLink ws(o.wsPort);
    if (o.wsPort > 0) App::instance().addLink(&ws);
    setup();  // the firmware's: links, App::begin (board, storage, control task), sound, UI task
    for (;;) loop();
}
