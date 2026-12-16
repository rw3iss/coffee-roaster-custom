// Simulator board: the LITE board's capabilities, the front panel from the PC keyboard, LEDs in the window title.
#pragma once
#include <cstdint>
#include "board/Pins.h"
#include "roaster/Settings.h"
#include "roaster/Types.h"

namespace board {

struct Caps {
    bool probe[roaster::kProbeCount] = {true, true, true};
    bool heat2 = true, master = true;
    bool drumSpeed = true, coolMotorSpeed = true;
    bool convection = true;
    bool panel = true, touch = true, watchdog = false, speaker = true;
};

struct PanelInput {
    uint16_t held = 0;
    uint16_t pressed = 0;
    uint16_t longPressed = 0;
    int steps[panel::kKnobCount] = {0, 0, 0, 0};
};

class Board {
public:
    const Caps& caps() const { return caps_; }
    Caps& simCaps() { return caps_; }

    bool readPanel(PanelInput& in);  // keyboard input since the last call (sim/lvgl/src/Keys.cpp)
    void setLeds(uint8_t onMask) { leds_ = onMask; }
    uint8_t leds() const { return leds_; }
    bool readTouch(uint16_t&, uint16_t&) { return false; }  // the mouse is the touch screen (LVGL SDL driver)

private:
    Caps caps_;
    uint8_t leds_ = 0;
};

}  // namespace board
