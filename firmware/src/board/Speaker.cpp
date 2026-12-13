#include "Speaker.h"
#include <Arduino.h>
#include <ESP_I2S.h>
#include <LittleFS.h>
#include <cmath>
#include <string>

namespace board {

using roaster::SoundEvent;

namespace {
constexpr uint32_t kToneRate = 16000;
constexpr size_t kFrames = 256;           // samples per I2S write
constexpr size_t kMaxClipBytes = 256 * 1024;
I2SClass gI2s;

struct Tone {
    uint16_t hz;  // 0 = silence
    uint16_t ms;
};

// Tone patterns when there is no clip. Short, distinct, and loud enough over the fans.
const Tone kBeep[] = {{2000, 120}};
const Tone kPreheatDone[] = {{1600, 150}, {0, 100}, {2000, 150}, {0, 100}, {2400, 250}};
const Tone kDropReady[] = {{2200, 180}, {0, 120}, {2200, 180}, {0, 120}, {2200, 180}};
const Tone kRoastEnd[] = {{2400, 200}, {2000, 200}, {1600, 400}};
const Tone kAlert1[] = {{2600, 120}};
const Tone kAlert2[] = {{2600, 120}, {0, 90}, {2600, 120}};
const Tone kAlert3[] = {{2600, 120}, {0, 90}, {2600, 120}, {0, 90}, {2600, 120}};
const Tone kStopped[] = {{1800, 160}, {1200, 260}};
const Tone kResumed[] = {{1200, 160}, {1800, 260}};
const Tone kEStop[] = {{2800, 90}, {0, 60}, {2800, 90}, {0, 60}, {2800, 90}, {0, 60}, {2800, 90}, {0, 60}, {2800, 90}};
const Tone kFault[] = {{900, 300}, {600, 300}, {900, 300}, {600, 300}, {900, 300}, {600, 500}};

struct Pattern {
    const Tone* tones;
    size_t count;
};
template <size_t N>
constexpr Pattern pat(const Tone (&t)[N]) {
    return {t, N};
}

Pattern patternFor(SoundEvent e) {
    switch (e) {
    case SoundEvent::PreheatDone: return pat(kPreheatDone);
    case SoundEvent::DropReady: return pat(kDropReady);
    case SoundEvent::RoastEnd: return pat(kRoastEnd);
    case SoundEvent::Alert1: return pat(kAlert1);
    case SoundEvent::Alert2: return pat(kAlert2);
    case SoundEvent::Alert3: return pat(kAlert3);
    case SoundEvent::Stopped: return pat(kStopped);
    case SoundEvent::Resumed: return pat(kResumed);
    case SoundEvent::EStop: return pat(kEStop);
    case SoundEvent::Fault: return pat(kFault);
    default: return pat(kBeep);
    }
}

uint16_t le16(const uint8_t* p) { return uint16_t(p[0] | (p[1] << 8)); }
uint32_t le32(const uint8_t* p) { return uint32_t(p[0] | (p[1] << 8) | (p[2] << 16) | (uint32_t(p[3]) << 24)); }

// Perceived loudness is roughly quadratic: 50 % volume = a quarter of full scale. Q15 gain.
int32_t gainFor(uint8_t volume) { return int32_t(volume) * volume * 32767 / 10000; }
}  // namespace

bool Speaker::begin(int bclk, int lrclk, int dout) {
    if (bclk < 0 || lrclk < 0 || dout < 0) return false;
    gI2s.setPins(bclk, lrclk, dout);
    if (!gI2s.begin(I2S_MODE_STD, kToneRate, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO)) return false;
    rate_ = kToneRate;
    queue_ = xQueueCreate(8, sizeof(Job));
    xTaskCreatePinnedToCore(task, "speaker", 4096, this, 1, nullptr, 0);
    flush();
    return true;
}

void Speaker::play(SoundEvent e, const roaster::SoundSettings& s) {
    if (!queue_ || e == SoundEvent::None) return;
    const Job j{e, uint8_t(s.volume < 0 ? 0 : s.volume > 100 ? 100 : s.volume), s.voice};
    xQueueSend(queue_, &j, 0);  // full queue: drop
}

void Speaker::task(void* self) { static_cast<Speaker*>(self)->run(); }

void Speaker::run() {
    Job j;
    for (;;) {
        if (xQueueReceive(queue_, &j, portMAX_DELAY) != pdTRUE) continue;
        if (j.volume == 0) continue;
        if (!(j.voice && playClip(j))) playTones(j);
        flush();
    }
}

// A newer sound waits: stop this one early (the newest event matters most), except for a plain beep.
bool Speaker::interrupted() const {
    Job next;
    return xQueuePeek(queue_, &next, 0) == pdTRUE && next.event != SoundEvent::Beep;
}

bool Speaker::setRate(uint32_t hz) {
    if (hz == rate_) return true;
    if (!gI2s.configureTX(hz, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO)) return false;
    rate_ = hz;
    return true;
}

void Speaker::writeSamples(int16_t* buf, size_t n, int32_t gain) {
    for (size_t i = 0; i < n; ++i) buf[i] = int16_t((int32_t(buf[i]) * gain) >> 15);
    gI2s.write(reinterpret_cast<uint8_t*>(buf), n * sizeof(int16_t));  // blocks on DMA: paces the task
}

void Speaker::flush() {
    int16_t zero[kFrames] = {};
    for (int i = 0; i < 4; ++i) gI2s.write(reinterpret_cast<uint8_t*>(zero), sizeof(zero));
}

bool Speaker::playClip(const Job& j) {
    const std::string path = std::string("/sounds/") + roaster::soundName(j.event) + ".wav";
    if (!LittleFS.exists(path.c_str())) return false;
    File f = LittleFS.open(path.c_str(), "r");
    if (!f || f.size() > kMaxClipBytes + 1024) return false;

    uint8_t h[16];
    if (f.read(h, 12) != 12 || memcmp(h, "RIFF", 4) || memcmp(h + 8, "WAVE", 4)) return false;
    uint32_t rate = 0, dataLen = 0;
    uint16_t channels = 0, bits = 0;
    for (;;) {  // walk the chunks to "fmt " and "data"
        if (f.read(h, 8) != 8) return false;
        const uint32_t len = le32(h + 4);
        if (!memcmp(h, "fmt ", 4)) {
            uint8_t fmt[16];
            if (len < 16 || f.read(fmt, 16) != 16) return false;
            if (le16(fmt) != 1) return false;  // PCM only
            channels = le16(fmt + 2);
            rate = le32(fmt + 4);
            bits = le16(fmt + 14);
            if (!f.seek(f.position() + (len - 16) + (len & 1))) return false;
        } else if (!memcmp(h, "data", 4)) {
            dataLen = len;
            break;
        } else if (!f.seek(f.position() + len + (len & 1))) {
            return false;
        }
    }
    if (bits != 16 || channels < 1 || channels > 2 || rate < 8000 || rate > 48000 || !setRate(rate)) return false;

    const int32_t gain = gainFor(j.volume);
    int16_t buf[kFrames * 2];
    uint32_t left = std::min<uint32_t>(dataLen, f.size() - f.position());
    while (left >= 2u * channels && !interrupted()) {
        const size_t want = std::min<size_t>(left, sizeof(buf)) / (2u * channels) * (2u * channels);
        const size_t got = f.read(reinterpret_cast<uint8_t*>(buf), want);
        if (got < 2u * channels) break;
        left -= got;
        size_t n = got / 2;
        if (channels == 2) {  // mix down to mono
            n /= 2;
            for (size_t i = 0; i < n; ++i) buf[i] = int16_t((int32_t(buf[2 * i]) + buf[2 * i + 1]) / 2);
        }
        writeSamples(buf, n, gain);
    }
    return true;
}

void Speaker::playTones(const Job& j) {
    setRate(kToneRate);
    const Pattern p = patternFor(j.event);
    const int32_t gain = gainFor(j.volume);
    constexpr size_t kRamp = kToneRate / 500;  // 2 ms fade in / out: no clicks
    int16_t buf[kFrames];
    for (size_t t = 0; t < p.count && !interrupted(); ++t) {
        const Tone& tone = p.tones[t];
        const size_t total = size_t(kToneRate) * tone.ms / 1000;
        const float step = 2.0f * float(M_PI) * tone.hz / kToneRate;
        float phase = 0;
        for (size_t done = 0; done < total;) {
            const size_t n = std::min(kFrames, total - done);
            for (size_t i = 0; i < n; ++i, ++done) {
                float env = 1;
                if (done < kRamp) env = float(done) / kRamp;
                else if (total - done < kRamp) env = float(total - done) / kRamp;
                buf[i] = tone.hz ? int16_t(32000.0f * env * sinf(phase)) : 0;
                phase += step;
                if (phase > 2.0f * float(M_PI)) phase -= 2.0f * float(M_PI);
            }
            writeSamples(buf, n, gain);
        }
    }
}

}  // namespace board
