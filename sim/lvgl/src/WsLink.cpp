#include "WsLink.h"
#include <arpa/inet.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <unistd.h>
#include <algorithm>
#include <cstring>
#include <thread>
#include "Sim.h"
#include "services/Api.h"

namespace sim {

namespace {

// SHA-1 (RFC 3174), only for the WebSocket handshake.
std::string sha1(const std::string& msg) {
    uint32_t h[5] = {0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0};
    std::string m = msg;
    const uint64_t bits = uint64_t(msg.size()) * 8;
    m += char(0x80);
    while (m.size() % 64 != 56) m += char(0);
    for (int i = 7; i >= 0; --i) m += char(bits >> (8 * i));
    auto rol = [](uint32_t x, int n) { return (x << n) | (x >> (32 - n)); };
    for (size_t off = 0; off < m.size(); off += 64) {
        uint32_t w[80];
        for (int i = 0; i < 16; ++i)
            w[i] = uint32_t(uint8_t(m[off + 4 * i])) << 24 | uint32_t(uint8_t(m[off + 4 * i + 1])) << 16 |
                   uint32_t(uint8_t(m[off + 4 * i + 2])) << 8 | uint32_t(uint8_t(m[off + 4 * i + 3]));
        for (int i = 16; i < 80; ++i) w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
        uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
        for (int i = 0; i < 80; ++i) {
            uint32_t f, k;
            if (i < 20) f = (b & c) | (~b & d), k = 0x5A827999;
            else if (i < 40) f = b ^ c ^ d, k = 0x6ED9EBA1;
            else if (i < 60) f = (b & c) | (b & d) | (c & d), k = 0x8F1BBCDC;
            else f = b ^ c ^ d, k = 0xCA62C1D6;
            const uint32_t t = rol(a, 5) + f + e + k + w[i];
            e = d, d = c, c = rol(b, 30), b = a, a = t;
        }
        h[0] += a, h[1] += b, h[2] += c, h[3] += d, h[4] += e;
    }
    std::string out;
    for (uint32_t x : h)
        for (int i = 3; i >= 0; --i) out += char(x >> (8 * i));
    return out;
}

std::string base64(const std::string& in) {
    static const char* k = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    size_t i = 0;
    for (; i + 2 < in.size(); i += 3) {
        const uint32_t v = uint32_t(uint8_t(in[i])) << 16 | uint32_t(uint8_t(in[i + 1])) << 8 | uint8_t(in[i + 2]);
        out += k[v >> 18], out += k[(v >> 12) & 63], out += k[(v >> 6) & 63], out += k[v & 63];
    }
    if (i + 1 == in.size()) {
        const uint32_t v = uint32_t(uint8_t(in[i])) << 16;
        out += k[v >> 18], out += k[(v >> 12) & 63], out += "==";
    } else if (i + 2 == in.size()) {
        const uint32_t v = uint32_t(uint8_t(in[i])) << 16 | uint32_t(uint8_t(in[i + 1])) << 8;
        out += k[v >> 18], out += k[(v >> 12) & 63], out += k[(v >> 6) & 63], out += '=';
    }
    return out;
}

bool readAll(int fd, void* buf, size_t n) {
    auto* p = static_cast<uint8_t*>(buf);
    while (n) {
        const ssize_t r = ::recv(fd, p, n, 0);
        if (r <= 0) return false;
        p += r, n -= size_t(r);
    }
    return true;
}

bool writeAll(int fd, const void* buf, size_t n) {
    const auto* p = static_cast<const uint8_t*>(buf);
    while (n) {
        const ssize_t w = ::send(fd, p, n, MSG_NOSIGNAL);
        if (w <= 0) return false;
        p += w, n -= size_t(w);
    }
    return true;
}

std::string frame(uint8_t opcode, const std::string& payload) {
    std::string f;
    f += char(0x80 | opcode);
    if (payload.size() < 126) {
        f += char(payload.size());
    } else if (payload.size() < 65536) {
        f += char(126), f += char(payload.size() >> 8), f += char(payload.size());
    } else {
        f += char(127);
        for (int i = 7; i >= 0; --i) f += char(uint64_t(payload.size()) >> (8 * i));
    }
    return f + payload;
}

}  // namespace

void WsLink::begin() {
    if (port_ <= 0) return;
    std::thread([this] { acceptLoop(); }).detach();
}

void WsLink::acceptLoop() {
    const int srv = socket(AF_INET, SOCK_STREAM, 0);
    const int one = 1;
    setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    sockaddr_in a = {};
    a.sin_family = AF_INET;
    a.sin_port = htons(uint16_t(port_));
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);  // this PC only
    if (bind(srv, reinterpret_cast<sockaddr*>(&a), sizeof a) || listen(srv, 4)) {
        log("WebSocket link: port %d is busy (--ws-port N to change, 0 = off)", port_);
        close(srv);
        return;
    }
    log("WebSocket link: ws://127.0.0.1:%d (web app: Connect > Simulator on this PC)", port_);
    for (;;) {
        const int fd = accept(srv, nullptr, nullptr);
        if (fd < 0) continue;
        setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
        std::thread([this, fd] { clientLoop(fd); }).detach();
    }
}

