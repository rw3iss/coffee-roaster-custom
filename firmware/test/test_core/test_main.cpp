// Roast logic tests on the PC: pio test -e native
#include <unity.h>
#include <cmath>
#include "roaster/Clip.h"
#include "roaster/Controller.h"
#include "roaster/Json.h"
#include "roaster/Thermocouple.h"

using namespace roaster;

namespace {

// A crude roaster: the heater warms the drum, the drum loses heat to the room.
struct SimRoaster {
    float bt = 25, et = 30, ambient = 25;
    bool btOk = true, etOk = true;
    float amps = 0;
    void step(const Outputs& o, float dt) {
        const float power = (o.heat1 ? 1.0f : 0.0f) * 6.0f;  // C/s at full heat
        et += (power - (et - ambient) * 0.02f) * dt;
        bt += ((et - bt) * 0.05f) * dt;
        amps = o.heat1 ? 11 : 0;
    }
    Readings read() const {
        Readings r;
        r.probe[kBean1] = bt;
        r.probeOk[kBean1] = btOk;
        r.probe[kEnv] = et;
        r.probeOk[kEnv] = etOk;
        r.heaterAmps = amps;
        r.ampsOk = true;
        return r;
    }
};

struct Rig {
    Controller c;
    SimRoaster sim;
    Millis now = 1000;
    void run(float seconds) {
        for (int i = 0; i < int(seconds * 10); ++i) {
            now += 100;
            c.tick(sim.read(), now);
            sim.step(c.outputs(), 0.1f);
        }
    }
    bool send(CommandType t, float v = 0) {
        std::string why;
        Command cmd;
        cmd.type = t;
        cmd.value = v;
        return c.handle(cmd, why);
    }
};

Profile quickProfile() {
    Profile p = Profile::defaults();
    p.id = "quick";
    p.preheat.temp = 120;
    p.preheat.holdSec = 5;
    p.temp.points = {{0, 120}, {120, 150}};
    p.drop.temp = 0;
    p.drop.maxSec = 150;
    p.drop.ejectSec = 5;
    p.cool.seconds = 20;
    return p;
}

}  // namespace

void test_curve_interpolates_and_clamps() {
    Curve c;
    c.points = {{0, 100}, {100, 200}};
    TEST_ASSERT_FLOAT_WITHIN(0.01, 100, c.at(-5));
    TEST_ASSERT_FLOAT_WITHIN(0.01, 150, c.at(50));
    TEST_ASSERT_FLOAT_WITHIN(0.01, 200, c.at(500));
    TEST_ASSERT_FLOAT_WITHIN(0.01, 42, Curve{}.at(10, 42));
}

void test_profile_json_round_trip() {
    Profile p = Profile::defaults();
    p.drum.points = {{0, 80}, {300, 100}};
    JsonDocument doc;
    json::write(p, doc.to<JsonObject>());
    Profile q;
    std::string err;
    TEST_ASSERT_TRUE_MESSAGE(json::read(doc.as<JsonObjectConst>(), q, err), err.c_str());
    TEST_ASSERT_EQUAL_STRING(p.id.c_str(), q.id.c_str());
    TEST_ASSERT_EQUAL(p.temp.points.size(), q.temp.points.size());
    TEST_ASSERT_FLOAT_WITHIN(0.01, p.setpointAt(333), q.setpointAt(333));
    TEST_ASSERT_FLOAT_WITHIN(0.01, 90, q.drumAt(150));
    TEST_ASSERT_FLOAT_WITHIN(0.01, 196, q.fcTemp);
}

void test_profile_validation_rejects_bad_input() {
    JsonDocument doc;
    deserializeJson(doc, R"({"id":"Bad Id","name":"x","temp":[[0,200]]})");
    Profile p;
    std::string err;
    TEST_ASSERT_FALSE(json::read(doc.as<JsonObjectConst>(), p, err));
    TEST_ASSERT_TRUE(err.find("id") != std::string::npos);
}

void test_full_roast_cycle() {
    Rig r;
    r.c.setProfile(quickProfile());
    TEST_ASSERT_TRUE(r.send(CommandType::Preheat));
    r.run(400);
    TEST_ASSERT_EQUAL(int(Phase::Ready), int(r.c.phase()));
    TEST_ASSERT_TRUE(r.send(CommandType::Charge));
    r.run(100);
    Snapshot s;
    r.c.snapshot(s);
    TEST_ASSERT_EQUAL(int(Phase::Roasting), int(s.phase));
    TEST_ASSERT_FLOAT_WITHIN(6, s.setpoint, s.in.bt);  // follows the curve
    TEST_ASSERT_TRUE(s.out.drum > 0);
    r.run(60);  // past maxSec: asks for the drop (autoDrop off)
    r.c.snapshot(s);
    TEST_ASSERT_TRUE(s.alarm);
    TEST_ASSERT_TRUE(r.send(CommandType::Drop));
    r.run(1);
    TEST_ASSERT_TRUE(r.c.outputs().eject);
    TEST_ASSERT_FALSE(r.c.outputs().heat1);
    r.run(30);
    TEST_ASSERT_EQUAL(int(Phase::Done), int(r.c.phase()));
    TEST_ASSERT_TRUE(r.c.log().samples.size() > 300);
    TEST_ASSERT_TRUE(r.c.log().chargeAt > 0);
}

