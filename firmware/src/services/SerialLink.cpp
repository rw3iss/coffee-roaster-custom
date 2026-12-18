#include "SerialLink.h"
#include <Arduino.h>
#include "Api.h"
#include "app/App.h"

namespace services {

using namespace roaster;

void SerialLink::begin() { Serial.begin(115200); }

bool SerialLink::connected() const {
#if defined(ROASTER_WOKWI)
    return true;  // Wokwi's USB serial does not report a connected host
#else
    return bool(Serial);
#endif
}

void SerialLink::send(const std::string& line) {
    if (!connected()) return;
    Serial.write(reinterpret_cast<const uint8_t*>(line.data()), line.size());
    Serial.write('\n');
}

void SerialLink::poll() {
    while (Serial.available()) {
        const char ch = char(Serial.read());
        if (ch == '\n' || ch == '\r') {
            if (!buf_.empty()) handleLine(buf_);
            buf_.clear();
        } else if (buf_.size() < 16384) {
            buf_ += ch;
        }
    }
}

void SerialLink::handleLine(const std::string& line) {
    if (line[0] == '{') {
        const std::string out = Api::handle(line, *this);
        if (!out.empty()) send(out);
    } else {
        handleTc4(line);
    }
}

// Artisan "TC4": READ -> "ambient,ET,BT,heat,fan"; OT1;n heater %, IO3;n fan % (manual mode only).
void SerialLink::handleTc4(const std::string& line) {
    App& app = App::instance();
    if (line.rfind("READ", 0) == 0) {
        Snapshot s;
        app.snapshot(s);
        char out[96];
        snprintf(out, sizeof out, "%.1f,%.1f,%.1f,%.0f,%u", s.in.boardTemp, s.in.etOk ? s.in.et : 0.0f,
                 s.in.btOk ? s.in.bt : 0.0f, s.out.heatPct, unsigned(s.out.exhaustFan));
        send(out);
        return;
    }
    if (line.rfind("CHAN", 0) == 0) {
        send("#");
        return;
    }
    Command c;
    if (line.rfind("OT1;", 0) == 0) c.type = CommandType::SetHeat;
    else if (line.rfind("IO3;", 0) == 0) c.type = CommandType::SetFan;
    else return;  // UNITS, FILT, ...: nothing to do (always Celsius)
    c.value = float(atof(line.c_str() + 4));
    std::string why;
    app.command(c, why);
}

}  // namespace services
