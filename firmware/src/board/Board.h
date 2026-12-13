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

class Board {
public:
    void begin();
    const Caps& caps() const { return caps_; }

    // Control task.
    void read(roaster::Readings& r, const roaster::Settings& s);
    void apply(const roaster::Outputs& o);
    void feedWatchdog();

    // UI task: front panel and touch.
    bool readButtons(uint8_t& pressedMask);  // bit per panel::Button, 1 = held
    void setLeds(uint8_t onMask);           // bit per panel::Led
    int encoderSteps();                     // detents since the last call (+ clockwise)
    bool readTouch(uint16_t& x, uint16_t& y);

private:
    void startCurrentSampler();
    static void currentTask(void* self);

    Caps caps_;
    Max31855 max_[roaster::kProbeCount];
    Ads1118 ads_;
    Mcp9600 mcp_;
    Tca9555 iox_;
    Ft6336 touch_;
    Speaker speaker_;
    uint8_t ledMask_ = 0;
    bool aux_ = false;
    bool wdiLevel_ = false;
    volatile float amps_ = 0;
    volatile float ampsPerVolt_ = 20;
    bool lastBuzzer_ = false;
};

}  // namespace board