void test_heater_never_runs_without_the_drum() {
    Rig r;
    r.send(CommandType::Manual, 1);
    r.send(CommandType::SetDrum, 0);
    r.send(CommandType::SetHeat, 100);
    for (int i = 0; i < 50; ++i) {
        r.run(0.1f);
        if (r.c.outputs().heat1) TEST_ASSERT_TRUE(r.c.outputs().drum > 0);
    }
}

void test_over_temperature_faults_and_blocks_reset_until_cool() {
    Rig r;
    r.c.setProfile(quickProfile());
    r.send(CommandType::Preheat);
    r.sim.bt = 300;
    r.run(0.2f);
    TEST_ASSERT_EQUAL(int(Phase::Fault), int(r.c.phase()));
    TEST_ASSERT_FALSE(r.c.outputs().heat1);
    TEST_ASSERT_FALSE(r.send(CommandType::Reset));
    r.sim.bt = 100;
    r.run(0.2f);
    TEST_ASSERT_TRUE(r.send(CommandType::Reset));
    TEST_ASSERT_EQUAL(int(Phase::Idle), int(r.c.phase()));
}

void test_lost_bean_probe_stops_the_heater() {
    Rig r;
    r.c.setProfile(quickProfile());
    r.send(CommandType::Preheat);
    r.run(5);
    r.sim.btOk = false;
    r.run(0.2f);
    Snapshot s;
    r.c.snapshot(s);
    TEST_ASSERT_EQUAL(int(Fault::SensorBt), int(s.fault));
    TEST_ASSERT_FALSE(s.out.heat1);
}

void test_current_with_heater_off_is_a_stuck_heater() {
    Rig r;
    Settings st;
    st.currentSensor = true;
    r.c.setSettings(st);
    for (int i = 0; i < 30; ++i) {
        r.now += 100;
        Readings in = r.sim.read();
        in.heaterAmps = 10;  // shorted SSR: current with every output off
        r.c.tick(in, r.now);
    }
    Snapshot s;
    r.c.snapshot(s);
    TEST_ASSERT_EQUAL(int(Fault::HeaterStuckOn), int(s.fault));
}

void test_two_bean_probes_are_averaged() {
    Controller c;
    Settings st;
    st.beanProbes = 2;
    c.setSettings(st);
    Readings in;
    in.probe[kBean1] = 100;
    in.probe[kBean2] = 110;
    in.probeOk[kBean1] = in.probeOk[kBean2] = true;
    c.tick(in, 1000);
    Snapshot s;
    c.snapshot(s);
    TEST_ASSERT_FLOAT_WITHIN(0.01, 105, s.in.bt);
    in.probeOk[kBean2] = false;
    c.tick(in, 1100);
    c.snapshot(s);
    TEST_ASSERT_FLOAT_WITHIN(0.01, 100, s.in.bt);
}

namespace {
Snapshot beanTick(BeanMode mode, bool ok1, bool ok2, Millis now = 1000, Controller* ctl = nullptr) {
    Controller local;
    Controller& c = ctl ? *ctl : local;
    Settings st;
    st.beanProbes = 2;
    st.beanMode = mode;
    st.offset[kBean2] = 2;  // calibration applies per probe
    c.setSettings(st);
    Readings in;
    in.probe[kBean1] = 100;
    in.probe[kBean2] = 108;
    in.probeOk[kBean1] = ok1;
    in.probeOk[kBean2] = ok2;
    in.probe[kEnv] = 150;
    in.probeOk[kEnv] = true;
    c.tick(in, now);
    Snapshot s;
    c.snapshot(s);
    return s;
}
}  // namespace

