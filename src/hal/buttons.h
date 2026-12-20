#pragma once

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#include <driver/gpio.h>

class Buttons {
public:
    static constexpr int S1_PIN = 18;
    static constexpr int BOOT_PIN = 0;
    static constexpr uint32_t LONG_PRESS_MS = 3000;
    static constexpr int kButtonTaskStack = 2048;
    static constexpr UBaseType_t kButtonTaskPriority = 4;
    static constexpr int kButtonTaskCore = 1;

    enum class Event {
        None,
        S1Click,
        S1DoubleClick,
        S1LongPress,
        S1BootLongPress,
    };

    static Buttons& instance();

    void begin();
    Event popEvent();
    bool hasEvent();

private:
    Buttons();
    void pollLoop();
    static void taskEntry(void* arg);
    static void IRAM_ATTR gpio_isr_handler(void* arg);

    QueueHandle_t eventQueue_;
    TaskHandle_t taskHandle_;
    bool s1Last_;
    bool bootLast_;
    uint32_t s1PressStart_;
    uint32_t lastClickTime_;
    bool comboDetected_;
    uint32_t comboPressStart_;
};