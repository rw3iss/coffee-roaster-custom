// Sound clip upload helpers (sound.put): base64 chunks and the WAV header check. Hardware-free (unit-tested).
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace roaster::clip {

constexpr size_t kMaxBytes = 256 * 1024;  // per clip
constexpr size_t kMaxChunk = 2048;        // decoded bytes per sound.put
constexpr uint32_t kMinRate = 8000, kMaxRate = 22050;

// False on a character outside the base64 alphabet (whitespace is skipped).
bool base64Decode(const char* in, std::vector<uint8_t>& out);

struct WavInfo {
    uint32_t sampleRate = 0;
    size_t dataOffset = 0, dataBytes = 0;
};
// The start of a WAV file (first few hundred bytes): RIFF/WAVE, PCM 16-bit mono, 8..22.05 kHz, a data chunk.
bool checkWav(const uint8_t* p, size_t n, WavInfo& info, std::string& err);

}  // namespace roaster::clip