void test_bean_mode_average_bean1_bean2() {
    Snapshot s = beanTick(BeanMode::Average, true, true);
    TEST_ASSERT_FLOAT_WITHIN(0.01, 105, s.in.bt);
    TEST_ASSERT_FLOAT_WITHIN(0.01, 100, s.in.probe[kBean1]);
    TEST_ASSERT_FLOAT_WITHIN(0.01, 110, s.in.probe[kBean2]);
    s = beanTick(BeanMode::Bean1, true, true);
    TEST_ASSERT_FLOAT_WITHIN(0.01, 100, s.in.bt);
    s = beanTick(BeanMode::Bean2, true, true);
    TEST_ASSERT_FLOAT_WITHIN(0.01, 110, s.in.bt);
    TEST_ASSERT_TRUE(s.notice.empty());
    // Single probe configured: beanMode is ignored.
    Controller c;
    Settings st;
    st.beanMode = BeanMode::Bean2;
    c.setSettings(st);
    Readings in;
    in.probe[kBean1] = 90;
    in.probe[kBean2] = 120;
    in.probeOk[kBean1] = in.probeOk[kBean2] = true;
    c.tick(in, 1000);
    c.snapshot(s);
    TEST_ASSERT_FLOAT_WITHIN(0.01, 90, s.in.bt);
}

void test_bean_mode_falls_back_to_the_other_probe() {
    Snapshot s = beanTick(BeanMode::Bean1, false, true);
    TEST_ASSERT_TRUE(s.in.btOk);
    TEST_ASSERT_FLOAT_WITHIN(0.01, 110, s.in.bt);
    TEST_ASSERT_TRUE(s.notice.find("bean 2") != std::string::npos);
    s = beanTick(BeanMode::Bean2, true, false);
    TEST_ASSERT_FLOAT_WITHIN(0.01, 100, s.in.bt);
    TEST_ASSERT_TRUE(s.notice.find("bean 1") != std::string::npos);
    s = beanTick(BeanMode::Average, true, false);
    TEST_ASSERT_FLOAT_WITHIN(0.01, 100, s.in.bt);
    s = beanTick(BeanMode::Average, false, false);
    TEST_ASSERT_FALSE(s.in.btOk);
}

void test_bean_mode_json_and_log_columns() {
    Settings st;
    JsonDocument doc;
    json::write(st, doc.to<JsonObject>());
    TEST_ASSERT_EQUAL_STRING("average", doc["beanMode"].as<const char*>());
    deserializeJson(doc, R"({"beanProbes":2,"beanMode":"bean2"})");
    std::string err;
    TEST_ASSERT_TRUE_MESSAGE(json::read(doc.as<JsonObjectConst>(), st, err), err.c_str());
    TEST_ASSERT_EQUAL(int(BeanMode::Bean2), int(st.beanMode));
    deserializeJson(doc, R"({"beanMode":"both"})");
    TEST_ASSERT_FALSE(json::read(doc.as<JsonObjectConst>(), st, err));
    TEST_ASSERT_EQUAL(int(BeanMode::Bean2), int(st.beanMode));

    // Status: both bean probes + env; log: b1, b2 per sample.
    Controller c;
    c.setProfile(quickProfile());
    Snapshot s = beanTick(BeanMode::Bean1, true, true, 1000, &c);
    JsonDocument out;
    json::write(s, out.to<JsonObject>());
    TEST_ASSERT_FLOAT_WITHIN(0.01, 100, out["bean1"].as<float>());
    TEST_ASSERT_FLOAT_WITHIN(0.01, 110, out["bean2"].as<float>());
    TEST_ASSERT_FLOAT_WITHIN(0.01, 150, out["env"].as<float>());
    TEST_ASSERT_EQUAL_STRING("bean1", out["beanMode"].as<const char*>());
    std::string why;
    Command pre;
    pre.type = CommandType::Preheat;
    TEST_ASSERT_TRUE(c.handle(pre, why));
    beanTick(BeanMode::Bean1, true, true, 2100, &c);
    TEST_ASSERT_EQUAL(1, int(c.log().samples.size()));
    TEST_ASSERT_EQUAL(1000, c.log().samples[0].b1);
    TEST_ASSERT_EQUAL(1100, c.log().samples[0].b2);
    JsonDocument log;
    json::write(c.log(), log.to<JsonObject>());
    TEST_ASSERT_EQUAL_STRING("t,bt,et,sp,heat,fan,b1,b2", log["columns"].as<const char*>());
    TEST_ASSERT_FLOAT_WITHIN(0.01, 110, log["samples"][0][7].as<float>());
}

void test_command_parsing() {
    JsonDocument doc;
    deserializeJson(doc, R"({"value":42})");
    Command c;
    std::string err;
    TEST_ASSERT_EQUAL(int(json::Parse::Ok), int(json::command("heat", doc.as<JsonObjectConst>(), c, err)));
    TEST_ASSERT_EQUAL(int(CommandType::SetHeat), int(c.type));
    TEST_ASSERT_FLOAT_WITHIN(0.01, 42, c.value);
    TEST_ASSERT_EQUAL(int(json::Parse::NotControl), int(json::command("profile.list", {}, c, err)));
    TEST_ASSERT_EQUAL(int(json::Parse::Invalid), int(json::command("fan", {}, c, err)));
}

