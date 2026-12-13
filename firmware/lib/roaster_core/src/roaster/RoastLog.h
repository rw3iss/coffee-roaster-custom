// One sample per second from preheat to the end of cooling (about 1 h max). Saved as JSON after the roast.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "Types.h"

namespace roaster {

struct LogSample {
    int16_t t;        // s since the log started (preheat)
    int16_t bt, et;   // C x 10
    int16_t sp;       // C x 10 (0 = none)
    uint8_t heat, fan;
    int16_t b1, b2;   // C x 10 per bean probe (0 = no reading / not fitted)
};

enum class LogEventKind : uint8_t { Stop, EStop, Resume };
const char* logEventName(LogEventKind k);  // "stop", "estop", "resume"

struct LogEvent {
    float t;  // s since the log started (same clock as samples and chargeAt)
    LogEventKind kind;
};

struct RoastLog {
    std::string profileId, profileName;
    std::vector<LogSample> samples;
    float chargeAt = -1;               // s since the log started when the beans went in (< 0: not yet)
    float marks[size_t(Mark::Count)];  // s since charge, < 0 = not marked
    std::vector<LogEvent> events;      // stop / e-stop / resume

    RoastLog() { clear(); }
    void clear();
    static constexpr size_t kMaxSamples = 3600;
    static constexpr size_t kMaxEvents = 32;
};

}  // namespace roaster
