#include "buttons.h"

Buttons& Buttons::instance() {
    static Buttons inst;
    return inst;
}

Buttons::Buttons()
    : eventQueue_(nullptr), taskHandle_(nullptr)
    , s1Last_(HIGH), bootLast_(HIGH)
    , s1PressStart_(0), lastClickTime_(0)
    , comboDetected_(false), comboPressStart_(0)
{}

void IRAM_ATTR Buttons::gpio_isr_handler(void* arg) {
    Buttons* self = static_cast<Buttons*>(arg);
    if (self->taskHandle_) {
        BaseType_t high_task_woken = pdFALSE;
        xTaskNotifyFromISR(self->taskHandle_, 1, eSetBits, &high_task_woken);
        if (high_task_woken) portYIELD_FROM_ISR();
    }
}

void Buttons::begin() {
    pinMode(S1_PIN, INPUT_PULLUP);
    pinMode(BOOT_PIN, INPUT_PULLUP);
    s1Last_ = digitalRead(S1_PIN);
    bootLast_ = digitalRead(BOOT_PIN);

    gpio_config_t io_conf = {};
    io_conf.intr_type = GPIO_INTR_ANYEDGE;
    io_conf.mode = GPIO_MODE_INPUT;
    io_conf.pin_bit_mask = (1ULL << S1_PIN) | (1ULL << BOOT_PIN);
    io_conf.pull_up_en = GPIO_PULLUP_ENABLE;
    io_conf.pull_down_en = GPIO_PULLDOWN_DISABLE;
    gpio_config(&io_conf);
    gpio_install_isr_service(0);
    gpio_isr_handler_add((gpio_num_t)S1_PIN, gpio_isr_handler, this);
    gpio_isr_handler_add((gpio_num_t)BOOT_PIN, gpio_isr_handler, this);

    eventQueue_ = xQueueCreate(8, sizeof(Event));

    xTaskCreatePinnedToCore(taskEntry, "button_task", kButtonTaskStack,
                            this, kButtonTaskPriority, &taskHandle_, kButtonTaskCore);
}

void Buttons::taskEntry(void* arg) {
    static_cast<Buttons*>(arg)->pollLoop();
}

void Buttons::pollLoop() {
    constexpr uint32_t kPressedPollMs = 20;
    constexpr uint32_t kIdlePollMs = 250;
    constexpr uint32_t kDoubleClickWindowMs = 400;
    constexpr uint32_t kLongPressMs = LONG_PRESS_MS;

    bool s1Pressing = false;
    bool bootPressing = false;

    for (;;) {
        bool s1Now = digitalRead(S1_PIN) == LOW;
        bool bootNow = digitalRead(BOOT_PIN) == LOW;
        uint32_t now = millis();

        if (s1Now != s1Last_ || bootNow != bootLast_) {
            if (s1Now && !s1Last_) {
                s1PressStart_ = now;
                s1Pressing = true;
            }
            if (bootNow && !bootLast_) {
                bootPressing = true;
            }
            if (!s1Now && s1Last_ && s1Pressing) {
                uint32_t dur = now - s1PressStart_;
                s1PressStart_ = 0;
                s1Pressing = false;
                if (comboDetected_) {
                    comboDetected_ = false;
                } else if (dur >= kLongPressMs) {
                    Event ev = Event::S1LongPress;
                    xQueueSend(eventQueue_, &ev, 0);
                } else if (dur < 500 && !bootNow) {
                    if (now - lastClickTime_ < kDoubleClickWindowMs) {
                        Event ev = Event::S1DoubleClick;
                        xQueueSend(eventQueue_, &ev, 0);
                        lastClickTime_ = 0;
                    } else {
                        lastClickTime_ = now;
                        Event ev = Event::S1Click;
                        xQueueSend(eventQueue_, &ev, 0);
                    }
                }
            }
            if (!bootNow && bootLast_) {
                bootPressing = false;
                if (comboDetected_) comboDetected_ = false;
            }

            if (s1Pressing && bootPressing && !comboDetected_) {
                if (comboPressStart_ == 0) comboPressStart_ = now;
                if (now - comboPressStart_ >= kLongPressMs) {
                    comboDetected_ = true;
                    comboPressStart_ = 0;
                    Event ev = Event::S1BootLongPress;
                    xQueueSend(eventQueue_, &ev, 0);
                }
            }
            if ((!s1Pressing || !bootPressing) && !comboDetected_) {
                comboPressStart_ = 0;
            }
        }

        s1Last_ = s1Now;
        bootLast_ = bootNow;

        uint32_t poll_delay = (s1Now || bootNow) ? kPressedPollMs : kIdlePollMs;
        uint32_t notified = ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(poll_delay));
        (void)notified;
    }
}

Buttons::Event Buttons::popEvent() {
    Event ev = Event::None;
    if (eventQueue_) {
        xQueueReceive(eventQueue_, &ev, 0);
    }
    return ev;
}

bool Buttons::hasEvent() {
    return eventQueue_ && uxQueueMessagesWaiting(eventQueue_) > 0;
}