void test_builtin_profiles_are_valid() {
    for (const Profile& p : Profile::builtins()) TEST_ASSERT_EQUAL_STRING_MESSAGE("", p.validate().c_str(), p.id.c_str());
}

void test_ktype_matches_nist_table() {
    TEST_ASSERT_FLOAT_WITHIN(0.002, 4.096, ktype::millivolts(100));   // NIST: 4.096 mV at 100 C
    TEST_ASSERT_FLOAT_WITHIN(0.002, 8.138, ktype::millivolts(200));
    TEST_ASSERT_FLOAT_WITHIN(0.1, 200, ktype::celsius(8.138));
    TEST_ASSERT_FLOAT_WITHIN(0.1, 200, ktype::hotJunction(8.138 - ktype::millivolts(25), 25));
}

namespace {
// Preheat, charge and roast for `roastSec`.
void startRoast(Rig& r, float roastSec, const Settings& st = Settings{}) {
    r.c.setSettings(st);
    r.c.setProfile(quickProfile());
    TEST_ASSERT_TRUE(r.send(CommandType::Preheat));
    r.run(400);
    TEST_ASSERT_TRUE(r.send(CommandType::Charge));
    r.run(roastSec);
}
void drainSounds(Controller& c) {
    while (c.takeSound() != SoundEvent::None) {
    }
}
}  // namespace

void test_stop_then_resume_keeps_clock_and_marks() {
    Rig r;
    startRoast(r, 30);
    Command m;
    m.type = CommandType::MarkEvent;
    m.mark = Mark::DryEnd;
    std::string why;
    TEST_ASSERT_TRUE(r.c.handle(m, why));
    const uint8_t drum = r.c.outputs().drum;
    TEST_ASSERT_TRUE(r.send(CommandType::Stop));
    TEST_ASSERT_EQUAL(int(Phase::Stopped), int(r.c.phase()));
    r.run(20);
    Snapshot s;
    r.c.snapshot(s);
    TEST_ASSERT_FALSE(s.out.heat1);
    TEST_ASSERT_FALSE(s.out.master);
    TEST_ASSERT_EQUAL(drum, s.out.drum);
    TEST_ASSERT_TRUE(s.out.exhaustFan > 0 || quickProfile().fanAt(50) == 0);
    TEST_ASSERT_FALSE(s.out.eject);
    TEST_ASSERT_FLOAT_WITHIN(0.5, 50, s.roastSec);  // the clock kept running
    TEST_ASSERT_FLOAT_WITHIN(0.5, 20, s.stoppedSec);
    TEST_ASSERT_TRUE(s.canResume);
    TEST_ASSERT_FLOAT_WITHIN(0.5, 100, s.resumeLeftSec);
    const size_t samples = r.c.log().samples.size();
    TEST_ASSERT_TRUE(r.send(CommandType::Resume));
    TEST_ASSERT_EQUAL(int(Phase::Roasting), int(r.c.phase()));
    r.run(5);
    r.c.snapshot(s);
    TEST_ASSERT_FLOAT_WITHIN(0.5, 55, s.roastSec);
    TEST_ASSERT_TRUE(s.marks[size_t(Mark::DryEnd)] >= 0);
    TEST_ASSERT_TRUE(r.c.log().samples.size() >= samples + 4);  // sampled while stopped too
    const auto& ev = r.c.log().events;
    TEST_ASSERT_EQUAL(2, int(ev.size()));
    TEST_ASSERT_EQUAL(int(LogEventKind::Stop), int(ev[0].kind));
    TEST_ASSERT_EQUAL(int(LogEventKind::Resume), int(ev[1].kind));
    TEST_ASSERT_FLOAT_WITHIN(1.5, 20, ev[1].t - ev[0].t);
    JsonDocument doc;
    json::write(r.c.log(), doc.to<JsonObject>());
    TEST_ASSERT_EQUAL_STRING("stop", doc["events"][0][1].as<const char*>());
    TEST_ASSERT_EQUAL_STRING("resume", doc["events"][1][1].as<const char*>());
}

void test_resume_refused_after_the_window() {
    Rig r;
    Settings st;
    st.resumeLimitSec = 60;
    startRoast(r, 10, st);
    TEST_ASSERT_TRUE(r.send(CommandType::Stop));
    r.run(61);
    Snapshot s;
    r.c.snapshot(s);
    TEST_ASSERT_FALSE(s.canResume);
    TEST_ASSERT_EQUAL_FLOAT(0, s.resumeLeftSec);
    std::string why;
    Command c;
    c.type = CommandType::Resume;
    TEST_ASSERT_FALSE(r.c.handle(c, why));
    TEST_ASSERT_EQUAL_STRING("resume window passed", why.c_str());
    TEST_ASSERT_TRUE(r.send(CommandType::Stop));  // second stop: idle
    TEST_ASSERT_EQUAL(int(Phase::Idle), int(r.c.phase()));
    TEST_ASSERT_FALSE(r.send(CommandType::Resume));
}

