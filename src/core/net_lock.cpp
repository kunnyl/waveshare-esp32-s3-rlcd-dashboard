#include "net_lock.h"

#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

namespace {
SemaphoreHandle_t s_mutex = nullptr;
}

namespace NetLock {

void init() {
    if (!s_mutex) {
        s_mutex = xSemaphoreCreateRecursiveMutex();
    }
}

void lock() {
    if (!s_mutex) init();
    if (s_mutex) xSemaphoreTakeRecursive(s_mutex, portMAX_DELAY);
}

void unlock() {
    if (s_mutex) xSemaphoreGiveRecursive(s_mutex);
}

Guard::Guard() { lock(); }
Guard::~Guard() { unlock(); }

}
