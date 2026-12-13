#include "Board.h"
#include <SPI.h>
#include <Wire.h>
#include <cmath>

namespace board {

using namespace roaster;

namespace {
constexpr uint32_t kFanPwmHz = 20000, kLightPwmHz = 1000, kBuzzerHz = 4000;
constexpr uint8_t kPwmBits = 8;

volatile int32_t gEncoderCount = 0;
void IRAM_ATTR onEncoder() {
    const bool a = digitalRead(kPins.encA), b = digitalRead(kPins.encB);
    gEncoderCount += (a == b) ? -1 : 1;
}

void outPin(int pin) {
    if (pin < 0) return;
    pinMode(pin, OUTPUT);
    digitalWrite(pin, LOW);
}
void pwmPin(int pin, uint32_t hz) {
    if (pin >= 0) ledcAttach(pin, hz, kPwmBits);
}
void setPin(int pin, bool on) {
    if (pin >= 0) digitalWrite(pin, on ? HIGH : LOW);
}
void setPwm(int pin, uint8_t pct) {
    if (pin >= 0) ledcWrite(pin, uint32_t(pct) * ((1u << kPwmBits) - 1) / 100);
}
}  // namespace

void Board::begin() {
    // Every output off first (the gates also have pull-downs, so they are off during reset too).
    for (int p : {kPins.heat1, kPins.heat2, kPins.master, kPins.drum, kPins.coolMotor, kPins.eject, kPins.watchdog}) outPin(p);
    for (int p : {kPins.exhaustFan, kPins.coolFan, kPins.convectionFan, kPins.drumPwm, kPins.coolMotorPwm}) pwmPin(p, kFanPwmHz);
    pwmPin(kPins.light, kLightPwmHz);
    if (kPins.buzzerActive) outPin(kPins.buzzer);
    else pwmPin(kPins.buzzer, kBuzzerHz);
    caps_.speaker = speaker_.begin(kPins.i2sBclk, kPins.i2sLrclk, kPins.i2sDout);

    caps_.heat2 = kPins.heat2 >= 0;
    caps_.master = kPins.master >= 0;
    caps_.convection = kPins.convectionFan >= 0;
    caps_.drumSpeed = kPins.drumPwm >= 0;
    caps_.coolMotorSpeed = kPins.coolMotorPwm >= 0;
    caps_.watchdog = kPins.watchdog >= 0;

    Wire.begin(kPins.sda, kPins.scl, 400000);
    caps_.panel = iox_.begin(panel::kAddr, 0x7F);  // LEDs off (active low), spare relay off
    caps_.touch = touch_.begin();

    // Thermocouples
    float hot[2], cold;
    bool ok[2];
#if defined(ROASTER_BOARD_LITE)
    SPI.begin(kPins.tcSck, kPins.tcMiso, kPins.tcMosi);
    ads_.begin(kPins.tcCs[kBean1]);
    ads_.read(hot, ok, cold);
    caps_.probe[kBean1] = caps_.probe[kEnv] = true;  // the ADS1118 always reads; an open probe shows as "no reading"
#else
    for (int ch : {int(kBean1), int(kEnv)}) {
        max_[ch].begin(kPins.tcSck, kPins.tcMiso, kPins.tcCs[ch]);
        caps_.probe[ch] = true;
    }
    (void)hot;
    (void)ok;
    (void)cold;
#endif
    caps_.probe[kBean2] = mcp_.begin();  // second bean probe: an MCP9600 board on I2C, if fitted

    if (kPins.encA >= 0) {
        pinMode(kPins.encA, INPUT_PULLUP);
        pinMode(kPins.encB, INPUT_PULLUP);
        attachInterrupt(digitalPinToInterrupt(kPins.encA), onEncoder, CHANGE);
    }
    startCurrentSampler();
}

void Board::read(Readings& r, const Settings& s) {
    r = Readings{};
    ampsPerVolt_ = s.ctAmpsPerVolt;
#if defined(ROASTER_BOARD_LITE)
    float hot[2], cold = 0;
    bool ok[2];
    ads_.read(hot, ok, cold);
    r.probe[kBean1] = hot[0];
    r.probeOk[kBean1] = ok[0];
    r.probe[kEnv] = hot[1];
    r.probeOk[kEnv] = ok[1];
    r.boardTemp = cold;
#else
    for (int ch : {int(kBean1), int(kEnv)}) {
        float cold = 0;
        r.probeOk[ch] = max_[ch].read(r.probe[ch], cold);
        if (r.probeOk[ch]) r.boardTemp = cold;
    }
#endif
    if (mcp_.present()) r.probeOk[kBean2] = mcp_.read(r.probe[kBean2]);
    r.heaterAmps = amps_;
    r.ampsOk = s.currentSensor;
}

void Board::apply(const Outputs& o) {
    setPin(kPins.heat1, o.heat1);
    setPin(kPins.heat2, o.heat2);
    setPin(kPins.master, o.master);
    setPin(kPins.drum, o.drum > 0);  // also enables the heater interlock when a DC drum motor is used
    setPin(kPins.coolMotor, o.coolMotor > 0);
    setPwm(kPins.drumPwm, o.drum);
    setPwm(kPins.coolMotorPwm, o.coolMotor);
    setPin(kPins.eject, o.eject);
    setPwm(kPins.exhaustFan, o.exhaustFan);
    setPwm(kPins.coolFan, o.coolFan);
    setPwm(kPins.convectionFan, o.convectionFan);
    setPwm(kPins.light, o.light);
    if (o.buzzer != lastBuzzer_) {
        lastBuzzer_ = o.buzzer;
        speaker_.set(o.buzzer);
        if (kPins.buzzerActive) setPin(kPins.buzzer, o.buzzer);
        else if (kPins.buzzer >= 0) ledcWriteTone(kPins.buzzer, o.buzzer ? kBuzzerHz : 0);
    }
    if (o.aux != aux_) {
        aux_ = o.aux;
        iox_.writeOutputs(uint8_t((~ledMask_ & 0x7F) | (aux_ ? 0x80 : 0)));
    }
}

void Board::feedWatchdog() {
    if (kPins.watchdog < 0) return;
    wdiLevel_ = !wdiLevel_;
    digitalWrite(kPins.watchdog, wdiLevel_);
}

bool Board::readButtons(uint8_t& held) {
    uint8_t in = 0xFF;
    if (!iox_.readInputs(in)) return false;
    held = uint8_t(~in);  // active low
    return true;
}

void Board::setLeds(uint8_t onMask) {
    if (onMask == ledMask_) return;
    ledMask_ = onMask;
    iox_.writeOutputs(uint8_t((~ledMask_ & 0x7F) | (aux_ ? 0x80 : 0)));
}

int Board::encoderSteps() {
    static int32_t last = 0;
    const int32_t now = gEncoderCount;
    const int32_t steps = (now - last) / 2;  // two edges per detent
    last += steps * 2;
    return int(steps);
}

bool Board::readTouch(uint16_t& x, uint16_t& y) { return caps_.touch && touch_.read(x, y); }

// Heater current: the CT's voltage (biased at mid-supply) sampled at 2 kHz for 200 ms, RMS of the AC part.
void Board::startCurrentSampler() {
    if (kPins.heaterCurrent < 0) return;
    analogReadResolution(12);
    analogSetPinAttenuation(kPins.heaterCurrent, ADC_11db);
    xTaskCreatePinnedToCore(currentTask, "ct", 3072, this, 1, nullptr, 0);
}

void Board::currentTask(void* p) {
    Board& b = *static_cast<Board*>(p);
    constexpr int kSamples = 400;
    static uint16_t mv[kSamples];
    for (;;) {
        uint32_t next = micros();
        double sum = 0;
        for (int i = 0; i < kSamples; ++i) {
            while (int32_t(micros() - next) < 0) {}
            next += 500;
            mv[i] = uint16_t(analogReadMilliVolts(kPins.heaterCurrent));
            sum += mv[i];
        }
        const double mean = sum / kSamples;
        double sq = 0;
        for (uint16_t v : mv) sq += (v - mean) * (v - mean);
        b.amps_ = float(std::sqrt(sq / kSamples) / 1000.0 * b.ampsPerVolt_);
        vTaskDelay(pdMS_TO_TICKS(50));
    }
}

}  // namespace board
