// FreeRTOS on the PC: tasks are threads, mutexes and queues are std:: ones, and every tick is a millisecond of
// SIMULATED time (sim::clock: x1..x20 or paused). Only the calls the firmware uses.
#pragma once
#include <cstddef>
#include <cstdint>

using BaseType_t = int;
using UBaseType_t = unsigned;
using TickType_t = uint32_t;
using TaskFunction_t = void (*)(void*);

#define pdTRUE 1
#define pdFALSE 0
#define pdPASS 1
#define portMAX_DELAY 0xFFFFFFFFu
#define pdMS_TO_TICKS(ms) (TickType_t(ms))
#define portYIELD_FROM_ISR(...) ((void)0)

struct SimTask;
using TaskHandle_t = SimTask*;
BaseType_t xTaskCreatePinnedToCore(TaskFunction_t fn, const char* name, uint32_t stack, void* arg, UBaseType_t prio,
                                   TaskHandle_t* handle, BaseType_t core);
BaseType_t xTaskCreate(TaskFunction_t fn, const char* name, uint32_t stack, void* arg, UBaseType_t prio, TaskHandle_t* handle);
void vTaskDelay(TickType_t ticks);
void vTaskDelayUntil(TickType_t* previousWake, TickType_t increment);
TickType_t xTaskGetTickCount();
uint32_t ulTaskNotifyTake(BaseType_t clear, TickType_t ticks);
void vTaskNotifyGiveFromISR(TaskHandle_t task, BaseType_t* woken);

struct SimMutex;
using SemaphoreHandle_t = SimMutex*;
SemaphoreHandle_t xSemaphoreCreateRecursiveMutex();
SemaphoreHandle_t xSemaphoreCreateMutex();
BaseType_t xSemaphoreTakeRecursive(SemaphoreHandle_t m, TickType_t ticks);
BaseType_t xSemaphoreGiveRecursive(SemaphoreHandle_t m);
BaseType_t xSemaphoreTake(SemaphoreHandle_t m, TickType_t ticks);
BaseType_t xSemaphoreGive(SemaphoreHandle_t m);

struct SimQueue;
using QueueHandle_t = SimQueue*;
QueueHandle_t xQueueCreate(UBaseType_t length, UBaseType_t itemSize);
BaseType_t xQueueSend(QueueHandle_t q, const void* item, TickType_t ticks);
BaseType_t xQueueReceive(QueueHandle_t q, void* item, TickType_t ticks);
BaseType_t xQueuePeek(QueueHandle_t q, void* item, TickType_t ticks);

// Critical sections (spinlocks on the ESP32): a recursive mutex here.
struct portMUX_TYPE {
    void* impl = nullptr;  // created on first use
};
#define portMUX_INITIALIZER_UNLOCKED {}
void simEnterCritical(portMUX_TYPE* m);
void simExitCritical(portMUX_TYPE* m);
#define portENTER_CRITICAL(m) simEnterCritical(m)
#define portEXIT_CRITICAL(m) simExitCritical(m)
