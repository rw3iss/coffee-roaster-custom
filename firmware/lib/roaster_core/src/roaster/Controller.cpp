#include "Controller.h"
#include <algorithm>
#include <cmath>

namespace roaster {

namespace {
constexpr float kPreheatBand = 2.0f;     // C below the charge temperature that counts as "there"
constexpr float kDrumCoolSec = 30.0f;    // s the drum keeps turning after the drop
constexpr float kHotMachine = 80.0f;     // C: the exhaust fan keeps running above this when idle
constexpr uint8_t kMinDrumWithHeat = 60;  // % drum speed at least while the heater runs
constexpr Millis kBeepOn = 150, kBeepGap = 150, kAlarmPeriod = 1000;

uint8_t pct(float v) { return uint8_t(std::lround(std::clamp(v, 0.0f, 100.0f))); }
int16_t tenths(float c) { return int16_t(std::lround(std::clamp(c, -300.0f, 3000.0f) * 10)); }
}  // namespace

Controller::Controller() { setProfile(Profile::defaults()); }

void Controller::setProfile(const Profile& p) { profile_ = p; }

void Controller::setSettings(const Settings& s) {
    settings_ = s;
    pid_.setGains(s.pid);
}

// BT from the bean probe(s) per Settings::beanMode, ET from the environment probe, calibration offsets added.
void Controller::deriveTemps() {
    for (int i = 0; i < kProbeCount; ++i)
        if (in_.probeOk[i]) in_.probe[i] += settings_.offset[i];
    const bool two = settings_.beanProbes == 2;
    const bool b1 = in_.probeOk[kBean1], b2 = two && in_.probeOk[kBean2];
    const BeanMode mode = two ? settings_.beanMode : BeanMode::Bean1;
    in_.btOk = b1 || b2;
    if (b1 && b2 && mode == BeanMode::Average) in_.bt = (in_.probe[kBean1] + in_.probe[kBean2]) / 2;
    else if (mode == BeanMode::Bean2) in_.bt = b2 ? in_.probe[kBean2] : b1 ? in_.probe[kBean1] : 0;
    else in_.bt = b1 ? in_.probe[kBean1] : b2 ? in_.probe[kBean2] : 0;
    beanSplit_ = b1 && b2 && std::fabs(in_.probe[kBean1] - in_.probe[kBean2]) > settings_.beanMismatch;
    // Two probes fitted, one reads: say so once (both lost is the SensorBt fault).
    const bool fallback = two && (b1 != b2);
    if (fallback && !beanFallback_) notice_ = b1 ? "Bean probe 2 lost: BT from bean 1" : "Bean probe 1 lost: BT from bean 2";
    beanFallback_ = fallback;
    in_.etOk = in_.probeOk[kEnv];
    in_.et = in_.etOk ? in_.probe[kEnv] : 0;
}

float Controller::controlTemp() const { return profile_.controlProbe == Probe::Bt ? in_.bt : in_.et; }

void Controller::beep(int count, bool alarm) {
    if (alarm) alarm_ = true;
    beepsLeft_ = std::max(beepsLeft_, count);
    beepAt_ = now_;
}

void Controller::enter(Phase p, Millis now, const char* notice) {
    phase_ = p;
    phaseStart_ = now;
    holdSec_ = 0;
    if (notice) notice_ = notice;
    if (p == Phase::Preheat || p == Phase::Roasting || p == Phase::Manual) pid_.reset();
}

void Controller::fault(Fault f, Millis now) {
    fault_ = f;
    enter(Phase::Fault, now, faultName(f));
    beep(0, true);
}

bool Controller::handle(const Command& c, std::string& why) {
    const Millis now = now_;
    auto refuse = [&](const char* r) {
        why = r;
        return false;
    };
    switch (c.type) {
    case CommandType::Preheat:
        if (phase_ == Phase::Fault) return refuse("clear the fault first");
        if (phase_ != Phase::Idle && phase_ != Phase::Done && phase_ != Phase::Manual) return refuse("a roast is running");
        log_.clear();
        log_.profileId = profile_.id;
        log_.profileName = profile_.name;
        spOffset_ = 0;
        dropAsked_ = false;
        chargeAt_ = 0;
        ror_.reset();
        safety_.reset();
        enter(Phase::Preheat, now, "Preheating");
        return true;
    case CommandType::Charge:
        if (phase_ != Phase::Preheat && phase_ != Phase::Ready) return refuse("preheat first");
        chargeAt_ = now;
        log_.marks[size_t(Mark::Charge)] = 0;
        log_.chargeAt = log_.samples.empty() ? 0 : float(now - logStart_) / 1000.0f;
        enter(Phase::Roasting, now, "Roasting");
        return true;
    case CommandType::Drop:
        if (phase_ != Phase::Roasting && phase_ != Phase::Ready && phase_ != Phase::Manual) return refuse("nothing to drop");
        if (phase_ == Phase::Roasting) log_.marks[size_t(Mark::Drop)] = float(now - chargeAt_) / 1000.0f;
        enter(Phase::Dropping, now, "Dropping");
        return true;
    case CommandType::Cool:
        if (phase_ == Phase::Fault) return refuse("clear the fault first");
        enter(Phase::Cooling, now, "Cooling");
        return true;
    case CommandType::Stop:
        if (phase_ == Phase::Fault) return refuse("clear the fault first");
        enter(Phase::Idle, now, "Stopped");
        alarm_ = false;
        beepsLeft_ = 0;
        return true;
    case CommandType::Reset:
        if (phase_ != Phase::Fault) return refuse("no fault");
        {
            Safety probe;
            Safety::Input x;
            x.in = in_;
            x.controlProbe = profile_.controlProbe;
            const Fault still = probe.check(x, settings_, 0.1f);
            if (still != Fault::None) {
                why = std::string("still: ") + faultName(still);
                return false;
            }
        }
        fault_ = Fault::None;
        alarm_ = false;
        safety_.reset();
        enter(Phase::Idle, now, "Fault cleared");
        return true;
    case CommandType::MarkEvent:
        if (phase_ != Phase::Roasting) return refuse("not roasting");
        log_.marks[size_t(c.mark)] = float(now - chargeAt_) / 1000.0f;
        return true;
    case CommandType::Manual:
        if (c.value != 0) {
            if (phase_ == Phase::Fault) return refuse("clear the fault first");
            manual_ = ManualOut{};
            manual_.drum = out_.drum;
            manual_.convection = out_.convectionFan;
            manual_.fan = out_.exhaustFan;
            enter(Phase::Manual, now, "Manual control");
        } else if (phase_ == Phase::Manual) {
            enter(Phase::Idle, now, "Manual off");
        }
        return true;
    case CommandType::AdjustSetpoint:
        if (phase_ != Phase::Roasting && phase_ != Phase::Preheat && phase_ != Phase::Ready) return refuse("no setpoint now");
        spOffset_ = std::clamp(spOffset_ + c.value, -40.0f, 40.0f);
        return true;
    case CommandType::Silence:
        alarm_ = false;
        beepsLeft_ = 0;
        return true;
    case CommandType::SetAux:
        aux_ = c.value != 0;
        return true;
    case CommandType::SetLight:
        light_ = c.value < 0 ? -1 : std::clamp(c.value, 0.0f, 100.0f);  // < 0: automatic
        return true;
    default:
        break;
    }
    // The rest are manual outputs.
    if (phase_ != Phase::Manual) return refuse("switch to manual first");
    const float pct = std::clamp(c.value, 0.0f, 100.0f);
    switch (c.type) {
    case CommandType::SetHeat: manual_.heat = std::min(pct, settings_.maxHeatPct); break;
    case CommandType::SetFan: manual_.fan = pct; break;
    case CommandType::SetCoolFan: manual_.coolFan = pct; break;
    case CommandType::SetConvection: manual_.convection = pct; break;
    case CommandType::SetDrum: manual_.drum = pct; break;
    case CommandType::SetCoolMotor: manual_.coolMotor = pct; break;
    case CommandType::SetEject: manual_.eject = c.value != 0; break;
    default: return refuse("unknown command");
    }
    return true;
}

float Controller::heatToward(float setpoint, float measured, float dt) {
    setpoint_ = setpoint;
    return pid_.update(setpoint, measured, dt, settings_.maxHeatPct);
}

void Controller::tick(const Readings& raw, Millis now) {
    now_ = now;
    const float dt = ticked_ ? float(now - lastTick_) / 1000.0f : 0.1f;
    lastTick_ = now;
    ticked_ = true;
    in_ = raw;
    deriveTemps();

    const bool newSecond = now - lastSecond_ >= 1000;
    if (newSecond) {
        lastSecond_ = now;
        if (in_.btOk) ror_.add(in_.bt);
    }

    if (phase_ != Phase::Fault) {
        Safety::Input x;
        x.in = in_;
        x.heaterOn = out_.heat1 || out_.heat2;
        x.heatPct = heatPct_;
        x.heating = phase_ == Phase::Preheat || phase_ == Phase::Ready || phase_ == Phase::Roasting ||
                    (phase_ == Phase::Manual && manual_.heat > 0);
        x.controlProbe = profile_.controlProbe;
        if (const Fault f = safety_.check(x, settings_, dt); f != Fault::None) fault(f, now);
    }

    drive(now, dt);
    if (newSecond) logSample(now);
}

void Controller::drive(Millis now, float dt) {
    const float phaseSec = float(now - phaseStart_) / 1000.0f;
    const float roastSec = chargeAt_ ? float(now - chargeAt_) / 1000.0f : 0;
    Outputs o;
    heatPct_ = 0;
    setpoint_ = 0;

    switch (phase_) {
    case Phase::Idle:
    case Phase::Done:
        if ((in_.btOk && in_.bt > kHotMachine) || (in_.etOk && in_.et > kHotMachine)) o.exhaustFan = 100;
        break;
    case Phase::Preheat:
    case Phase::Ready: {
        const float temp = profile_.preheat.probe == Probe::Bt ? in_.bt : in_.et;
        o.drum = pct(profile_.preheat.drum);
        o.exhaustFan = pct(profile_.preheat.fan);
        o.convectionFan = pct(profile_.convectionAt(0));
        o.light = 100;
        heatPct_ = heatToward(profile_.preheat.temp + spOffset_, temp, dt);
        if (phase_ == Phase::Preheat) {
            holdSec_ = temp >= profile_.preheat.temp + spOffset_ - kPreheatBand ? holdSec_ + dt : 0;
            if (holdSec_ >= profile_.preheat.holdSec) {
                enter(Phase::Ready, now, "Preheat done: add the beans, then Charge");
                beep(3);
            } else if (phaseSec >= profile_.preheat.maxSec) {
                enter(Phase::Ready, now, "Preheat timed out: charge when ready");
                beep(5);
            }
        }
        break;
    }
    case Phase::Roasting: {
        o.drum = pct(profile_.drumAt(roastSec));
        o.light = 100;
        o.exhaustFan = pct(profile_.fanAt(roastSec));
        o.convectionFan = pct(profile_.convectionAt(roastSec));
        heatPct_ = heatToward(profile_.setpointAt(roastSec) + spOffset_, controlTemp(), dt);
        const bool atTemp = profile_.drop.temp > 0 && controlTemp() >= profile_.drop.temp;
        const bool atTime = roastSec >= profile_.drop.maxSec;
        if (atTemp || atTime) {
            if (profile_.drop.autoDrop) {
                log_.marks[size_t(Mark::Drop)] = roastSec;
                enter(Phase::Dropping, now, atTemp ? "Drop temperature reached" : "Roast time reached");
                beep(2);
            } else if (!dropAsked_) {
                dropAsked_ = true;
                notice_ = atTemp ? "Drop temperature reached: press Drop" : "Roast time reached: press Drop";
                beep(0, true);
            }
        }
        break;
    }
    case Phase::Dropping:
        o.drum = 100;
        o.eject = true;
        o.coolMotor = pct(profile_.cool.motor);
        o.coolFan = pct(profile_.cool.fan);
        o.exhaustFan = 100;
        o.light = 100;
        if (phaseSec >= profile_.drop.ejectSec) enter(Phase::Cooling, now, "Cooling");
        break;
    case Phase::Cooling:
        o.drum = phaseSec < kDrumCoolSec ? 100 : 0;
        o.coolMotor = pct(profile_.cool.motor);
        o.coolFan = pct(profile_.cool.fan);
        o.exhaustFan = 100;
        if (phaseSec >= profile_.cool.seconds ||
            (profile_.cool.untilTemp > 0 && phaseSec > 60 && in_.btOk && in_.bt < profile_.cool.untilTemp)) {
            enter(Phase::Done, now, "Roast done");
            beep(2);
        }
        break;
    case Phase::Manual:
        heatPct_ = manual_.heat;
        o.drum = pct(manual_.drum);
        o.exhaustFan = pct(manual_.fan);
        o.coolFan = pct(manual_.coolFan);
        o.coolMotor = pct(manual_.coolMotor);
        o.convectionFan = pct(manual_.convection);
        o.eject = manual_.eject;
        break;
    case Phase::Fault: {
        const bool hot = (in_.btOk && in_.bt > kHotMachine) || (in_.etOk && in_.et > kHotMachine) || !in_.btOk || !in_.etOk;
        o.drum = hot ? 100 : 0;
        o.exhaustFan = hot ? 100 : 0;
        break;
    }
    }

    // Heater: split over one or two elements, time-proportioned. Never without the drum (the board has the same
    // interlock in hardware).
    heatPct_ = std::clamp(heatPct_, 0.0f, settings_.maxHeatPct);
    if (heatPct_ > 0 && o.drum < kMinDrumWithHeat) o.drum = kMinDrumWithHeat;
    float h1 = heatPct_, h2 = 0;
    if (settings_.heaterCount == 2) {
        h1 = std::min(100.0f, heatPct_ * 2);
        h2 = std::max(0.0f, heatPct_ * 2 - 100);
    }
    o.heat1 = tp1_.update(h1, now, settings_.heatWindowSec);
    o.heat2 = settings_.heaterCount == 2 && tp2_.update(h2, now, settings_.heatWindowSec);
    o.heatPct = heatPct_;
    o.master = phase_ == Phase::Preheat || phase_ == Phase::Ready || phase_ == Phase::Roasting ||
               (phase_ == Phase::Manual && manual_.heat > 0);
    o.aux = aux_;
    if (light_ >= 0) o.light = pct(light_);

    // Buzzer
    if (beepsLeft_ > 0) {
        const Millis t = now - beepAt_;
        o.buzzer = t < kBeepOn;
        if (t >= kBeepOn + kBeepGap) {
            --beepsLeft_;
            beepAt_ = now;
        }
    } else if (alarm_) {
        o.buzzer = (now % kAlarmPeriod) < kAlarmPeriod / 3;
    }
    out_ = o;
}

void Controller::logSample(Millis now) {
    const bool active = phase_ == Phase::Preheat || phase_ == Phase::Ready || phase_ == Phase::Roasting ||
                        phase_ == Phase::Dropping || phase_ == Phase::Cooling;
    if (!active || log_.samples.size() >= RoastLog::kMaxSamples) return;
    LogSample s;
    if (log_.samples.empty()) logStart_ = now;
    s.t = int16_t((now - logStart_) / 1000);
    s.bt = in_.btOk ? tenths(in_.bt) : 0;
    s.et = in_.etOk ? tenths(in_.et) : 0;
    s.b1 = in_.probeOk[kBean1] ? tenths(in_.probe[kBean1]) : 0;
    s.b2 = settings_.beanProbes == 2 && in_.probeOk[kBean2] ? tenths(in_.probe[kBean2]) : 0;
    s.sp = tenths(setpoint_);
    s.heat = uint8_t(heatPct_);
    s.fan = out_.exhaustFan;
    log_.samples.push_back(s);
}

void Controller::snapshot(Snapshot& s) const {
    s.phase = phase_;
    s.fault = fault_;
    s.profileId = profile_.id;
    s.profileName = profile_.name;
    s.in = in_;
    s.ror = ror_.perMinute();
    s.setpoint = setpoint_;
    s.setpointOffset = spOffset_;
    const float dropAt = log_.marks[size_t(Mark::Drop)];
    s.roastSec = !chargeAt_ || phase_ == Phase::Idle ? 0 : dropAt >= 0 ? dropAt : float(now_ - chargeAt_) / 1000.0f;
    s.phaseSec = float(now_ - phaseStart_) / 1000.0f;
    for (size_t i = 0; i < size_t(Mark::Count); ++i) s.marks[i] = log_.marks[i];
    s.out = out_;
    s.alarm = alarm_;
    s.notice = notice_;
    s.beanSplit = beanSplit_;
    s.beanProbes = settings_.beanProbes;
    s.beanMode = settings_.beanMode;
}

}  // namespace roaster
