// I2S speaker (LITE rev L3: MAX98357A + 8 ohm speaker). Plays the alarm / beep tone while on.
#pragma once
#include <atomic>
#include <cstdint>

namespace board {

class Speaker {
public:
    bool begin(int bclk, int lrclk, int dout);
    void set(bool on) { on_ = on; }
    void setVolume(uint8_t pct) { volume_ = pct > 100 ? 100 : pct; }

private:
    static void task(void* self);
    void run();
    std::atomic<bool> on_{false};
    std::atomic<uint8_t> volume_{60};
};

}  // namespace board
