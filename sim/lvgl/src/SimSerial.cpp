// The USB serial port (shim/Arduino.h Serial) as a pseudo-terminal: Artisan, a terminal (picocom, screen) or a
// script opens /dev/pts/N (also linked as /tmp/roaster-sim-usb) the way it opens the real board's port.
#include <fcntl.h>
#include <poll.h>
#include <sys/stat.h>
#include <termios.h>
#include <unistd.h>
#include <cerrno>
#include <cstdlib>
#include <string>
#include "Arduino.h"
#include "Sim.h"

SimSerial Serial;

namespace {
int gMaster = -1;
int gPeek = -1;  // one byte read by available()
constexpr const char* kLink = "/tmp/roaster-sim-usb";
}  // namespace

void SimSerial::begin(unsigned long) {
    if (gMaster >= 0) return;
    gMaster = posix_openpt(O_RDWR | O_NOCTTY | O_NONBLOCK);
    if (gMaster < 0 || grantpt(gMaster) || unlockpt(gMaster)) {
        sim::log("USB serial: no pseudo-terminal (%d)", errno);
        gMaster = -1;
        return;
    }
    termios t;
    if (tcgetattr(gMaster, &t) == 0) {
        cfmakeraw(&t);  // no echo, no line editing: bytes as they are
        tcsetattr(gMaster, TCSANOW, &t);
    }
    const char* name = ptsname(gMaster);
    struct stat st;
    if (lstat(kLink, &st) == 0 && S_ISLNK(st.st_mode)) unlink(kLink);  // only ever replace our own link
    const bool linked = name && symlink(name, kLink) == 0;
    sim::log("USB serial: %s%s%s (Artisan: TC4 device on this port; any terminal: JSON lines)", name ? name : "?",
             linked ? " = " : "", linked ? kLink : "");
}

// The slave side is open when the master does not report a hang-up.
SimSerial::operator bool() const {
    if (gMaster < 0) return false;
    pollfd p{gMaster, POLLIN, 0};
    poll(&p, 1, 0);
    return !(p.revents & POLLHUP);
}

int SimSerial::available() {
    if (gMaster < 0) return 0;
    if (gPeek >= 0) return 1;
    uint8_t c;
    if (::read(gMaster, &c, 1) == 1) {
        gPeek = c;
        return 1;
    }
    return 0;
}

int SimSerial::read() {
    if (!available()) return -1;
    const int c = gPeek;
    gPeek = -1;
    return c;
}

size_t SimSerial::write(const uint8_t* data, size_t n) {
    if (gMaster < 0) return 0;
    size_t done = 0;
    while (done < n) {
        const ssize_t w = ::write(gMaster, data + done, n - done);
        if (w <= 0) break;  // nobody reading and the buffer is full: drop, like a USB host that went away
        done += size_t(w);
    }
    return done;
}
