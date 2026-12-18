// The simulated roaster (a Hottop KN-8828 drum with the LITE board's outputs). A lumped heat model:
//   heater element -> drum + air (ET) -> beans (BT), losses to the room through the body and the exhaust fan,
//   bean moisture boils off (drying), a small exothermic push near first crack, beans drop into the cooling tray.
// The probes see it through their own lag, offset and noise; faults (open probe, stuck or dead heater) are switches.
// Thread-safe: the control task steps it (Board::read / apply), the plant window reads and changes it.
#pragma once
#include <cstdint>
#include <deque>
#include <mutex>
#include "roaster/Types.h"

namespace sim {

struct PlantParams {
    float batchG = 250;              // green beans per charge
    float roomC = 22;
    float mainsV = 120;
    float heat1W = 1300, heat2W = 800;  // elements at 120 V (HEAT2 only with Settings::heaterCount 2)
    bool autoCharge = true;          // beans go in when the roast starts (Charge); else load them by hand (B)
    bool openProbe[roaster::kProbeCount] = {false, false, false};
    bool bean2Fitted = true;         // the MCP9600 second bean probe
    bool heaterStuckOn = false;      // SSR / triac shorted: the element heats whenever the master relay is on
    bool heaterDead = false;         // element or thermal cut-off open: no heat, no current
    bool noisyProbes = false;        // a loose thermocouple connection
};

struct PlantSample {
    float t, bean, drum, beanProbe, envProbe, heatPct, fanPct;
};

struct PlantState {
    uint32_t ms = 0;
    float elementC = 0, drumC = 0, beanC = 0, trayC = 0;
    float beansInDrum = 0, beansInTray = 0;  // grams
    float moisturePct = 0;                   // of the beans now in the drum
    float powerW = 0, amps = 0;
    float probe[roaster::kProbeCount] = {0, 0, 0};
    float boardC = 0;
    float rorCPerMin = 0;                    // true bean temperature rise
    int32_t chargeMs = -1, firstCrackMs = -1, secondCrackMs = -1;
    float maxBeanC = 0;
    roaster::Outputs out;
};

class Plant {
public:
    static Plant& get();
    void reset();  // room temperature everywhere, no beans

    void advanceTo(uint32_t ms);                  // integrates with the last outputs (zero-order hold)
    void setOutputs(const roaster::Outputs& o);
    void read(roaster::Readings& r, uint32_t ms);  // what the board's converters see now

    void loadBeans();   // a batch into the drum (Charge by hand)
    void emptyTray();
    void beansButton(); // B key: load when the drum and tray are empty, else empty the tray
    void onPhase(roaster::Phase from, roaster::Phase to);  // auto charge

    PlantParams params();
    void setParams(const PlantParams& p);
    PlantState state();
    std::deque<PlantSample> history();  // one sample per simulated second, the last 15 minutes
    static const char* roastLevel(float maxBeanC);

private:
    void step(float dt);
    float noise(float sigma);

    std::mutex m_;
    PlantParams p_;
    PlantState s_;
    float moistureG_ = 0, dryG_ = 0;   // beans in the drum
    float lag_[roaster::kProbeCount] = {0, 0, 0};
    float rorPrevBean_ = 0;
    uint32_t lastSampleMs_ = 0, rorAtMs_ = 0;
    uint32_t rng_ = 12345;
    bool started_ = false;
    std::deque<PlantSample> history_;
};

}  // namespace sim
