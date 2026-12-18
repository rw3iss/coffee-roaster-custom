// The E2 front panel from the PC keyboard (and scripts): keys and knob turns collected between two
// Board::readPanel calls, with the board's long-press rule (held kLongPressMs).
#include <atomic>
#include <mutex>
#include "Arduino.h"
#include "Sim.h"

namespace pnl = board::panel;

namespace {
std::mutex gM;
uint16_t gHeld = 0, gPressed = 0, gLong = 0, gLongDone = 0;
uint32_t gDownAt[pnl::ButtonCount] = {};
int gSteps[pnl::kKnobCount] = {};
std::atomic<uint8_t> gLeds{0};
}  // namespace

namespace sim {

void keyDown(pnl::Button b) {
    std::lock_guard<std::mutex> l(gM);
    const uint16_t bit = uint16_t(1u << b);
    if (gHeld & bit) return;
    gHeld |= bit;
    gPressed |= bit;
    gLongDone &= uint16_t(~bit);
    gDownAt[b] = millis();
}

void keyUp(pnl::Button b) {
    std::lock_guard<std::mutex> l(gM);
    gHeld &= uint16_t(~(1u << b));
}

void knobTurn(int knob, int steps) {
    std::lock_guard<std::mutex> l(gM);
    if (knob >= 0 && knob < pnl::kKnobCount) gSteps[knob] += steps;
}

void takePanel(board::PanelInput& in) {
    std::lock_guard<std::mutex> l(gM);
    const uint32_t now = millis();
    for (int b = 0; b < pnl::ButtonCount; ++b) {
        const uint16_t bit = uint16_t(1u << b);
        if ((gHeld & bit) && !(gLongDone & bit) && now - gDownAt[b] >= pnl::kLongPressMs) {
            gLong |= bit;
            gLongDone |= bit;
        }
    }
    in = board::PanelInput{};
    in.held = gHeld;
    in.pressed = gPressed;
    in.longPressed = gLong;
    for (int k = 0; k < pnl::kKnobCount; ++k) in.steps[k] = gSteps[k], gSteps[k] = 0;
    gPressed = gLong = 0;
}

uint8_t leds() { return gLeds; }
void setLeds(uint8_t mask) { gLeds = mask; }

}  // namespace sim
