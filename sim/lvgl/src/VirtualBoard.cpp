// The virtual LITE board: board::Board (firmware/src/board/Board.h) without GPIO, SPI or I2C. The sensors read
// the simulated roaster (Plant), the outputs drive it, the front panel is the PC keyboard and the speaker is
// the firmware's own Speaker (board/Speaker.cpp) on the PC's sound output.
#include "board/Board.h"
#include "Plant.h"
#include "Sim.h"
#include "app/App.h"

namespace board {

using namespace roaster;

namespace {
Phase gLastPhase = Phase::Idle;
}

void Board::begin() {
    sim::Plant::get().reset();
    const sim::PlantParams p = sim::Plant::get().params();
    caps_.probe[kBean1] = caps_.probe[kEnv] = true;  // the ADS1118 always answers
    caps_.probe[kBean2] = p.bean2Fitted;             // the MCP9600, when fitted
    caps_.heat2 = kPins.heat2 >= 0;
    caps_.master = kPins.master >= 0;
    caps_.convection = kPins.convectionFan >= 0;
    caps_.drumSpeed = kPins.drumPwm >= 0;
    caps_.coolMotorSpeed = kPins.coolMotorPwm >= 0;
    caps_.watchdog = kPins.watchdog >= 0;
    caps_.panel = true;
    caps_.touch = true;  // the mouse
    caps_.speaker = speaker_.begin(kPins.i2sBclk, kPins.i2sLrclk, kPins.i2sDout);
}

void Board::read(Readings& r, const Settings& s) {
    r = Readings{};
    sim::Plant& plant = sim::Plant::get();
    plant.advanceTo(millis());
    plant.read(r, millis());
    r.ampsOk = s.currentSensor;
    if (!r.ampsOk) r.heaterAmps = 0;
}

void Board::apply(const Outputs& o) {
    sim::Plant::get().setOutputs(o);
    Snapshot s;
    App::instance().snapshot(s);  // the plant puts the beans in when the roast starts (auto charge)
    if (s.phase != gLastPhase) {
        sim::Plant::get().onPhase(gLastPhase, s.phase);
        gLastPhase = s.phase;
    }
}

void Board::feedWatchdog() {}

bool Board::readPanel(PanelInput& in) {
    sim::takePanel(in);
    return true;
}

void Board::setLeds(uint8_t onMask) { sim::setLeds(onMask); }

bool Board::readTouch(uint16_t&, uint16_t&) { return false; }  // the mouse goes straight to LVGL (Display.cpp)

}  // namespace board
