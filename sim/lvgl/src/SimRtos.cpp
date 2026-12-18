// Simulated time and the FreeRTOS / Arduino calls built on it (shim/sim_rtos.h, shim/Arduino.h).
// Simulated ms = real ms x speed (x1..x20), frozen while paused. Every firmware task is a std::thread.
#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <mutex>
#include <thread>
#include <vector>
#include "Arduino.h"
#include "Sim.h"

namespace {

using Clock = std::chrono::steady_clock;

struct SimClock {
    std::mutex m;
    double baseSim = 0;
    Clock::time_point baseReal = Clock::now();
    int speed = 1;
    bool paused = false;

    double nowLocked() const {
        if (paused) return baseSim;
        return baseSim + std::chrono::duration<double, std::milli>(Clock::now() - baseReal).count() * speed;
    }
    void rebase() {
        baseSim = nowLocked();
        baseReal = Clock::now();
    }
} gClock;

}  // namespace

namespace sim {

uint32_t nowMs() {
    std::lock_guard<std::mutex> l(gClock.m);
    return uint32_t(gClock.nowLocked());
}
int speed() { return gClock.speed; }
void setSpeed(int x) {
    std::lock_guard<std::mutex> l(gClock.m);
    gClock.rebase();
    gClock.speed = std::clamp(x, 1, 20);
}
void cycleSpeed() {
    static const int kSpeeds[] = {1, 2, 5, 10, 20};
    int next = 1;
    for (int i = 0; i < 5; ++i)
        if (kSpeeds[i] == speed()) next = kSpeeds[(i + 1) % 5];
    setSpeed(next);
}
bool paused() { return gClock.paused; }
void setPaused(bool p) {
    std::lock_guard<std::mutex> l(gClock.m);
    gClock.rebase();
    gClock.paused = p;
}

void sleepMs(uint32_t simMs) {
    const double target = double(nowMs()) + simMs;
    for (;;) {
        double now, realMs;
        {
            std::lock_guard<std::mutex> l(gClock.m);
            now = gClock.nowLocked();
            realMs = gClock.paused ? 10.0 : (target - now) / gClock.speed;
        }
        if (now >= target) return;
        // Short slices, so a speed change or a pause takes effect at once.
        std::this_thread::sleep_for(std::chrono::duration<double, std::milli>(std::clamp(realMs, 0.05, 20.0)));
    }
}

}  // namespace sim

// ------------------------------------------------------------------ Arduino time
uint32_t millis() { return sim::nowMs(); }
uint32_t micros() { return sim::nowMs() * 1000u; }
void delay(uint32_t ms) { sim::sleepMs(ms); }

// ------------------------------------------------------------------ tasks
struct SimTask {
    std::string name;
};

// The UI task's frame delay runs on real time: the windows stay live at any speed and while paused (on
// simulated time a paused clock would stop the UI task, and with it the SDL event loop).
thread_local bool tRealTimeDelays = false;

BaseType_t xTaskCreatePinnedToCore(TaskFunction_t fn, const char* name, uint32_t, void* arg, UBaseType_t,
                                   TaskHandle_t* handle, BaseType_t) {
    auto* t = new SimTask{name ? name : "task"};
    if (handle) *handle = t;
    const bool ui = t->name == "ui";
    std::thread([fn, arg, ui] {
        tRealTimeDelays = ui;
        fn(arg);
    }).detach();
    return pdPASS;
}
BaseType_t xTaskCreate(TaskFunction_t fn, const char* name, uint32_t stack, void* arg, UBaseType_t prio, TaskHandle_t* handle) {
    return xTaskCreatePinnedToCore(fn, name, stack, arg, prio, handle, 0);
}
void vTaskDelay(TickType_t ticks) {
    if (tRealTimeDelays) std::this_thread::sleep_for(std::chrono::milliseconds(std::max<TickType_t>(ticks, 1)));
    else sim::sleepMs(ticks);
}
void vTaskDelayUntil(TickType_t* previousWake, TickType_t increment) {
    *previousWake += increment;
    const int32_t left = int32_t(*previousWake - sim::nowMs());
    if (left > 0) sim::sleepMs(uint32_t(left));
    else if (left < -1000) *previousWake = sim::nowMs();  // fell far behind (paused debugger): no catch-up burst
}
TickType_t xTaskGetTickCount() { return sim::nowMs(); }
uint32_t ulTaskNotifyTake(BaseType_t, TickType_t ticks) {
    sim::sleepMs(ticks == portMAX_DELAY ? 1000 : ticks);
    return 0;
}
void vTaskNotifyGiveFromISR(TaskHandle_t, BaseType_t*) {}