void test_resume_limit_zero_means_no_limit() {
    Rig r;
    Settings st;
    st.resumeLimitSec = 0;
    startRoast(r, 10, st);
    TEST_ASSERT_TRUE(r.send(CommandType::Stop));
    r.run(600);
    Snapshot s;
    r.c.snapshot(s);
    TEST_ASSERT_TRUE(s.canResume);
    TEST_ASSERT_EQUAL_FLOAT(-1, s.resumeLeftSec);
    TEST_ASSERT_TRUE(r.send(CommandType::Resume));
}

void test_estop_turns_everything_off() {
    Rig r;
    startRoast(r, 20);
    r.send(CommandType::SetLight, 50);
    r.send(CommandType::SetAux, 1);
    TEST_ASSERT_TRUE(r.send(CommandType::EStop));
    r.run(1);
    const Outputs& o = r.c.outputs();
    TEST_ASSERT_FALSE(o.heat1 || o.heat2 || o.master || o.eject || o.aux);
    TEST_ASSERT_EQUAL(0, o.drum + o.exhaustFan + o.coolFan + o.convectionFan + o.coolMotor + o.light);
    Snapshot s;
    r.c.snapshot(s);
    TEST_ASSERT_EQUAL(int(Phase::EStop), int(s.phase));
    TEST_ASSERT_TRUE(s.alarm);
    TEST_ASSERT_TRUE(s.canResume);
    TEST_ASSERT_TRUE(r.send(CommandType::Resume));
    r.run(1);
    TEST_ASSERT_TRUE(r.c.outputs().drum > 0);
    // E-stop out of preheat: nothing to resume, a new preheat is allowed.
    Rig p;
    p.c.setProfile(quickProfile());
    p.send(CommandType::Preheat);
    p.run(2);
    TEST_ASSERT_TRUE(p.send(CommandType::EStop));
    p.run(0.5f);
    TEST_ASSERT_FALSE(p.c.outputs().heat1 || p.c.outputs().drum);
    TEST_ASSERT_FALSE(p.send(CommandType::Resume));
    TEST_ASSERT_TRUE(p.send(CommandType::Preheat));
}

void test_drop_from_stopped() {
    Rig r;
    startRoast(r, 40);
    TEST_ASSERT_TRUE(r.send(CommandType::Stop));
    r.run(10);
    TEST_ASSERT_TRUE(r.send(CommandType::Drop));
    TEST_ASSERT_EQUAL(int(Phase::Dropping), int(r.c.phase()));
    TEST_ASSERT_FLOAT_WITHIN(0.5, 50, r.c.log().marks[size_t(Mark::Drop)]);
    r.run(1);
    TEST_ASSERT_TRUE(r.c.outputs().eject);
}

void test_temp_alert_fires_once() {
    Rig r;
    Settings st;
    st.sound.alerts[0].enabled = true;
    st.sound.alerts[0].temp = 125;
    st.sound.alerts[1].enabled = true;
    st.sound.alerts[1].temp = 500;  // never reached
    st.maxEt = 320;
    startRoast(r, 0, st);
    drainSounds(r.c);
    int alerts = 0;
    for (int i = 0; i < 1200; ++i) {
        r.run(0.1f);
        for (SoundEvent e; (e = r.c.takeSound()) != SoundEvent::None;) {
            if (e == SoundEvent::Alert1) ++alerts;
            TEST_ASSERT_TRUE(e != SoundEvent::Alert2);
        }
        r.sim.bt += (i % 20 < 10) ? 0.3f : -0.2f;  // wobbles up through 125 more than once
    }
    TEST_ASSERT_EQUAL(1, alerts);
}

