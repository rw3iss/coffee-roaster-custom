// Shared buses: the control task and the UI task both use I2C, and on the LITE board the display and the ADS1118
// share one SPI bus. Hold the lock for every transfer.
#pragma once
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

namespace board {

class BusLock {
public:
    explicit BusLock(SemaphoreHandle_t m) : m_(m) { xSemaphoreTakeRecursive(m_, portMAX_DELAY); }
    ~BusLock() { xSemaphoreGiveRecursive(m_); }
    BusLock(const BusLock&) = delete;
    BusLock& operator=(const BusLock&) = delete;

private:
    SemaphoreHandle_t m_;
};

SemaphoreHandle_t i2cMutex();
SemaphoreHandle_t spiMutex();

}  // namespace board
