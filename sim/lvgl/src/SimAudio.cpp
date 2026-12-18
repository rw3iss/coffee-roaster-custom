// I2S speaker on the PC (shim/ESP_I2S.h): the firmware's speaker task (board/Speaker.cpp, unchanged) plays its
// tone patterns and uploaded WAV clips through SDL2 audio. --mute or --headless: silent, same timing.
#include <ESP_I2S.h>
#include <SDL2/SDL.h>
#include <chrono>
#include <thread>
#include "Sim.h"

namespace {
bool open(uint32_t rate, uint32_t& dev) {
    if (dev) {
        while (SDL_GetQueuedAudioSize(dev) > 0) SDL_Delay(2);  // let the last sound finish
        SDL_CloseAudioDevice(dev);
        dev = 0;
    }
    if (sim::options().mute) return true;
    static bool inited = false;
    if (!inited) {
        if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
            sim::log("no sound output (%s): speaker muted", SDL_GetError());
            sim::options().mute = true;
            return true;
        }
        inited = true;
    }
    SDL_AudioSpec want = {}, have = {};
    want.freq = int(rate);
    want.format = AUDIO_S16SYS;
    want.channels = 1;
    want.samples = 512;
    dev = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
    if (!dev) {
        sim::log("no sound output (%s): speaker muted", SDL_GetError());
        sim::options().mute = true;
        return true;
    }
    SDL_PauseAudioDevice(dev, 0);
    return true;
}
}  // namespace

bool I2SClass::begin(i2s_mode_t, uint32_t rate, i2s_data_bit_width_t, i2s_slot_mode_t) {
    rate_ = rate;
    return open(rate, dev_);
}

bool I2SClass::configureTX(uint32_t rate, i2s_data_bit_width_t, i2s_slot_mode_t) {
    if (rate == rate_) return true;
    rate_ = rate;
    return open(rate, dev_);
}

size_t I2SClass::write(const uint8_t* data, size_t bytes) {
    if (!dev_ || sim::options().mute) {  // keep the pace without a device
        std::this_thread::sleep_for(std::chrono::microseconds(uint64_t(bytes / 2) * 1000000 / (rate_ ? rate_ : 16000)));
        return bytes;
    }
    SDL_QueueAudio(dev_, data, uint32_t(bytes));
    const uint32_t ahead = rate_ * 2 / 16;  // keep about 60 ms queued, like the DMA buffers
    while (SDL_GetQueuedAudioSize(dev_) > ahead) SDL_Delay(2);
    return bytes;
}
