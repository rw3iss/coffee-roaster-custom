#include "Plant.h"
#include <algorithm>
#include <cmath>
#include "Sim.h"

using namespace roaster;

namespace sim {

namespace {
// Heat model constants (SI). Tuned so a 250 g batch at 80 % heat and 20 % fan reaches first crack in about
// 9-10 minutes after a 200 C charge, and an empty drum preheats to 200 C in about 7 minutes.
constexpr float kElementJPerK = 350;    // heater element + reflector
constexpr float kElementToDrum = 6.0f;  // W/K (+2 with the convection fan)
constexpr float kDrumJPerK = 1500;      // drum, chamber and the air in it
constexpr float kBodyLoss = 2.8f;       // W/K drum to room through the body
constexpr float kFanLoss = 3.5f;        // W/K at 100 % exhaust fan
constexpr float kConvLoss = 0.8f;       // W/K at 100 % convection fan
constexpr float kDrumToBeans = 3.6f;    // W/K for 250 g, drum turning
constexpr float kLatent = 2.26e6f;      // J/kg water
constexpr float kEvapRate = 0.0010f;    // 1/s at 100 C bean temperature
constexpr float kEvapScale = 30;        // C per e-fold
constexpr float kExoWPerKg = 60;        // near first crack
constexpr float kMoisture = 0.11f;      // green coffee
constexpr float kStep = 0.02f;          // s

// Probe lags (s) and offsets.
constexpr float kTau[kProbeCount] = {4.0f, 2.5f, 1.5f};  // bean 1, bean 2, env
constexpr float kBean2Offset = 1.0f;
}  // namespace

Plant& Plant::get() {
    static Plant p;
    return p;
}

void Plant::reset() {
    std::lock_guard<std::mutex> l(m_);
    const float room = p_.roomC;
    s_ = PlantState{};
    s_.elementC = s_.drumC = s_.beanC = s_.trayC = room;
    s_.boardC = room + 5;
    for (float& x : s_.probe) x = room;
    for (float& x : lag_) x = room;
    moistureG_ = dryG_ = 0;
    history_.clear();
    started_ = false;
}

float Plant::noise(float sigma) {
    // Sum of uniforms: close enough to a normal distribution for probe noise.
    float sum = 0;
    for (int i = 0; i < 4; ++i) {
        rng_ = rng_ * 1664525u + 1013904223u;
        sum += float(rng_ >> 8) / float(1u << 24) - 0.5f;
    }
    return sum * sigma * 1.7f;
}

void Plant::setOutputs(const Outputs& o) {
    std::lock_guard<std::mutex> l(m_);
    s_.out = o;
}

void Plant::advanceTo(uint32_t ms) {
    std::lock_guard<std::mutex> l(m_);
    if (!started_) {
        started_ = true;
        s_.ms = ms;
        lastSampleMs_ = rorAtMs_ = ms;
        rorPrevBean_ = s_.beanC;
        return;
    }
    const int32_t span = int32_t(ms - s_.ms);
    if (span <= 0) return;
    float left = std::min(float(span) / 1000.0f, 5.0f);  // a long stall: no more than 5 s at once
    while (left > 0) {
        const float dt = std::min(kStep, left);
        step(dt);
        left -= dt;
    }
    s_.ms = ms;

    if (ms - rorAtMs_ >= 5000) {  // true rate of rise over 5 s
        s_.rorCPerMin = (s_.beanC - rorPrevBean_) * 60000.0f / float(ms - rorAtMs_);
        rorPrevBean_ = s_.beanC;
        rorAtMs_ = ms;
    }
    while (ms - lastSampleMs_ >= 1000) {
        lastSampleMs_ += 1000;
        history_.push_back({float(lastSampleMs_) / 1000.0f, s_.beansInDrum > 1 ? s_.beanC : NAN, s_.drumC, s_.probe[kBean1],
                            s_.probe[kEnv], s_.out.heatPct, float(s_.out.exhaustFan)});
        if (history_.size() > 900) history_.pop_front();
    }
}

void Plant::step(float dt) {
    const Outputs& o = s_.out;
    const float room = p_.roomC;
    const float conv = o.convectionFan / 100.0f;

    // Heater: the master relay feeds both elements (LITE); a shorted SSR heats whenever the relay is on.
    const float v2 = (p_.mainsV / 120.0f) * (p_.mainsV / 120.0f);
    const bool on1 = !p_.heaterDead && o.master && (o.heat1 || p_.heaterStuckOn);
    const bool on2 = !p_.heaterDead && o.master && o.heat2;
    s_.powerW = (on1 ? p_.heat1W * v2 : 0) + (on2 ? p_.heat2W * v2 : 0);
    s_.amps = s_.powerW / std::max(p_.mainsV, 1.0f);

    const float qElement = (kElementToDrum + 2 * conv) * (s_.elementC - s_.drumC);
    s_.elementC += (s_.powerW - qElement) / kElementJPerK * dt;

    // Beans in the drum.
    const float massKg = (dryG_ + moistureG_) / 1000.0f;
    float qBeans = 0;
    if (massKg > 0.001f) {
        const float drum = o.drum > 0 ? 0.6f + 0.4f * o.drum / 100.0f : 0.35f;  // a still drum barely mixes
        const float k = kDrumToBeans * std::pow(massKg / 0.25f, 0.7f) * drum * (1 + 0.4f * conv);
        qBeans = k * (s_.drumC - s_.beanC);
        const float dryKg = dryG_ / 1000.0f, waterKg = moistureG_ / 1000.0f;
        const float cp = (1300 + 3.5f * (s_.beanC - 25)) * dryKg + 4180 * waterKg;
        float evap = s_.beanC > 50 ? waterKg * kEvapRate * std::exp((s_.beanC - 100) / kEvapScale) : 0;  // kg/s
        evap = std::min(evap, waterKg / dt);
        const float exo = dryKg * kExoWPerKg / (1 + std::exp(-(s_.beanC - 200) / 5));
        s_.beanC += (qBeans - evap * kLatent + exo) / cp * dt;
        moistureG_ -= evap * 1000 * dt;
        s_.moisturePct = 100 * moistureG_ / std::max(1e-3f, dryG_ + moistureG_);
        s_.maxBeanC = std::max(s_.maxBeanC, s_.beanC);

        // First / second crack, against the time since charge.
        if (s_.chargeMs >= 0 && s_.firstCrackMs < 0 && s_.beanC >= 196) {
            s_.firstCrackMs = int32_t(s_.ms);
            log("plant: first crack (bean %.0f C, %d:%02d after charge)", double(s_.beanC), int(s_.ms - s_.chargeMs) / 60000,
                int(s_.ms - s_.chargeMs) / 1000 % 60);
        }
        if (s_.firstCrackMs >= 0 && s_.secondCrackMs < 0 && s_.beanC >= 224) {
            s_.secondCrackMs = int32_t(s_.ms);
            log("plant: second crack (bean %.0f C)", double(s_.beanC));
        }

        // Eject door open: the turning drum pushes the beans into the cooling tray in about 4 s.
        if (o.eject) {
            const float moved = std::min(s_.beansInDrum, std::max(p_.batchG, 50.0f) * dt / 4.0f * (o.drum > 0 ? 1.0f : 0.3f));
            const float share = s_.beansInDrum > 0 ? moved / s_.beansInDrum : 1;
            s_.trayC = s_.beansInTray + moved > 0 ? (s_.trayC * s_.beansInTray + s_.beanC * moved) / (s_.beansInTray + moved) : room;
            s_.beansInTray += moved;
            s_.beansInDrum -= moved;
            dryG_ -= dryG_ * share;
            moistureG_ -= moistureG_ * share;
            if (s_.beansInDrum < 0.5f) {
                s_.beansInDrum = dryG_ = moistureG_ = 0;
                log("plant: beans in the cooling tray (%.0f C, %s)", double(s_.trayC), roastLevel(s_.maxBeanC));
            }
        }
    } else {
        s_.beanC += (room + 0.93f * (s_.drumC - room) - s_.beanC) * dt / 20;  // no beans: "bean" = the air at the probe
    }

    const float loss = (kBodyLoss + kFanLoss * o.exhaustFan / 100.0f + kConvLoss * conv) * (s_.drumC - room);
    s_.drumC += (qElement - qBeans - loss) / kDrumJPerK * dt;

    // Cooling tray: the fan pulls room air through the beans; the stirrer helps.
    if (s_.beansInTray > 0) {
        const float cp = 1500 * s_.beansInTray / 1000.0f;
        const float k = 0.8f + 5.0f * o.coolFan / 100.0f * (o.coolMotor > 0 ? 1.3f : 1.0f);
        s_.trayC += -k * (s_.trayC - room) / cp * dt;
    } else {
        s_.trayC = room;
    }

    // Probes: bean probes sit in the bean pile (they read a little of the hot drum air), the env probe in the air.
    const float inDrum = std::clamp(s_.beansInDrum / std::max(1.0f, p_.batchG * 0.3f), 0.0f, 1.0f);
    const float beanSees = inDrum * (s_.beanC + 0.12f * (s_.drumC - s_.beanC)) + (1 - inDrum) * (room + 0.93f * (s_.drumC - room));
    const float target[kProbeCount] = {beanSees, beanSees + kBean2Offset, s_.drumC + 0.04f * (s_.elementC - s_.drumC)};
    for (int i = 0; i < kProbeCount; ++i) {
        lag_[i] += (target[i] - lag_[i]) * dt / kTau[i];
        s_.probe[i] = lag_[i];
    }
    s_.boardC += (room + 5 + 0.03f * (s_.drumC - room) - s_.boardC) * dt / 120;
}

void Plant::read(Readings& r, uint32_t) {
    std::lock_guard<std::mutex> l(m_);
    const float sigma = p_.noisyProbes ? 2.5f : 0.08f;
    for (int i = 0; i < kProbeCount; ++i) {
        float v = s_.probe[i] + noise(sigma);
        if (p_.noisyProbes && (rng_ >> 28) == 0) v += 40;  // an occasional spike
        const float lsb = i == kBean2 ? 0.0625f : 0.125f;  // MCP9600 / ADS1118 resolution
        r.probe[i] = std::round(v / lsb) * lsb;
        r.probeOk[i] = !p_.openProbe[i] && (i != kBean2 || p_.bean2Fitted);
    }
    r.boardTemp = std::round(s_.boardC * 32) / 32;
    r.heaterAmps = std::max(0.0f, s_.amps + noise(0.05f));
}

void Plant::loadBeans() {
    std::lock_guard<std::mutex> l(m_);
    if (s_.beansInDrum > 0) return;
    s_.beansInDrum = p_.batchG;
    dryG_ = p_.batchG * (1 - kMoisture);
    moistureG_ = p_.batchG * kMoisture;
    s_.beanC = p_.roomC;
    s_.maxBeanC = s_.beanC;
    s_.chargeMs = int32_t(s_.ms);
    s_.firstCrackMs = s_.secondCrackMs = -1;
    rorPrevBean_ = s_.beanC;
    log("plant: %.0f g of green beans into the drum (drum %.0f C)", double(p_.batchG), double(s_.drumC));
}

void Plant::emptyTray() {
    std::lock_guard<std::mutex> l(m_);
    if (s_.beansInTray > 0) log("plant: cooling tray emptied (%.0f g at %.0f C)", double(s_.beansInTray), double(s_.trayC));
    s_.beansInTray = 0;
}

void Plant::beansButton() {
    bool load;
    {
        std::lock_guard<std::mutex> l(m_);
        load = s_.beansInDrum <= 0 && s_.beansInTray <= 0;
    }
    if (load) loadBeans();
    else emptyTray();
}

void Plant::onPhase(Phase from, Phase to) {
    if (to == Phase::Roasting && (from == Phase::Ready || from == Phase::Preheat) && params().autoCharge) {
        emptyTray();
        loadBeans();
    }
}

PlantParams Plant::params() {
    std::lock_guard<std::mutex> l(m_);
    return p_;
}
void Plant::setParams(const PlantParams& p) {
    std::lock_guard<std::mutex> l(m_);
    p_ = p;
}
PlantState Plant::state() {
    std::lock_guard<std::mutex> l(m_);
    return s_;
}
std::deque<PlantSample> Plant::history() {
    std::lock_guard<std::mutex> l(m_);
    return history_;
}

const char* Plant::roastLevel(float maxBeanC) {
    if (maxBeanC < 150) return "green";
    if (maxBeanC < 196) return "under-developed";
    if (maxBeanC < 205) return "light";
    if (maxBeanC < 215) return "city";
    if (maxBeanC < 222) return "full city";
    if (maxBeanC < 230) return "vienna";
    return "french";
}

}  // namespace sim
