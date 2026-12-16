// Simulator stand-in for the few Arduino / FreeRTOS calls the firmware's UI files use.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>

uint32_t millis();  // real time since start

// The UI task (firmware/src/ui/Ui.cpp) runs on the main thread: "creating" it calls it, and each vTaskDelay
// runs the simulated roaster and the other "tasks" (sim/lvgl/src/main.cpp).
using TaskFunction_t = void (*)(void*);
using TickType_t = uint32_t;
#define pdMS_TO_TICKS(ms) (TickType_t(ms))
void vTaskDelay(TickType_t ticks);
int xTaskCreatePinnedToCore(TaskFunction_t fn, const char* name, uint32_t stack, void* arg, unsigned prio,
                            void* handle, int core);