void test_sound_flags() {
    Rig r;
    Settings st;
    st.sound.preheatDone = false;
    r.c.setSettings(st);
    r.c.setProfile(quickProfile());
    r.send(CommandType::Preheat);
    r.run(400);
    TEST_ASSERT_EQUAL(int(Phase::Ready), int(r.c.phase()));
    TEST_ASSERT_EQUAL(int(SoundEvent::None), int(r.c.takeSound()));
    r.send(CommandType::Charge);
    r.run(5);
    r.send(CommandType::Stop);
    TEST_ASSERT_EQUAL(int(SoundEvent::Stopped), int(r.c.takeSound()));
    r.send(CommandType::Resume);
    TEST_ASSERT_EQUAL(int(SoundEvent::Resumed), int(r.c.takeSound()));
    // Sound off: only e-stop and faults queue.
    st.sound.enabled = false;
    r.c.setSettings(st);
    r.send(CommandType::Stop);
    r.send(CommandType::Resume);
    TEST_ASSERT_EQUAL(int(SoundEvent::None), int(r.c.takeSound()));
    r.send(CommandType::EStop);
    TEST_ASSERT_EQUAL(int(SoundEvent::EStop), int(r.c.takeSound()));
    r.sim.bt = 300;
    r.run(0.2f);
    TEST_ASSERT_EQUAL(int(Phase::Fault), int(r.c.phase()));
    TEST_ASSERT_EQUAL(int(SoundEvent::Fault), int(r.c.takeSound()));
    // Queue holds the newest 8.
    st.sound.enabled = true;
    Controller c;
    c.setSettings(st);
    for (int i = 0; i < 10; ++i) {
        Command cmd;
        cmd.type = i % 2 ? CommandType::Stop : CommandType::EStop;
        std::string why;
        c.handle(cmd, why);
    }
    int n = 0;
    while (c.takeSound() != SoundEvent::None) ++n;
    TEST_ASSERT_EQUAL(5, n);  // EStop x5 (Stop from EStop goes to Idle silently)
    TEST_ASSERT_EQUAL_STRING("alert2", soundName(SoundEvent::Alert2));
    SoundEvent e;
    TEST_ASSERT_TRUE(soundFromName("preheatDone", e));
    TEST_ASSERT_EQUAL(int(SoundEvent::PreheatDone), int(e));
    TEST_ASSERT_FALSE(soundFromName("", e));
}

void test_settings_json_round_trip_and_old_files() {
    Settings st;
    st.sound.volume = 40;
    st.sound.voice = false;
    st.sound.alerts[2] = {true, 196, Probe::Et};
    st.display.air = TileMode::Value;
    st.display.airMaxRpm = 3200;
    st.display.refreshMs = 500;
    st.display.chartMinutes = 20;
    st.display.tempDecimals = 0;
    st.resumeLimitSec = 0;
    JsonDocument doc;
    json::write(st, doc.to<JsonObject>());
    TEST_ASSERT_EQUAL_STRING("value", doc["display"]["air"].as<const char*>());
    TEST_ASSERT_EQUAL_STRING("et", doc["sound"]["alerts"][2]["probe"].as<const char*>());
    Settings q;
    std::string err;
    TEST_ASSERT_TRUE_MESSAGE(json::read(doc.as<JsonObjectConst>(), q, err), err.c_str());
    TEST_ASSERT_EQUAL(40, q.sound.volume);
    TEST_ASSERT_FALSE(q.sound.voice);
    TEST_ASSERT_TRUE(q.sound.alerts[2].enabled);
    TEST_ASSERT_FLOAT_WITHIN(0.01, 196, q.sound.alerts[2].temp);
    TEST_ASSERT_EQUAL(int(Probe::Et), int(q.sound.alerts[2].probe));
    TEST_ASSERT_EQUAL(int(TileMode::Value), int(q.display.air));
    TEST_ASSERT_EQUAL(int(TileMode::Percent), int(q.display.heat));
    TEST_ASSERT_FLOAT_WITHIN(0.01, 3200, q.display.airMaxRpm);
    TEST_ASSERT_EQUAL(500, q.display.refreshMs);
    TEST_ASSERT_EQUAL(20, q.display.chartMinutes);
    TEST_ASSERT_EQUAL(0, q.display.tempDecimals);
    TEST_ASSERT_EQUAL(0, q.resumeLimitSec);

    // A settings file from an older firmware: new keys keep their defaults.
    deserializeJson(doc, R"({"deviceName":"Old","pid":{"kp":3,"ki":0.05,"kd":20},"maxBt":230})");
    Settings old;
    TEST_ASSERT_TRUE_MESSAGE(json::read(doc.as<JsonObjectConst>(), old, err), err.c_str());
    TEST_ASSERT_EQUAL_STRING("Old", old.deviceName.c_str());
    TEST_ASSERT_TRUE(old.sound.enabled);
    TEST_ASSERT_EQUAL(70, old.sound.volume);
    TEST_ASSERT_EQUAL(120, old.resumeLimitSec);
    TEST_ASSERT_EQUAL(250, old.display.refreshMs);
    TEST_ASSERT_FALSE(old.sound.alerts[0].enabled);

    // Bad values are refused and leave the settings as they were.
    const char* bad[] = {R"({"resumeLimitSec":30})", R"({"display":{"refreshMs":300}})", R"({"display":{"heat":"rpm"}})",
                         R"({"sound":{"volume":101}})", R"({"sound":{"alerts":[{"probe":"x"}]}})",
                         R"({"display":{"brightness":5}})"};
    for (const char* b : bad) {
        deserializeJson(doc, b);
        TEST_ASSERT_FALSE_MESSAGE(json::read(doc.as<JsonObjectConst>(), old, err), b);
    }
    TEST_ASSERT_EQUAL(120, old.resumeLimitSec);
}

