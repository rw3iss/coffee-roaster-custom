// UI watchdog: if the UI thread stops for 3 s (real time), print where every thread is (gdb, when installed)
// so a hang leaves a report instead of only a "not responding" window.
#include <lvgl.h>
#include <sys/prctl.h>
#include <unistd.h>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include "Sim.h"

namespace {
using Clock = std::chrono::steady_clock;
std::atomic<int64_t> gBeat{0};

int64_t nowRealMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count();
}

void report() {
    fprintf(stderr, "\n[sim] the UI thread has not run for 3 s: thread backtraces follow\n");
    fflush(stderr);
    char cmd[160];
    snprintf(cmd, sizeof cmd,
             "gdb -q -batch -p %d -ex 'set debuginfod enabled off' -ex 'thread apply all bt 20' 1>&2 2>/dev/null"
             " || echo '[sim] install gdb for the backtraces' 1>&2",
             int(getpid()));
    if (system(cmd) != 0) fprintf(stderr, "[sim] gdb could not attach\n");
    fflush(stderr);
}
}  // namespace

namespace sim {

void watchdogStart() {
    prctl(PR_SET_PTRACER, PR_SET_PTRACER_ANY, 0, 0, 0);  // let gdb attach to this process (Yama ptrace scope 1)
    gBeat = nowRealMs();
    lv_timer_create([](lv_timer_t*) { gBeat = nowRealMs(); }, 200, nullptr);
    std::thread([] {
        bool reported = false;
        for (;;) {
            std::this_thread::sleep_for(std::chrono::milliseconds(500));
            const bool stuck = nowRealMs() - gBeat.load() > 3000;
            if (stuck && !reported) report();
            reported = stuck;
        }
    }).detach();
}

}  // namespace sim
