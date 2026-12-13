// I2S speaker (LITE rev L3: MAX98357A + 8 ohm speaker). Plays the controller's sound events: an uploaded clip
// (/sounds/<event>.wav: 16-bit PCM, mono, 8..48 kHz) when voice is on and the file exists, else a tone pattern.
// play() only queues; the speaker task reads the file and feeds I2S, so no caller ever blocks.
#pragma once
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <cstdint>
#include "app/SoundSink.h"

namespace board {

class Speaker : public SoundSink {
public:
    bool begin(int bclk, int lrclk, int dout);
    void play(roaster::SoundEvent e, const roaster::SoundSettings& s) override;

private:
    struct Job {
        roaster::SoundEvent event;
        uint8_t volume;
        bool voice;
    };
    static void task(void* self);
    void run();
    bool playClip(const Job& j);
    void playTones(const Job& j);
    bool setRate(uint32_t hz);
    bool interrupted() const;
    void writeSamples(int16_t* buf, size_t n, int32_t gain);
    void flush();

    QueueHandle_t queue_ = nullptr;
    uint32_t rate_ = 0;
};

}  // namespace board
