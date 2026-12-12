#include "Json.h"
#include <cmath>
#include <cstring>

namespace roaster::json {

namespace {

float round1(float v) { return std::round(v * 10) / 10; }
const char* probeName(Probe p) { return p == Probe::Bt ? "bt" : "et"; }

bool readProbe(JsonVariantConst v, Probe& out) {
    if (v.isNull()) return true;
    const char* s = v.as<const char*>();
    if (!s) return false;
    if (std::strcmp(s, "bt") == 0) out = Probe::Bt;
    else if (std::strcmp(s, "et") == 0) out = Probe::Et;
    else return false;
    return true;
}

template <class T>
void readNum(JsonObjectConst o, const char* key, T& out) {
    if (JsonVariantConst v = o[key]; v.is<float>() || v.is<int>()) out = v.as<T>();
}
void readStr(JsonObjectConst o, const char* key, std::string& out) {
    if (const char* s = o[key].as<const char*>()) out = s;
}
void readBool(JsonObjectConst o, const char* key, bool& out) {
    if (o[key].is<bool>()) out = o[key].as<bool>();
}

void writeCurve(const Curve& c, JsonArray a) {
    for (const CurvePoint& p : c.points) {
        JsonArray row = a.add<JsonArray>();
        row.add(round1(p.t));
        row.add(round1(p.v));
    }
}
// [[t, v], ...]
bool readCurve(JsonVariantConst v, Curve& c, std::string& err, const char* name) {
    if (v.isNull()) return true;
    if (!v.is<JsonArrayConst>()) {
        err = std::string(name) + ": expected [[t, value], ...]";
        return false;
    }
    c.points.clear();
    for (JsonVariantConst row : v.as<JsonArrayConst>()) {
        JsonArrayConst r = row.as<JsonArrayConst>();
        if (r.size() != 2) {
            err = std::string(name) + ": each point is [t, value]";
            return false;
        }
        c.points.push_back({r[0].as<float>(), r[1].as<float>()});
    }
    return true;
}

}  // namespace

void write(const Profile& p, JsonObject o) {
    o["id"] = p.id;
    o["name"] = p.name;
    o["notes"] = p.notes;
    o["controlProbe"] = probeName(p.controlProbe);
    JsonObject ph = o["preheat"].to<JsonObject>();
    ph["temp"] = p.preheat.temp;
    ph["probe"] = probeName(p.preheat.probe);
    ph["holdSec"] = p.preheat.holdSec;
    ph["maxSec"] = p.preheat.maxSec;
    ph["fan"] = p.preheat.fan;
    ph["drum"] = p.preheat.drum;
    writeCurve(p.temp, o["temp"].to<JsonArray>());
    writeCurve(p.fan, o["fan"].to<JsonArray>());
    writeCurve(p.drum, o["drum"].to<JsonArray>());
    writeCurve(p.convection, o["convection"].to<JsonArray>());
    JsonObject d = o["drop"].to<JsonObject>();
    d["temp"] = p.drop.temp;
    d["maxSec"] = p.drop.maxSec;
    d["auto"] = p.drop.autoDrop;
    d["ejectSec"] = p.drop.ejectSec;
    JsonObject c = o["cool"].to<JsonObject>();
    c["seconds"] = p.cool.seconds;
    c["untilTemp"] = p.cool.untilTemp;
    c["fan"] = p.cool.fan;
    c["motor"] = p.cool.motor;
}

bool read(JsonObjectConst o, Profile& p, std::string& err) {
    readStr(o, "id", p.id);
    readStr(o, "name", p.name);
    readStr(o, "notes", p.notes);
    if (!readProbe(o["controlProbe"], p.controlProbe)) {
        err = "controlProbe: \"bt\" or \"et\"";
        return false;
    }
    if (JsonObjectConst ph = o["preheat"]; !ph.isNull()) {
        readNum(ph, "temp", p.preheat.temp);
        if (!readProbe(ph["probe"], p.preheat.probe)) {
            err = "preheat.probe: \"bt\" or \"et\"";
            return false;
        }
        readNum(ph, "holdSec", p.preheat.holdSec);
        readNum(ph, "maxSec", p.preheat.maxSec);
        readNum(ph, "fan", p.preheat.fan);
        readNum(ph, "drum", p.preheat.drum);
    }
    if (!readCurve(o["temp"], p.temp, err, "temp") || !readCurve(o["fan"], p.fan, err, "fan") ||
        !readCurve(o["drum"], p.drum, err, "drum") || !readCurve(o["convection"], p.convection, err, "convection"))
        return false;
    if (JsonObjectConst d = o["drop"]; !d.isNull()) {
        readNum(d, "temp", p.drop.temp);
        readNum(d, "maxSec", p.drop.maxSec);
        readBool(d, "auto", p.drop.autoDrop);
        readNum(d, "ejectSec", p.drop.ejectSec);
    }
    if (JsonObjectConst c = o["cool"]; !c.isNull()) {
        readNum(c, "seconds", p.cool.seconds);
        readNum(c, "untilTemp", p.cool.untilTemp);
        readNum(c, "fan", p.cool.fan);
        readNum(c, "motor", p.cool.motor);
    }
    err = p.validate();
    return err.empty();
}

void write(const Settings& s, JsonObject o) {
    o["deviceName"] = s.deviceName;
    o["fahrenheit"] = s.fahrenheit;
    JsonObject pid = o["pid"].to<JsonObject>();
    pid["kp"] = s.pid.kp;
    pid["ki"] = s.pid.ki;
    pid["kd"] = s.pid.kd;
    o["heatWindowSec"] = s.heatWindowSec;
    o["heaterCount"] = s.heaterCount;
    o["beanProbes"] = s.beanProbes;
    o["beanMode"] = beanModeName(s.beanMode);
    o["beanMismatch"] = s.beanMismatch;
    o["maxHeatPct"] = s.maxHeatPct;
    o["maxBt"] = s.maxBt;
    o["maxEt"] = s.maxEt;
    o["currentSensor"] = s.currentSensor;
    o["ctAmpsPerVolt"] = s.ctAmpsPerVolt;
    o["heaterMinAmps"] = s.heaterMinAmps;
    o["heaterOffMaxAmps"] = s.heaterOffMaxAmps;
    o["noEffectSec"] = s.noEffectSec;
    o["noEffectRise"] = s.noEffectRise;
    o["noEffectBelow"] = s.noEffectBelow;
    JsonArray off = o["offset"].to<JsonArray>();
    for (float v : s.offset) off.add(v);
}

bool read(JsonObjectConst o, Settings& s, std::string& err) {
    Settings n = s;
    readStr(o, "deviceName", n.deviceName);
    readBool(o, "fahrenheit", n.fahrenheit);
    if (JsonObjectConst pid = o["pid"]; !pid.isNull()) {
        readNum(pid, "kp", n.pid.kp);
        readNum(pid, "ki", n.pid.ki);
        readNum(pid, "kd", n.pid.kd);
    }
    readNum(o, "heatWindowSec", n.heatWindowSec);
    readNum(o, "heaterCount", n.heaterCount);
    readNum(o, "beanProbes", n.beanProbes);
    if (JsonVariantConst m = o["beanMode"]; !m.isNull() && !beanModeFromName(m.as<const char*>(), n.beanMode)) {
        err = "beanMode: \"average\", \"bean1\" or \"bean2\"";
        return false;
    }
    readNum(o, "beanMismatch", n.beanMismatch);
    readNum(o, "maxHeatPct", n.maxHeatPct);
    readNum(o, "maxBt", n.maxBt);
    readNum(o, "maxEt", n.maxEt);
    readBool(o, "currentSensor", n.currentSensor);
    readNum(o, "ctAmpsPerVolt", n.ctAmpsPerVolt);
    readNum(o, "heaterMinAmps", n.heaterMinAmps);
    readNum(o, "heaterOffMaxAmps", n.heaterOffMaxAmps);
    readNum(o, "noEffectSec", n.noEffectSec);
    readNum(o, "noEffectRise", n.noEffectRise);
    readNum(o, "noEffectBelow", n.noEffectBelow);
    if (JsonArrayConst off = o["offset"]; !off.isNull())
        for (size_t i = 0; i < 3 && i < off.size(); ++i) n.offset[i] = off[i].as<float>();
    err = n.validate();
    if (!err.empty()) return false;
    s = n;
    return true;
}

void write(const Snapshot& s, JsonObject o) {
    o["phase"] = phaseName(s.phase);
    if (s.fault != Fault::None) o["fault"] = faultName(s.fault);
    o["profile"] = s.profileId;
    if (s.in.btOk) o["bt"] = round1(s.in.bt);
    if (s.in.etOk) o["et"] = round1(s.in.et);
    JsonArray probes = o["probes"].to<JsonArray>();
    for (int i = 0; i < kProbeCount; ++i) {
        if (s.in.probeOk[i]) probes.add(round1(s.in.probe[i]));
        else probes.add(nullptr);
    }
    if (s.in.probeOk[kBean1]) o["bean1"] = round1(s.in.probe[kBean1]);
    if (s.beanProbes == 2 && s.in.probeOk[kBean2]) o["bean2"] = round1(s.in.probe[kBean2]);
    if (s.in.probeOk[kEnv]) o["env"] = round1(s.in.probe[kEnv]);
    o["beanProbes"] = s.beanProbes;
    o["beanMode"] = beanModeName(s.beanMode);
    o["ror"] = round1(s.ror);
    if (s.setpoint > 0) o["sp"] = round1(s.setpoint);
    if (s.setpointOffset != 0) o["spOffset"] = round1(s.setpointOffset);
    if (s.in.ampsOk) o["amps"] = round1(s.in.heaterAmps);
    o["roastSec"] = round1(s.roastSec);
    o["phaseSec"] = round1(s.phaseSec);
    JsonObject out = o["out"].to<JsonObject>();
    out["heat"] = round1(s.out.heatPct);
    out["heat1"] = s.out.heat1;
    out["heat2"] = s.out.heat2;
    out["master"] = s.out.master;
    out["drum"] = s.out.drum;
    out["fan"] = s.out.exhaustFan;
    out["convection"] = s.out.convectionFan;
    out["coolMotor"] = s.out.coolMotor;
    out["coolFan"] = s.out.coolFan;
    out["eject"] = s.out.eject;
    out["light"] = s.out.light;
    out["aux"] = s.out.aux;
    out["buzzer"] = s.out.buzzer;
    JsonObject marks = o["marks"].to<JsonObject>();
    for (size_t i = 0; i < size_t(Mark::Count); ++i)
        if (s.marks[i] >= 0) marks[markName(Mark(i))] = round1(s.marks[i]);
    if (s.alarm) o["alarm"] = true;
    if (s.beanSplit) o["beanSplit"] = true;
    if (!s.notice.empty()) o["notice"] = s.notice;
}

void write(const RoastLog& l, JsonObject o) {
    o["profile"] = l.profileId;
    o["profileName"] = l.profileName;
    o["chargeAt"] = l.chargeAt;
    JsonObject marks = o["marks"].to<JsonObject>();
    for (size_t i = 0; i < size_t(Mark::Count); ++i)
        if (l.marks[i] >= 0) marks[markName(Mark(i))] = round1(l.marks[i]);
    o["columns"] = "t,bt,et,sp,heat,fan,b1,b2";
    JsonArray rows = o["samples"].to<JsonArray>();
    for (const LogSample& s : l.samples) {
        JsonArray r = rows.add<JsonArray>();
        r.add(s.t);
        r.add(float(s.bt) / 10);
        r.add(float(s.et) / 10);
        r.add(float(s.sp) / 10);
        r.add(s.heat);
        r.add(s.fan);
        r.add(float(s.b1) / 10);
        r.add(float(s.b2) / 10);
    }
}

Parse command(const char* name, JsonObjectConst args, Command& c, std::string& err) {
    struct Entry {
        const char* name;
        CommandType type;
        bool needsValue;
    };
    static const Entry kTable[] = {
        {"preheat", CommandType::Preheat, false},       {"charge", CommandType::Charge, false},
        {"drop", CommandType::Drop, false},             {"cool", CommandType::Cool, false},
        {"stop", CommandType::Stop, false},             {"reset", CommandType::Reset, false},
        {"mark", CommandType::MarkEvent, false},        {"manual", CommandType::Manual, true},
        {"heat", CommandType::SetHeat, true},           {"fan", CommandType::SetFan, true},
        {"cool_fan", CommandType::SetCoolFan, true},    {"drum", CommandType::SetDrum, true},
        {"cool_motor", CommandType::SetCoolMotor, true},{"eject", CommandType::SetEject, true},
        {"light", CommandType::SetLight, true},         {"convection", CommandType::SetConvection, true},
        {"aux", CommandType::SetAux, true},             {"adjust", CommandType::AdjustSetpoint, true},
        {"silence", CommandType::Silence, false},
    };
    if (!name) return Parse::NotControl;
    for (const Entry& e : kTable) {
        if (std::strcmp(e.name, name) != 0) continue;
        c = Command{};
        c.type = e.type;
        if (e.needsValue) {
            JsonVariantConst v = args["value"];
            if (v.is<bool>()) c.value = v.as<bool>() ? 100 : 0;
            else if (v.is<float>() || v.is<int>()) c.value = v.as<float>();
            else {
                err = std::string(name) + ": needs \"value\"";
                return Parse::Invalid;
            }
        }
        if (e.type == CommandType::MarkEvent && !markFromName(args["event"].as<const char*>(), c.mark)) {
            err = "mark: \"event\" is dry_end, first_crack, first_crack_end or second_crack";
            return Parse::Invalid;
        }
        return Parse::Ok;
    }
    return Parse::NotControl;
}

}  // namespace roaster::json