void test_stop_commands_parse() {
    Command c;
    std::string err;
    TEST_ASSERT_EQUAL(int(json::Parse::Ok), int(json::command("estop", {}, c, err)));
    TEST_ASSERT_EQUAL(int(CommandType::EStop), int(c.type));
    TEST_ASSERT_EQUAL(int(json::Parse::Ok), int(json::command("resume", {}, c, err)));
    TEST_ASSERT_EQUAL(int(CommandType::Resume), int(c.type));
    Phase p;
    TEST_ASSERT_TRUE(phaseFromName("stopped", p));
    TEST_ASSERT_EQUAL(int(Phase::Stopped), int(p));
    TEST_ASSERT_EQUAL_STRING("estop", phaseName(Phase::EStop));
    // Status: stop fields.
    Rig r;
    startRoast(r, 5);
    r.send(CommandType::Stop);
    r.run(2);
    Snapshot s;
    r.c.snapshot(s);
    JsonDocument doc;
    json::write(s, doc.to<JsonObject>());
    TEST_ASSERT_EQUAL_STRING("stopped", doc["phase"].as<const char*>());
    TEST_ASSERT_TRUE(doc["canResume"].as<bool>());
    TEST_ASSERT_FLOAT_WITHIN(0.2, 2, doc["stoppedSec"].as<float>());
    TEST_ASSERT_FLOAT_WITHIN(0.2, 118, doc["resumeLeftSec"].as<float>());
}

void test_live_overrides_during_roast() {
    Rig r;
    startRoast(r, 5);
    TEST_ASSERT_FALSE(r.send(CommandType::SetEject, 1));  // eject stays manual-only
    TEST_ASSERT_TRUE(r.send(CommandType::SetFan, 77));
    TEST_ASSERT_TRUE(r.send(CommandType::SetConvection, 33));
    TEST_ASSERT_TRUE(r.send(CommandType::SetDrum, 10));  // under the heating minimum
    r.run(2);
    Snapshot s;
    r.c.snapshot(s);
    TEST_ASSERT_EQUAL(77, s.out.exhaustFan);
    TEST_ASSERT_EQUAL(33, s.out.convectionFan);
    TEST_ASSERT_EQUAL(uint8_t((1u << OvFan) | (1u << OvConvection) | (1u << OvDrum)), s.overrides);
    if (s.out.heatPct > 0) TEST_ASSERT_TRUE(s.out.drum >= 60);  // safety still wins
    JsonDocument doc;
    json::write(s, doc.to<JsonObject>());
    TEST_ASSERT_EQUAL(3, doc["overrides"].size());
    TEST_ASSERT_EQUAL_STRING("fan", doc["overrides"][0].as<const char*>());
    // Follow the profile again.
    TEST_ASSERT_TRUE(r.send(CommandType::FollowProfile));
    r.run(1);
    r.c.snapshot(s);
    TEST_ASSERT_EQUAL(0, s.overrides);
    // A phase change clears them too.
    r.send(CommandType::SetFan, 90);
    r.send(CommandType::Stop);
    r.run(1);
    r.c.snapshot(s);
    TEST_ASSERT_EQUAL(0, s.overrides);
    TEST_ASSERT_TRUE(r.send(CommandType::SetDrum, 40));  // stopped: overrides allowed, heater stays off
    TEST_ASSERT_FALSE(r.send(CommandType::SetHeat, 50));
    r.run(1);
    TEST_ASSERT_EQUAL(40, r.c.outputs().drum);
    TEST_ASSERT_FALSE(r.c.outputs().heat1);
    // Idle: refused as before.
    r.send(CommandType::Stop);
    TEST_ASSERT_FALSE(r.send(CommandType::SetFan, 50));
}

