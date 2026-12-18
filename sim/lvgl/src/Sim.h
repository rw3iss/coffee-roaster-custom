// Shared pieces of the PC simulator (the whole firmware on a virtual board; see sim/lvgl/README.md).
#pragma once
#include <cstdint>
#include <string>
#include "board/Board.h"

typedef struct _lv_display_t lv_display_t;

namespace sim {

// ---- simulated time (SimRtos.cpp): millis(), FreeRTOS ticks and delays all run on it
uint32_t nowMs();
int speed();           // x1, x2, x5, x10, x20
void setSpeed(int x);
void cycleSpeed();
bool paused();
void setPaused(bool p);
void sleepMs(uint32_t simMs);  // sleeps simulated time (waits while paused)

// ---- options (main.cpp)
struct Options {
    int zoom = 2;
    bool headless = false;
    bool mute = false;
    bool plantWindow = true;
    int wsPort = 8765;           // WebSocket link for the web app; 0 = off
    std::string dataDir = "sim-data";
    std::string script;          // --script steps
};
Options& options();
void log(const char* fmt, ...);  // "[sim] ..." on stdout

// ---- front panel from the keyboard (Keys.cpp); Board::readPanel takes what was collected
void keyDown(board::panel::Button b);
void keyUp(board::panel::Button b);
void knobTurn(int knob, int steps);
void takePanel(board::PanelInput& in);
uint8_t leds();
void setLeds(uint8_t mask);

// ---- windows (Display.cpp, PlantWindow.cpp, Script.cpp); UI thread only
lv_display_t* mainDisplay();
lv_display_t* plantDisplay();
void setBacklight(int pct);
int backlight();
void togglePlantWindow();
void plantWindowCreate();   // after lv_init + the main window
void plantWindowUpdate();   // every 250 ms
void scriptStart(const std::string& steps);
bool saveShot(lv_display_t* d, const std::string& path);
void click(int x, int y, bool down, bool plant = false);

void printHelp();
void watchdogStart();  // UI thread stalls 3 s: print thread backtraces (Watchdog.cpp)

}  // namespace sim
