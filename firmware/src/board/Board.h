// The controller board: reads the sensors and drives the outputs. One class for both boards; Pins.h holds the
// differences and caps() tells the rest of the firmware (and the apps) what this board has.
#pragma once
#include "Drivers.h"
#include "Pins.h"
#include "Speaker.h"
#include "roaster/Settings.h"
#include "roaster/Types.h"

namespace board {

struct Caps {
    bool probe[roaster::kProbeCount] = {false, false, false};  // channel fitted and answering at start
    bool heat2 = false, master = false;
    bool drumSpeed = false, coolMotorSpeed = false;  // DC motor PWM channels (LITE); otherwise relays, on / off
    bool convection = false;                         // LITE: own channel; Rev A: expansion header + MOSFET module
    bool panel = false, touch = false, watchdog = false, speaker = false;
};

// Front-panel input since the last Board::readPanel (bits per panel::Button).
struct PanelInput {
    uint16_t held = 0;
    uint16_t pressed = 0;      // went down (debounced)
    uint16_t longPressed = 0;  // held panel::kLongPressMs (once per press)
    int steps[panel::kKnobCount] = {0, 0, 0, 0};  // detents, + clockwise
};

class Board {
public:
    void begin();
    const Caps& caps() const { return caps_; }

    // Control task.
    void read(roaster::Readings& r, const roaster::Settings& s);
    void apply(const roaster::Outputs& o);
    void feedWatchdog();

    // UI task: front panel and touch. The panel task scans the keys and knobs (INT + every 5 ms).
    bool readPanel(PanelInput& in);  // false: no front panel
    void setLeds(uint8_t onMask);    // bit per panel::Led
    bool readTouch(uint16_t& x, uint16_t& y);
    Speaker& speaker() { return speaker_; }

private:
    void startCurrentSampler();
    static void currentTask(void* self);
    void startPanel();
    static void panelTask(void* self);
    void scanPanel();
    void writePanelOutputs();

    Caps caps_;
    Max31855 max_[roaster::kProbeCount];
    Ads1118 ads_;
    Mcp9600 mcp_;
    Tca9555 iox_;
    Ft6336 touch_;
    Speaker speaker_;
    uint8_t ledMask_ = 0;
    bool aux_ = false;
    // Panel scan state (panel task) and what readPanel hands out (under panelMux_)
    portMUX_TYPE panelMux_ = portMUX_INITIALIZER_UNLOCKED;
    uint16_t heldNow_ = 0, lastRaw_ = 0, pressedAcc_ = 0, longAcc_ = 0, longDone_ = 0;
    uint32_t downAt_[panel::ButtonCount] = {};
    uint8_t quad_[panel::kKnobCount] = {};
    int32_t knobAcc_[panel::kKnobCount] = {};
    bool panelInput_ = false;
    bool wdiLevel_ = false;
    volatile float amps_ = 0;
    volatile float ampsPerVolt_ = 20;
    bool lastBuzzer_ = false;
};

}  // namespace board
