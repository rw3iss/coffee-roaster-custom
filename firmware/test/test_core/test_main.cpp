// Roast logic tests on the PC: pio test -e native
#include <unity.h>
#include <cmath>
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
    return UNITY_END();
}
