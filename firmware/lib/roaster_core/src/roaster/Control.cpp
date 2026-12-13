#include "Control.h"
#include <algorithm>

namespace roaster {

float Pid::update(float setpoint, float measured, float dt, float maxOut) {
    if (dt <= 0) dt = 0.1f;
    const float err = setpoint - measured;
    const float d = havePrev_ ? (measured - prev_) / dt : 0;
    prev_ = measured;
    havePrev_ = true;
    const float p = g_.kp * err - g_.kd * d;
    // Integrate only while the output is not pinned in the same direction.
    const float trial = integral_ + g_.ki * err * dt;
    const float out = p + trial;
    if ((out < maxOut || err < 0) && (out > 0 || err > 0)) integral_ = std::clamp(trial, -maxOut, maxOut);
    return std::clamp(p + integral_, 0.0f, maxOut);
}

void Pid::preset(float setpoint, float measured, float output, float maxOut) {
    integral_ = std::clamp(output - g_.kp * (setpoint - measured), -maxOut, maxOut);
    prev_ = measured;
    havePrev_ = true;
}

bool TimeProportional::update(float pct, uint32_t now, float windowSec) {
    const uint32_t window = uint32_t(windowSec * 1000);
    if (!started_ || now - start_ >= window) {
        start_ = started_ ? start_ + ((now - start_) / window) * window : now;
        started_ = true;
    }
    const uint32_t onFor = uint32_t(std::clamp(pct, 0.0f, 100.0f) / 100.0f * float(window));
    return now - start_ < onFor;
}

void RateOfRise::add(float temp) {
    v_[size_t(head_)] = temp;
    head_ = (head_ + 1) % kWindow;
    if (count_ < kWindow) ++count_;
}

float RateOfRise::perMinute() const {
    if (count_ < 5) return 0;
    // x = 0..n-1 (seconds, oldest first)
    const int n = count_;
    const int first = (head_ - n + kWindow) % kWindow;
    float sx = 0, sy = 0, sxx = 0, sxy = 0;
    for (int i = 0; i < n; ++i) {
        const float y = v_[size_t((first + i) % kWindow)];
        sx += float(i);
        sy += y;
        sxx += float(i) * float(i);
        sxy += float(i) * y;
    }
    const float den = float(n) * sxx - sx * sx;
    return den == 0 ? 0 : (float(n) * sxy - sx * sy) / den * 60.0f;
}

}  // namespace roaster
