// Task watchdog: nothing to watch on the PC.
#pragma once
inline int esp_task_wdt_add(void*) { return 0; }
inline int esp_task_wdt_reset() { return 0; }
