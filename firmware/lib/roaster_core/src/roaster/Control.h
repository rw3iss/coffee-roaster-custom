// Small control helpers: PID, time-proportional output, rate of rise.
#pragma once
#include <array>
#include <cstdint>
#include "Settings.h"

namespace roaster {

// PID with derivative on measurement (no kick on setpoint steps) and clamped integral (no windup).
class Pid {
public:
    void setGains(const PidGains& g) { g_ = g; }
    void reset() { integral_ = 0; havePrev_ = false; }
    // Bumpless start: the next update returns about `output` for this error.
    void preset(float setpoint, float measured, float output, float maxOut = 100);
    // Returns 0..maxOut (%).
    float update(float setpoint, float measured, float dt, float maxOut = 100);

private:
    PidGains g_;
    float integral_ = 0, prev_ = 0;
    bool havePrev_ = false;
};

// Turns a 0..100 % demand into on / off over a fixed window (for zero-cross SSRs and triacs).
class TimeProportional {
public:
    // now: ms. Returns whether the output is on right now.
    bool update(float pct, uint32_t now, float windowSec);

private:
    uint32_t start_ = 0;
    bool started_ = false;
};

// Rate of rise (C per minute) from a least-squares line over the last `kWindow` 1 s samples.
class RateOfRise {
public:
    static constexpr int kWindow = 30;
    void reset() { count_ = 0; head_ = 0; }
    void add(float temp);   // call once per second
    float perMinute() const;

private:
    std::array<float, kWindow> v_{};
    int count_ = 0, head_ = 0;
};

}  // namespace roaster