void WsLink::clientLoop(int fd) {
    // Handshake: read the HTTP upgrade request, answer with the accept key.
    std::string req;
    char c;
    while (req.size() < 8192 && req.find("\r\n\r\n") == std::string::npos && ::recv(fd, &c, 1, 0) == 1) req += c;
    std::string key;
    for (const char* name : {"Sec-WebSocket-Key:", "sec-websocket-key:"}) {
        const size_t at = req.find(name);
        if (at == std::string::npos) continue;
        const size_t start = req.find_first_not_of(' ', at + strlen(name));
        key = req.substr(start, req.find("\r\n", start) - start);
    }
    if (key.empty()) {
        const char* bad = "HTTP/1.1 400 Bad Request\r\nContent-Length: 0\r\n\r\n";
        writeAll(fd, bad, strlen(bad));
        close(fd);
        return;
    }
    const std::string accept = base64(sha1(key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"));
    const std::string resp = "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                             "Sec-WebSocket-Accept: " + accept + "\r\n\r\n";
    if (!writeAll(fd, resp.data(), resp.size())) {
        close(fd);
        return;
    }
    {
        std::lock_guard<std::mutex> l(m_);
        fds_.push_back(fd);
        ++clients_;
    }
    log("WebSocket link: app connected");

    std::string message;
    for (;;) {
        uint8_t h[2];
        if (!readAll(fd, h, 2)) break;
        const uint8_t op = h[0] & 0x0F;
        uint64_t len = h[1] & 0x7F;
        if (len == 126) {
            uint8_t x[2];
            if (!readAll(fd, x, 2)) break;
            len = uint64_t(x[0]) << 8 | x[1];
        } else if (len == 127) {
            uint8_t x[8];
            if (!readAll(fd, x, 8)) break;
            len = 0;
            for (uint8_t b : x) len = len << 8 | b;
        }
        if (len > (1u << 20)) break;
        uint8_t mask[4] = {0, 0, 0, 0};
        if ((h[1] & 0x80) && !readAll(fd, mask, 4)) break;
        std::string payload(size_t(len), '\0');
        if (len && !readAll(fd, payload.data(), size_t(len))) break;
        for (size_t i = 0; i < payload.size(); ++i) payload[i] = char(payload[i] ^ mask[i % 4]);

        if (op == 0x8) break;  // close
        if (op == 0x9) {       // ping
            const std::string pong = frame(0xA, payload);
            std::lock_guard<std::mutex> l(m_);
            writeAll(fd, pong.data(), pong.size());
            continue;
        }
        if (op == 0x1 || op == 0x0) message += payload;
        if (!(h[0] & 0x80)) continue;  // more fragments follow
        // One message may hold several lines.
        std::lock_guard<std::mutex> l(m_);
        size_t start = 0;
        for (size_t nl; (nl = message.find('\n', start)) != std::string::npos; start = nl + 1)
            if (nl > start) inbox_.push_back(message.substr(start, nl - start));
        if (start < message.size()) inbox_.push_back(message.substr(start));
        message.clear();
    }
    {
        std::lock_guard<std::mutex> l(m_);
        fds_.erase(std::remove(fds_.begin(), fds_.end(), fd), fds_.end());
        --clients_;
    }
    close(fd);
    log("WebSocket link: app disconnected");
}

void WsLink::poll() {
    std::vector<std::string> lines;
    {
        std::lock_guard<std::mutex> l(m_);
        lines.swap(inbox_);
    }
    for (const std::string& line : lines) {
        if (line.empty() || line[0] != '{') continue;
        const std::string out = services::Api::handle(line, *this);
        if (!out.empty()) send(out);
    }
}

void WsLink::send(const std::string& line) {
    const std::string f = frame(0x1, line);
    std::lock_guard<std::mutex> l(m_);
    for (int fd : fds_) writeAll(fd, f.data(), f.size());
}

}  // namespace sim