// ------------------------------------------------------------------ mutexes
struct SimMutex {
    std::recursive_mutex m;
};
SemaphoreHandle_t xSemaphoreCreateRecursiveMutex() { return new SimMutex; }
SemaphoreHandle_t xSemaphoreCreateMutex() { return new SimMutex; }
BaseType_t xSemaphoreTakeRecursive(SemaphoreHandle_t m, TickType_t) {
    m->m.lock();
    return pdTRUE;
}
BaseType_t xSemaphoreGiveRecursive(SemaphoreHandle_t m) {
    m->m.unlock();
    return pdTRUE;
}
BaseType_t xSemaphoreTake(SemaphoreHandle_t m, TickType_t t) { return xSemaphoreTakeRecursive(m, t); }
BaseType_t xSemaphoreGive(SemaphoreHandle_t m) { return xSemaphoreGiveRecursive(m); }

void simEnterCritical(portMUX_TYPE* m) {
    static std::mutex create;
    {
        std::lock_guard<std::mutex> l(create);
        if (!m->impl) m->impl = new std::recursive_mutex;
    }
    static_cast<std::recursive_mutex*>(m->impl)->lock();
}
void simExitCritical(portMUX_TYPE* m) { static_cast<std::recursive_mutex*>(m->impl)->unlock(); }

// ------------------------------------------------------------------ queues
struct SimQueue {
    std::mutex m;
    std::condition_variable cv;
    std::deque<std::vector<uint8_t>> items;
    size_t length, itemSize;
};

QueueHandle_t xQueueCreate(UBaseType_t length, UBaseType_t itemSize) {
    auto* q = new SimQueue;
    q->length = length;
    q->itemSize = itemSize;
    return q;
}

namespace {
// Waits for cond under the queue lock; ticks of simulated time (portMAX_DELAY: forever).
template <typename Cond>
bool waitFor(SimQueue* q, std::unique_lock<std::mutex>& l, TickType_t ticks, Cond cond) {
    if (cond()) return true;
    if (ticks == 0) return false;
    const uint32_t until = sim::nowMs() + (ticks == portMAX_DELAY ? 0 : ticks);
    while (!cond()) {
        if (ticks != portMAX_DELAY && int32_t(sim::nowMs() - until) >= 0) return false;
        q->cv.wait_for(l, std::chrono::milliseconds(5));
    }
    return true;
}
}  // namespace

BaseType_t xQueueSend(QueueHandle_t q, const void* item, TickType_t ticks) {
    std::unique_lock<std::mutex> l(q->m);
    if (!waitFor(q, l, ticks, [q] { return q->items.size() < q->length; })) return pdFALSE;
    const auto* p = static_cast<const uint8_t*>(item);
    q->items.emplace_back(p, p + q->itemSize);
    q->cv.notify_all();
    return pdTRUE;
}

BaseType_t xQueueReceive(QueueHandle_t q, void* item, TickType_t ticks) {
    std::unique_lock<std::mutex> l(q->m);
    if (!waitFor(q, l, ticks, [q] { return !q->items.empty(); })) return pdFALSE;
    memcpy(item, q->items.front().data(), q->itemSize);
    q->items.pop_front();
    q->cv.notify_all();
    return pdTRUE;
}

BaseType_t xQueuePeek(QueueHandle_t q, void* item, TickType_t ticks) {
    std::unique_lock<std::mutex> l(q->m);
    if (!waitFor(q, l, ticks, [q] { return !q->items.empty(); })) return pdFALSE;
    memcpy(item, q->items.front().data(), q->itemSize);
    return pdTRUE;
}
