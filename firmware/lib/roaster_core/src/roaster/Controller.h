// The roast state machine: turns readings + commands into outputs, ~10 times a second.
// Hardware-free: the firmware feeds it real readings, the tests feed it a simulated roaster.
#pragma once
#include <string>
#include "Command.h"
#include "Control.h"
#include "Profile.h"
#include "RoastLog.h"
#include "Safety.h"
#include "Settings.h"

namespace roaster {

// Outputs the user can take over during preheat / roast (Snapshot::overrides bits).
enum Override : uint8_t { OvFan, OvDrum, OvConvection, OvCoolFan, OvCoolMotor, OvCount };
const char* overrideName(Override o);  // "fan", "drum", "convection", "coolFan", "coolMotor"

// What the screen and the apps show (copied out of the control task).
struct Snapshot {
    Phase phase = Phase::Idle;
    Fault fault = Fault::None;
    std::string profileId, profileName;
    Readings in;
    float ror = 0;          // C/min of BT
    float setpoint = 0;     // C on the control probe (0 = none)
    float setpointOffset = 0;
    float roastSec = 0;     // since charge (0 before)
    float phaseSec = 0;     // in this phase
    float marks[size_t(Mark::Count)];
    Outputs out;
    bool alarm = false;     // beeping for the user's attention
    std::string notice;     // last message for the user ("Preheat done: add the beans", ...)
    bool beanSplit = false; // the two bean probes disagree by more than Settings::beanMismatch
    int beanProbes = 1;     // Settings::beanProbes (bean 2 is shown only when 2)
    BeanMode beanMode = BeanMode::Average;
    float stoppedSec = 0;     // Stopped / EStop: since the stop (0 otherwise)
    float resumeLeftSec = 0;  // -1 = no limit, 0 = cannot resume, else seconds left to Resume
    bool canResume = false;
    bool heatManual = false;  // HeatMode 1: the heater % comes from SetHeat, not the PID
    uint8_t overrides = 0;    // bit per Override: outputs the user set during the roast (instead of the profile)
    Snapshot() {
        for (float& m : marks) m = -1;
    }
};

class Controller {
public:
    Controller();
    void setProfile(const Profile& p);
    void setSettings(const Settings& s);
    const Profile& profile() const { return profile_; }
    const Settings& settings() const { return settings_; }

    // False + reason when the command does not fit the current phase.
    bool handle(const Command& c, std::string& why);
    // One control step. now: ms (monotonic).
    void tick(const Readings& raw, Millis now);

    const Outputs& outputs() const { return out_; }
    Phase phase() const { return phase_; }
    bool alarming() const { return alarm_; }  // a persistent alarm sounds until Silence or it clears
    void snapshot(Snapshot& s) const;
    const RoastLog& log() const { return log_; }
    // Oldest queued sound (None when empty). Filtered by Settings::sound; faults and e-stop always queue.
    SoundEvent takeSound();

private:
    void enter(Phase p, Millis now, const char* notice = nullptr);
    void fault(Fault f, Millis now);
    void beep(int count, bool alarm = false);
    void sound(SoundEvent e);
    void logEvent(LogEventKind k);
    void checkAlerts();
    bool canResume() const;
    float resumeLeftSec() const;
    float controlTemp() const;
    void deriveTemps();
    float heatToward(float setpoint, float measured, float dt);
    void drive(Millis now, float dt);
    void logSample(Millis now);

    Profile profile_;
    Settings settings_;
    Pid pid_;
    TimeProportional tp1_, tp2_;
    RateOfRise ror_;
    Safety safety_;
    RoastLog log_;

    Phase phase_ = Phase::Idle;
    Fault fault_ = Fault::None;
    Readings in_;
    Outputs out_;
    Millis now_ = 0, lastTick_ = 0, logStart_ = 0, phaseStart_ = 0, chargeAt_ = 0, lastSecond_ = 0;
    bool ticked_ = false;
    float setpoint_ = 0, spOffset_ = 0, heatPct_ = 0, holdSec_ = 0;
    bool dropAsked_ = false;
    std::string notice_;

    // Manual mode values
    struct ManualOut {
        float heat = 0, fan = 0, coolFan = 0, drum = 0, coolMotor = 0, convection = 0;
        bool eject = false;
    } manual_;
    // Live overrides outside Manual (< 0 = follow the profile); cleared when the phase changes.
    float override_[OvCount] = {-1, -1, -1, -1, -1};
    bool heatManual_ = false;
    float heatManualPct_ = 0;
    void clearOverrides();
    uint8_t ov(Override k, uint8_t profileValue) const;
    bool aux_ = false;
    float light_ = -1;        // window light %: < 0 = automatic (on while roasting)
    bool beanSplit_ = false;  // two bean probes disagree
    bool beanFallback_ = false;  // BT comes from the other bean probe than beanMode asks for

    // Buzzer: beepsLeft_ short beeps, or a slow alarm until silenced
    int beepsLeft_ = 0;
    bool alarm_ = false;
    Millis beepAt_ = 0;

    // Stop / e-stop
    Millis stopAt_ = 0;
    bool resumable_ = false;  // stopped out of a roast (Roasting) with the beans in
    uint8_t stopDrum_ = 0;    // drum % at the stop (kept while Stopped)

    // Temperature alerts (Settings::sound.alerts): last reading per alert, fired this roast
    float alertPrev_[3] = {0, 0, 0};
    bool alertHavePrev_[3] = {false, false, false};
    bool alertFired_[3] = {false, false, false};

    static constexpr int kSoundQueue = 8;
    SoundEvent sounds_[kSoundQueue] = {};
    int soundHead_ = 0, soundCount_ = 0;
};

}  // namespace roaster