void test_heat_mode_manual_and_bumpless_back() {
    Rig r;
    startRoast(r, 20);
    TEST_ASSERT_FALSE(r.send(CommandType::SetHeat, 50));  // automatic: refused
    Snapshot s;
    r.c.snapshot(s);
    const float before = s.out.heatPct;
    TEST_ASSERT_TRUE(r.send(CommandType::HeatMode, 1));
    r.run(0.1f);
    r.c.snapshot(s);
    TEST_ASSERT_TRUE(s.heatManual);
    TEST_ASSERT_FLOAT_WITHIN(15, before, s.out.heatPct);  // starts from the PID's demand
    TEST_ASSERT_TRUE(r.send(CommandType::SetHeat, 40));
    r.run(1);
    r.c.snapshot(s);
    TEST_ASSERT_FLOAT_WITHIN(0.01, 40, s.out.heatPct);
    JsonDocument doc;
    json::write(s, doc.to<JsonObject>());
    TEST_ASSERT_TRUE(doc["heatManual"].as<bool>());
    // Back to auto: the first PID output continues from 40 %, no jump.
    TEST_ASSERT_TRUE(r.send(CommandType::HeatMode, 0));
    r.run(0.1f);
    r.c.snapshot(s);
    TEST_ASSERT_FALSE(s.heatManual);
    TEST_ASSERT_FLOAT_WITHIN(5, 40, s.out.heatPct);
    // JSON names
    Command c;
    std::string err;
    JsonDocument a;
    deserializeJson(a, R"({"value":1})");
    TEST_ASSERT_EQUAL(int(json::Parse::Ok), int(json::command("heat_mode", a.as<JsonObjectConst>(), c, err)));
    TEST_ASSERT_EQUAL(int(CommandType::HeatMode), int(c.type));
    TEST_ASSERT_EQUAL(int(json::Parse::Ok), int(json::command("follow", {}, c, err)));
    TEST_ASSERT_EQUAL(int(CommandType::FollowProfile), int(c.type));
    // Not in idle.
    r.send(CommandType::Stop);
    r.send(CommandType::Stop);
    TEST_ASSERT_FALSE(r.send(CommandType::HeatMode, 1));
}

void test_clip_base64_and_wav_check() {
    std::vector<uint8_t> out;
    TEST_ASSERT_TRUE(clip::base64Decode("SGVsbG8=", out));
    TEST_ASSERT_EQUAL(5, int(out.size()));
    TEST_ASSERT_EQUAL('o', out[4]);
    TEST_ASSERT_FALSE(clip::base64Decode("SGV*", out));
    // 44-byte PCM header: 16 kHz mono 16-bit, 4 data bytes.
    uint8_t w[48] = {'R', 'I', 'F', 'F', 40, 0, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ', 16, 0, 0, 0,
                     1, 0, 1, 0, 0x80, 0x3e, 0, 0, 0, 0x7d, 0, 0, 2, 0, 16, 0, 'd', 'a', 't', 'a', 4, 0, 0, 0};
    clip::WavInfo info;
    std::string err;
    TEST_ASSERT_TRUE_MESSAGE(clip::checkWav(w, sizeof w, info, err), err.c_str());
    TEST_ASSERT_EQUAL(16000, int(info.sampleRate));
    TEST_ASSERT_EQUAL(44, int(info.dataOffset));
    w[22] = 2;  // stereo
    TEST_ASSERT_FALSE(clip::checkWav(w, sizeof w, info, err));
    w[22] = 1;
    w[24] = 0x44;  // 44100 Hz
    w[25] = 0xac;
    TEST_ASSERT_FALSE(clip::checkWav(w, sizeof w, info, err));
    TEST_ASSERT_FALSE(clip::checkWav(reinterpret_cast<const uint8_t*>("RIFX"), 4, info, err));
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_curve_interpolates_and_clamps);
    RUN_TEST(test_profile_json_round_trip);
    RUN_TEST(test_profile_validation_rejects_bad_input);
    RUN_TEST(test_full_roast_cycle);
    RUN_TEST(test_heater_never_runs_without_the_drum);
    RUN_TEST(test_over_temperature_faults_and_blocks_reset_until_cool);
    RUN_TEST(test_lost_bean_probe_stops_the_heater);
    RUN_TEST(test_current_with_heater_off_is_a_stuck_heater);
    RUN_TEST(test_two_bean_probes_are_averaged);
    RUN_TEST(test_bean_mode_average_bean1_bean2);
    RUN_TEST(test_bean_mode_falls_back_to_the_other_probe);
    RUN_TEST(test_bean_mode_json_and_log_columns);
    RUN_TEST(test_command_parsing);
    RUN_TEST(test_ktype_matches_nist_table);
    RUN_TEST(test_builtin_profiles_are_valid);
    RUN_TEST(test_stop_then_resume_keeps_clock_and_marks);
    RUN_TEST(test_resume_refused_after_the_window);
    RUN_TEST(test_resume_limit_zero_means_no_limit);
    RUN_TEST(test_estop_turns_everything_off);
    RUN_TEST(test_drop_from_stopped);
    RUN_TEST(test_temp_alert_fires_once);
    RUN_TEST(test_sound_flags);
    RUN_TEST(test_settings_json_round_trip_and_old_files);
    RUN_TEST(test_stop_commands_parse);
    RUN_TEST(test_clip_base64_and_wav_check);
    RUN_TEST(test_live_overrides_during_roast);
    RUN_TEST(test_heat_mode_manual_and_bumpless_back);
    return UNITY_END();
}
