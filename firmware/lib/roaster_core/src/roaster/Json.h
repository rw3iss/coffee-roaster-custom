// JSON shapes shared with the apps (protocol/PROTOCOL.md, sdk/ts/src/types.ts). ArduinoJson 7 runs on the board
// and on a PC, so these are unit-tested too.
#pragma once
#include <ArduinoJson.h>
#include <string>
#include "Command.h"
#include "Controller.h"
#include "Profile.h"
#include "RoastLog.h"
#include "Settings.h"

namespace roaster::json {

void write(const Profile& p, JsonObject o);
bool read(JsonObjectConst o, Profile& p, std::string& err);  // missing keys keep p's values

void write(const Settings& s, JsonObject o);
bool read(JsonObjectConst o, Settings& s, std::string& err);  // partial updates allowed

void write(const Snapshot& s, JsonObject o);   // the "status" message body
void write(const RoastLog& l, JsonObject o);   // samples as [t, bt, et, sp, heat, fan, b1, b2] rows

enum class Parse { Ok, NotControl, Invalid };
// A control command ("preheat", "heat", "mark", ...) with its arguments.
Parse command(const char* name, JsonObjectConst args, Command& c, std::string& err);

}  // namespace roaster::json
