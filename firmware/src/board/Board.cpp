#include "Board.h"
#include <SPI.h>
#include "Bus.h"
#include <Wire.h>
#include <cmath>

namespace board {

using namespace roaster;

namespace {
constexpr uint32_t kFanPwmHz = 20000, kLightPwmHz = 1000, kBuzzerHz = 4000;
constexpr uint8_t kPwmBits = 8;

// Quadrature decoder: index = previous state << 2 | state, state = A << 1 | B. +1 = A leads (clockwise).
constexpr int8_t kQuad[16] = {0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0};

volatile int32_t gKnob1Edges = 0;
volatile uint8_t gKnob1State = 0;
void IRAM_ATTR onKnob1() {
    const uint8_t st = uint8_t((digitalRead(kPins.encA) << 1) | digitalRead(kPins.encB));
    gKnob1Edges += kQuad[(gKnob1State << 2) | st];
    gKnob1State = st;
}

TaskHandle_t gPanelTask = nullptr;
void IRAM_ATTR onPanelInt() {
    BaseType_t woken = pdFALSE;
    if (gPanelTask) vTaskNotifyGiveFromISR(gPanelTask, &woken);
    if (woken) portYIELD_FROM_ISR();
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
#if !defined(ROASTER_WOKWI)  // Wokwi simulates no I2S on the ESP32-S3
    caps_.speaker = speaker_.begin(kPins.i2sBclk, kPins.i2sLrclk, kPins.i2sDout);
#endif
    if (kPins.encSw >= 0) pinMode(kPins.encSw, INPUT_PULLUP);  // IO0: strap read at reset is over by now

    caps_.heat2 = kPins.heat2 >= 0;
    caps_.master = kPins.master >= 0;
    caps_.convection = kPins.convectionFan >= 0;
    caps_.drumSpeed = kPins.drumPwm >= 0;
    caps_.coolMotorSpeed = kPins.coolMotorPwm >= 0;
    caps_.watchdog = kPins.watchdog >= 0;

    Wire.begin(kPins.sda, kPins.scl, 400000);
    caps_.panel = iox_.begin(panel::kAddr, panel::kLayout.inputs, uint16_t(~(1u << panel::kLayout.aux)));  // LEDs off, relay off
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

    startPanel();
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
    if (o.buzzer != lastBuzzer_) {  // boards with a speaker play the sound events instead (App + SoundSink)
        lastBuzzer_ = o.buzzer;
        if (kPins.buzzerActive) setPin(kPins.buzzer, o.buzzer);
        else if (kPins.buzzer >= 0) ledcWriteTone(kPins.buzzer, o.buzzer ? kBuzzerHz : 0);
    }
    if (o.aux != aux_) {
        aux_ = o.aux;
        writePanelOutputs();
    }
}

void Board::feedWatchdog() {
    if (kPins.watchdog < 0) return;
    wdiLevel_ = !wdiLevel_;
    digitalWrite(kPins.watchdog, wdiLevel_);
}

// ---------------------------------------------------------------- front panel
void Board::startPanel() {
    panelInput_ = caps_.panel || kPins.encA >= 0;
    if (kPins.encA >= 0) {
        pinMode(kPins.encA, INPUT_PULLUP);
        pinMode(kPins.encB, INPUT_PULLUP);
        gKnob1State = uint8_t((digitalRead(kPins.encA) << 1) | digitalRead(kPins.encB));
        attachInterrupt(digitalPinToInterrupt(kPins.encA), onKnob1, CHANGE);
        attachInterrupt(digitalPinToInterrupt(kPins.encB), onKnob1, CHANGE);
    }
    if (!panelInput_) return;
    xTaskCreatePinnedToCore(panelTask, "panel", 3072, this, 3, &gPanelTask, 0);
    if (caps_.panel && kPins.ioxInt >= 0) {
        pinMode(kPins.ioxInt, INPUT_PULLUP);
        attachInterrupt(digitalPinToInterrupt(kPins.ioxInt), onPanelInt, FALLING);
    }
}

void Board::panelTask(void* p) {
    Board& b = *static_cast<Board*>(p);
    for (;;) {
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(5));  // expander INT, or the 5 ms poll
        b.scanPanel();
    }
}

void Board::scanPanel() {
    using namespace panel;
    uint16_t lines = 0xFFFF;
    if (caps_.panel) iox_.readInputs(lines);
    const uint16_t low = uint16_t(~lines);  // active low
    uint16_t raw = 0;
    for (int k = 0; k < ButtonCount; ++k)
        if (kLayout.button[k] >= 0 && (low & (1u << kLayout.button[k]))) raw |= 1u << k;
    if (kPins.encSw >= 0 && digitalRead(kPins.encSw) == LOW) raw |= 1u << Knob1;

    // Debounce: a key changes after two equal scans.
    const uint16_t same = uint16_t(~(raw ^ lastRaw_));
    lastRaw_ = raw;
    const uint16_t held = uint16_t((heldNow_ & ~same) | (raw & same));
    const uint16_t down = uint16_t(held & ~heldNow_);
    const uint32_t now = millis();
    uint16_t longNow = 0;
    for (int k = 0; k < ButtonCount; ++k) {
        const uint16_t bit = 1u << k;
        if (down & bit) downAt_[k] = now;
        if (!(held & bit)) longDone_ &= ~bit;
        else if (!(longDone_ & bit) && now - downAt_[k] >= kLongPressMs) {
            longDone_ |= bit;
            longNow |= bit;
        }
    }
    heldNow_ = held;

    int32_t edges[kKnobCount] = {0, 0, 0, 0};
    for (int i = 0; i < kKnobCount; ++i) {
        const Knob& kn = kLayout.knob[i];
        if (kn.a < 0 || !caps_.panel) continue;
        const uint8_t st = uint8_t(((lines >> kn.a) & 1) << 1 | ((lines >> kn.b) & 1));
        edges[i] = kQuad[(quad_[i] << 2) | st];
        quad_[i] = st;
    }
    portENTER_CRITICAL(&panelMux_);
    pressedAcc_ |= down;
    longAcc_ |= longNow;
    for (int i = 0; i < kKnobCount; ++i) knobAcc_[i] += edges[i];
    portEXIT_CRITICAL(&panelMux_);
}

bool Board::readPanel(PanelInput& in) {
    using namespace panel;
    in = PanelInput{};
    if (!panelInput_) return false;
    const int32_t k1 = gKnob1Edges;
    portENTER_CRITICAL(&panelMux_);
    in.held = heldNow_;
    in.pressed = pressedAcc_;
    in.longPressed = longAcc_;
    pressedAcc_ = longAcc_ = 0;
    static int32_t k1Used = 0;
    knobAcc_[0] += k1 - k1Used;
    k1Used = k1;
    for (int i = 0; i < kKnobCount; ++i) {
        in.steps[i] = int(knobAcc_[i] / kEdgesPerDetent);
        knobAcc_[i] -= in.steps[i] * kEdgesPerDetent;
    }
    portEXIT_CRITICAL(&panelMux_);
    return true;
}

void Board::setLeds(uint8_t onMask) {
    if (onMask == ledMask_) return;
    ledMask_ = onMask;
    writePanelOutputs();
}

// LEDs (line low = on) and the spare relay (high = on). Both tasks call this; the lock keeps the pair consistent.
void Board::writePanelOutputs() {
    using namespace panel;
    BusLock lock(i2cMutex());
    uint16_t out = 0xFFFF;
    for (int i = 0; i < LedCount; ++i)
        if (kLayout.led[i] >= 0 && (ledMask_ & (1u << i))) out &= uint16_t(~(1u << kLayout.led[i]));
    if (kLayout.aux >= 0 && !aux_) out &= uint16_t(~(1u << kLayout.aux));
    iox_.writeOutputs(out);
}

bool Board::readTouch(uint16_t& x, uint16_t& y) { return caps_.touch && touch_.read(x, y); }

// Heater current: the CT's voltage (biased at mid-supply) sampled at 2 kHz for 200 ms, RMS of the AC part.
void Board::startCurrentSampler() {
    if (kPins.heaterCurrent < 0) return;
    analogReadResolution(12);
    analogRead(kPins.heaterCurrent);  // configures the pin as an ADC channel (attenuation needs that first)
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
