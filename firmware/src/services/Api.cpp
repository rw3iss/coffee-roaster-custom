#include "Api.h"
#include <Arduino.h>
#include <ArduinoJson.h>
#include <cstring>
#include "app/App.h"
#include "board/Pins.h"
#include "roaster/Clip.h"
#include "roaster/Json.h"

namespace services {

using namespace roaster;

namespace {

std::string reply(JsonVariantConst id, bool ok, const char* error, JsonDocument* data) {
    JsonDocument out;
    if (!id.isNull()) out["id"] = id;
    out["ok"] = ok;
    if (error) out["error"] = error;
    if (data) out["data"] = data->as<JsonVariantConst>();
    std::string s;
    serializeJson(out, s);
    return s;
}

void writeHello(JsonObject o) {
    App& app = App::instance();
    const board::Caps& c = app.board().caps();
    o["device"] = "coffee-roaster";
    o["firmware"] = App::kFirmwareVersion;
    o["protocol"] = Api::kProtocolVersion;
    o["board"] = board::kPins.name;
    o["name"] = app.settings().deviceName;
    JsonObject caps = o["caps"].to<JsonObject>();
    JsonArray probes = caps["probes"].to<JsonArray>();
    for (bool p : c.probe) probes.add(p);
    caps["heat2"] = c.heat2;
    caps["master"] = c.master;
    caps["drumSpeed"] = c.drumSpeed;
    caps["coolMotorSpeed"] = c.coolMotorSpeed;
    caps["convection"] = c.convection;
    caps["panel"] = c.panel;
    caps["touch"] = c.touch;
    caps["watchdog"] = c.watchdog;
    caps["speaker"] = c.speaker;
    o["storageUsed"] = app.storage().usedBytes();
    o["storageTotal"] = app.storage().totalBytes();
}

}  // namespace

std::string Api::statusEvent() {
    Snapshot s;
    App::instance().snapshot(s);
    JsonDocument doc;
    doc["event"] = "status";
    json::write(s, doc["data"].to<JsonObject>());
    std::string out;
    serializeJson(doc, out);
    return out;
}

std::string Api::handle(const std::string& line, Link& from) {
    App& app = App::instance();
    JsonDocument req;
    if (deserializeJson(req, line)) return reply(JsonVariantConst(), false, "bad JSON", nullptr);
    JsonVariantConst id = req["id"];
    const char* cmd = req["cmd"];
    if (!cmd) return reply(id, false, "missing \"cmd\"", nullptr);
    JsonObjectConst args = req.as<JsonObjectConst>();
    JsonDocument data;
    std::string why;

    // Roast control
    Command c;
    switch (json::command(cmd, args, c, why)) {
    case json::Parse::Invalid: return reply(id, false, why.c_str(), nullptr);
    case json::Parse::Ok:
        if (!app.command(c, why)) return reply(id, false, why.c_str(), nullptr);
        return reply(id, true, nullptr, nullptr);
    case json::Parse::NotControl: break;
    }

    if (!strcmp(cmd, "hello")) {
        writeHello(data.to<JsonObject>());
    } else if (!strcmp(cmd, "status")) {
        Snapshot s;
        app.snapshot(s);
        json::write(s, data.to<JsonObject>());
    } else if (!strcmp(cmd, "subscribe")) {
        const uint32_t every = req["interval"] | 500;  // ms; 0 = stop
        from.statusEveryMs = every ? std::max<uint32_t>(every, 100) : 0;
    } else if (!strcmp(cmd, "profile.list")) {
        JsonArray a = data["profiles"].to<JsonArray>();
        for (const ProfileInfo& p : app.storage().listProfiles()) {
            JsonObject o = a.add<JsonObject>();
            o["id"] = p.id;
            o["name"] = p.name;
        }
        data["active"] = app.profile().id;
    } else if (!strcmp(cmd, "profile.get")) {
        Profile p;
        const char* pid = req["profileId"];
        if (!pid) p = app.profile();
        else if (!app.storage().loadProfile(pid, p, why)) return reply(id, false, why.c_str(), nullptr);
        json::write(p, data.to<JsonObject>());
    } else if (!strcmp(cmd, "profile.put")) {
        Profile p;
        if (!json::read(req["profile"].as<JsonObjectConst>(), p, why) || !app.storage().saveProfile(p, why))
            return reply(id, false, why.c_str(), nullptr);
        app.profileSaved(p);
    } else if (!strcmp(cmd, "profile.delete")) {
        const char* pid = req["profileId"];
        if (!pid || app.profile().id == pid) return reply(id, false, "cannot delete the active profile", nullptr);
        if (!app.storage().deleteProfile(pid)) return reply(id, false, "no such profile", nullptr);
        app.profilesChanged();
    } else if (!strcmp(cmd, "profile.select")) {
        const char* pid = req["profileId"];
        if (!pid || !app.selectProfile(pid, why)) return reply(id, false, pid ? why.c_str() : "missing profileId", nullptr);
    } else if (!strcmp(cmd, "settings.get")) {
        json::write(app.settings(), data.to<JsonObject>());
    } else if (!strcmp(cmd, "settings.put")) {
        Settings s = app.settings();
        if (!json::read(req["settings"].as<JsonObjectConst>(), s, why) || !app.updateSettings(s, why))
            return reply(id, false, why.c_str(), nullptr);
    } else if (!strcmp(cmd, "log.current")) {
        app.withLog([&](const RoastLog& l) { json::write(l, data.to<JsonObject>()); });
    } else if (!strcmp(cmd, "log.list")) {
        JsonArray a = data["logs"].to<JsonArray>();
        for (const std::string& n : app.storage().listLogs()) a.add(n);
    } else if (!strcmp(cmd, "log.get")) {
        const char* name = req["name"];
        std::string text;
        if (!name || strchr(name, '/') || !app.storage().readFile(std::string("/logs/") + name + ".json", text))
            return reply(id, false, "no such log", nullptr);
        if (deserializeJson(data, text)) return reply(id, false, "log unreadable", nullptr);
    } else if (!strncmp(cmd, "sound.", 6)) {
        const char* sub = cmd + 6;
        if (!strcmp(sub, "list")) {
            JsonArray a = data.to<JsonArray>();
            for (const SoundInfo& si : app.storage().listSounds()) {
                JsonObject o = a.add<JsonObject>();
                o["event"] = soundName(si.event);
                o["bytes"] = si.bytes;
            }
        } else {
            SoundEvent ev;
            if (!soundFromName(req["event"].as<const char*>(), ev)) return reply(id, false, "unknown sound event", nullptr);
            if (!strcmp(sub, "delete")) {
                if (!app.storage().deleteSound(ev)) return reply(id, false, "no clip for that event", nullptr);
            } else if (!strcmp(sub, "test")) {
                if (!app.soundSink()) return reply(id, false, "this board has no speaker", nullptr);
                app.playSound(ev);
            } else if (!strcmp(sub, "put")) {
                std::vector<uint8_t> bytes;
                if (!clip::base64Decode(req["data"] | "", bytes)) return reply(id, false, "data: bad base64", nullptr);
                if (bytes.size() > clip::kMaxChunk) return reply(id, false, "chunk too large (max 2048 bytes)", nullptr);
                const size_t offset = req["offset"] | 0;
                if (!app.storage().writeSoundChunk(ev, offset, bytes.data(), bytes.size(), req["final"] | false, why))
                    return reply(id, false, why.c_str(), nullptr);
                data["received"] = offset + bytes.size();
            } else {
                return reply(id, false, "unknown command", nullptr);
            }
        }
    } else if (!strcmp(cmd, "reboot")) {
        Snapshot s;
        app.snapshot(s);
        if (s.phase != Phase::Idle && s.phase != Phase::Done && s.phase != Phase::Fault)
            return reply(id, false, "stop the roast first", nullptr);
        from.send(reply(id, true, nullptr, nullptr));
        delay(200);
        ESP.restart();
    } else {
        return reply(id, false, "unknown command", nullptr);
    }
    return reply(id, true, nullptr, data.isNull() ? nullptr : &data);
}

}  // namespace services
