#include "Clip.h"
#include <cstring>

namespace roaster::clip {

namespace {
int b64(char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+' || c == '-') return 62;
    if (c == '/' || c == '_') return 63;
    return -1;
}
uint32_t le32(const uint8_t* p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24; }
uint16_t le16(const uint8_t* p) { return uint16_t(p[0] | p[1] << 8); }
}  // namespace

bool base64Decode(const char* in, std::vector<uint8_t>& out) {
    out.clear();
    if (!in) return false;
    uint32_t acc = 0;
    int bits = 0;
    for (const char* c = in; *c; ++c) {
        if (*c == '=') break;
        if (*c == ' ' || *c == '\n' || *c == '\r' || *c == '\t') continue;
        const int v = b64(*c);
        if (v < 0) return false;
        acc = (acc << 6) | uint32_t(v);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back(uint8_t(acc >> bits));
        }
    }
    return true;
}

bool checkWav(const uint8_t* p, size_t n, WavInfo& info, std::string& err) {
    if (n < 12 || std::memcmp(p, "RIFF", 4) != 0 || std::memcmp(p + 8, "WAVE", 4) != 0) {
        err = "not a WAV file";
        return false;
    }
    bool fmt = false;
    for (size_t at = 12; at + 8 <= n;) {
        const uint32_t size = le32(p + at + 4);
        if (std::memcmp(p + at, "fmt ", 4) == 0) {
            if (at + 8 + 16 > n || size < 16) break;
            const uint8_t* f = p + at + 8;
            if (le16(f) != 1 || le16(f + 2) != 1 || le16(f + 14) != 16) {
                err = "WAV must be PCM 16-bit mono";
                return false;
            }
            info.sampleRate = le32(f + 4);
            if (info.sampleRate < kMinRate || info.sampleRate > kMaxRate) {
                err = "WAV sample rate must be 8000..22050 Hz";
                return false;
            }
            fmt = true;
        } else if (std::memcmp(p + at, "data", 4) == 0) {
            if (!fmt) break;
            info.dataOffset = at + 8;
            info.dataBytes = size;
            return true;
        }
        at += 8 + size + (size & 1);
    }
    err = fmt ? "WAV has no data chunk" : "WAV has no fmt chunk";
    return false;
}

}  // namespace roaster::clip
