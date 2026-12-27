#pragma once

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/event_groups.h>

inline constexpr EventBits_t kWifiConnectedBit     = 1U << 0;
inline constexpr EventBits_t kWifiLostBit          = 1U << 1;
inline constexpr EventBits_t kForceRefreshBit      = 1U << 2;
inline constexpr EventBits_t kNtpDailyBit           = 1U << 3;
inline constexpr EventBits_t kSynoPageVisibleBit  = 1U << 4;
inline constexpr EventBits_t kPvePageVisibleBit   = 1U << 5;

bool app_event_group_init();
bool app_event_group_ready();

EventBits_t app_event_group_set_bits(EventBits_t bits);
EventBits_t app_event_group_clear_bits(EventBits_t bits);
EventBits_t app_event_group_wait_bits(EventBits_t bits,
                                      BaseType_t clear_on_exit,
                                      BaseType_t wait_for_all,
                                      TickType_t timeout);