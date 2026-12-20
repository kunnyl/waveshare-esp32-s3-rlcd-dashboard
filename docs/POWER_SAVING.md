# Dashboard 省电策略

> 版本 v1.0 · 最后更新 2026-12-17 · 基于参考项目 wickenzh 完整对齐

---

## 电流画像

| 状态 | 估算电流 | 最大贡献者 |
|------|---------|-----------|
| **WiFi 射频常连** | 150~250mA | WiFi 芯片 |
| **WiFi 断电 + 全屏刷 RLCD** | 50~80mA | RLCD SPI 传输 + CPU |
| **WiFi 断电 + RLCD 局部刷** | 25~40mA | CPU 空转 |
| **Light Sleep** | ~10μA | 待机（RAM 保持） |

---

## 已实现 ✅

### P1: WiFi fetch 完自动断电（最大杀招）

**根因**：WiFi STA 模式下射频一直开，耗电 150~250mA。天气 fetch 只需 ~30s，其余 29.5min 纯浪费。

**实现**（`src/core/system_tasks.cpp` weather_task）：
```cpp
// fetch 前：如果 WiFi 关着，先 connect
if (!wifi->isConnected()) {
    wifi->connect(15000);
}
// ... fetch ...
// fetch 完：调 disconnect() → WiFi.mode(WIFI_OFF)
wifi->disconnect();
```

**disconnect() 内部**（`src/hal/wifi_mgr.cpp`）：
```cpp
void WifiMgr::disconnect() {
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);   // ← 射频真正断电
    connected_ = false;
}
```

**代价**：每次 fetch 要重连 WiFi（2~5s），但 fetch 间隔 30min，用户感知不强。

**对齐参考项目**：参考项目用了更复杂的引用计数锁 `acquire_network_awake_lock() / release_network_awake_lock()`，支持 OTA/配网/Xiaozhi 对话期间保持 WiFi。我们现阶段 fetch-only 场景不需要锁机制，直接 disconnect 更简单。

---

### P2: RLCD 局部刷新（SPI 量减 75%）

**根因**：LVGL 默认全屏 flush 400×300=120,000 像素 → RLCD_Display() 推 15KB SPI 数据。但 clock 页每秒只变时间那几个数字（~50px 宽），其余 350px 是重复传输。

**实现**（`src/hal/display.cpp` flush_callback）：

```cpp
// 1. 收集 LVGL 多次 flush 的区域
static FlushRange s_ranges[8];
static int s_range_count = 0;

// 2. 合并相邻/重叠区域
static void add_merged_range(int x1, int x2) { ... }

// 3. LVGL 说"最后一次 flush 了"时，判断策略
if (lv_disp_flush_is_last(drv)) {
    int covered_w = sum(ranges[i].x2 - ranges[i].x1 + 1);

    if (covered_w >= 200 || s_force_full) {
        RLCD_Display();                          // 覆盖太宽 → 全屏刷
    } else {
        for (int i = 0; i < s_range_count; i++)
            RLCD_DisplayXRange(ranges[i].x1, ranges[i].x2);  // 局部刷！
    }
    s_range_count = 0;
}
```

**硬件支持**（`src/hal/display_bsp.cpp` RLCD_DisplayXRange）：

```cpp
void DisplayPort::RLCD_DisplayXRange(uint16_t x1, uint16_t x2) {
    uint16_t start_pair = x1 >> 1;
    uint16_t end_pair = x2 >> 1;
    uint16_t rows_per_pair = height_ >> 2;
    uint32_t offset = start_pair * rows_per_pair;
    uint32_t len = (end_pair - start_pair + 1) * rows_per_pair;

    RLCD_SendCommand(0x2B);
    RLCD_SendData(start_pair);   // ← 只设到需要的列
    RLCD_SendData(end_pair);
    RLCD_SendCommand(0x2c);
    RLCD_Sendbuffera(DispBuffer + offset, len);  // ← 只推需要的字节
}
```

**效果对比**：

| 场景 | 全屏刷 | 局部刷 | 节省 |
|------|--------|--------|------|
| clock 页时间更新 | 15KB | ~3.75KB | 75% |
| weather 页翻页 | 15KB | 15KB（覆盖全宽） | 0% |
| 顶栏 WiFi 图标变 | 15KB | ~0.75KB | 95% |

**对齐参考项目**：`ui_display_flush.cpp` 完全一致的 range 合并 + 超限降级策略。

---

### P3: UI 主循环对齐时间边界

**根因**：之前 `delay(10)` = 每秒 100 次空转 `lv_timer_handler()`。LVGL 内部有 5ms tick timer 驱动，不需要 100Hz 调用。

**实现**（`src/main.cpp` loop 末尾）：
```cpp
uint32_t ms = millis();
uint32_t until_next = 1000 - (ms % 1000);  // 对齐到下一个整秒
delay(until_next);
```

**对齐参考项目**：`ui_loop_schedule.cpp` `ui_next_second_delay_ms()` —— 用 wall_clock_us 微秒级精度计算到下一秒还要等多久。我们用 millis() 毫秒级够用。

**后续**：低电量时 clock 页可以降到 `ui_next_minute_delay_ms()` 每分钟刷一次。

---

### P4: 按键独立 task + 动态 poll

**根因**：按键 poll 塞在主循环里，主循环 delay 决定 poll 频率。delay 到 1s → poll 1Hz → 丢失按键边沿。

**实现**（`src/hal/buttons.cpp`）：
```
GPIO 边沿中断 → xTaskNotifyFromISR 唤醒 button_task
           ↓
pollLoop():
  按下中 → poll_delay = 20ms  （高频，保证长按/双击计时准）
  空闲   → poll_delay = 250ms （省电）
           ↓
检测到事件 → xQueueSend → 主循环 popEvent() 处理
```

**事件队列深度 8**，主循环从 `popEvent()` 取事件，不再需要 poll。

**对齐参考项目**：`input_button_config.h` 定义了 4 档 poll 频率（kButtonPressedPollMs=20, kButtonActivePollMs=50, kButtonIdlePollMs=250, kButtonLowRefreshIdlePollMs=500），我们用了前两档。

---

### P5: 电池 EMA 滤波 + 阶梯限幅

**根因**：WiFi 断电后电池电压瞬时回弹 20~50mV（锂电池内阻特性），导致不同页面电池格数不一致。

**实现**（`src/utils/battery_soc.h`）：
```cpp
// EMA 指数滑动平均，α=0.40
tracker->ema_voltage = 0.40 * sample + 0.60 * tracker->ema_voltage;

// +3/-5 阶梯限幅，防止百分比跳变
if (instant > current + 3) instant = current + 3;   // 充电上升慢显示
if (instant < current - 5) instant = current - 5;   // 放电下降快显示
```

**参数来源**：
- α=0.40：参考项目 `kBatteryVoltageEmaAlpha`，兼顾响应速度和滤波效果
- +3/-5：参考项目 `battery_display_soc_update` 限幅策略
- 9 点 OCV 查表 + charging offset 0.10V：参考项目完全一致

**效果**：WiFi 断电回弹 → EMA 平滑 → 电池格数几采样后缓慢过渡，用户感知不到跳变。

---

## 待实现 📝

### P6: 低电量分钟级 idle（中期）

**参考项目**：`ui_low_battery_minute_idle()` + `ui_low_refresh_page_minute_idle()`

**场景**：电量 < 20% 时，clock 页从每秒刷降到每分钟刷一次。`delay(60000 - ms%60000)`。

**代价**：时间显示延迟最多 1 分钟，但低电量时用户大概率不盯着看。

---

### P7: 电池读失败容错（中期）

**参考项目**：`battery_policy.h` grace 计数 + `reset_battery_display_soc_tracker()`

**场景**：ADC 偶尔读失败（I²C 干扰），当前 tracker 状态不准。

**实现**：连续读失败 ≤ 1 次（空闲）/ ≤ 5 次（充电）视为临时故障，超过则 reset tracker 重新初始化。

---

### P8: ESP32-S3 Light Sleep（后期大动作）

**原理**：CPU 暂停运行，RAM 保持（~10μA），被 LVGL timer / WiFi / 按钮中断唤醒。

**参考项目**：`init_power_management()` + `light_sleep_enable()` + `gpio_wakeup_enable()`

**步骤**：
1. 主循环末尾 `esp_light_sleep_start()` 替代 `delay()`
2. 配置唤醒源：LVGL tick timer（5ms）、按键 GPIO 边沿、WiFi
3. 确保所有外设（SPI、I²C、ADC）在 sleep 前正确暂停，唤醒后恢复

**风险**：需要全面测试所有外设的 sleep/wake 行为。建议等 P6/P7 上线后再搞。

---

## 策略优先级

| 优先级 | 策略 | 效果 | 投入 | 状态 |
|--------|------|------|------|------|
| 🔴 P0 | WiFi fetch 完断电 | **几百 mA → 几十 mA** | ~15 行 | ✅ |
| 🔴 P0 | RLCD 局部刷 | **SPI 量减 75%** | ~80 行 | ✅ |
| 🟡 P1 | 主循环对齐秒边界 | **CPU 不空转** | ~3 行 | ✅ |
| 🟡 P1 | 按键独立 task | **不绑定主循环 poll** | ~130 行 | ✅ |
| 🟡 P1 | 电池 EMA 滤波 | **消除 WiFi 回弹跳变** | 已有 | ✅ |
| 🟢 P2 | 低电量分钟 idle | **低电量时再省 60%** | ~20 行 | 📝 |
| 🟢 P2 | 电池读失败容错 | **健壮性** | ~30 行 | 📝 |
| 🔵 P3 | Light Sleep | **最终 ~10μA 待机** | 大 | 📝 |

---

## 参考映射

| 我们的模块 | 参考项目对应 | 参考项目文件 |
|-----------|-------------|-------------|
| `display.cpp` flush_callback + XRange | `ui_display_flush.cpp` add_merged_flush_range | `RLCD_CLOCK/main/ui/` |
| `system_tasks.cpp` WiFi 自动断电 | `wifi_radio_state.cpp` + `power_services.h` | `RLCD_CLOCK/main/services/` |
| `main.cpp` 主循环 delay 计算 | `ui_loop_schedule.cpp` ui_next_second_delay_ms | `RLCD_CLOCK/main/ui/` |
| `buttons.cpp` ISR + task + 动态 poll | `input_tasks.cpp` + `input_button_config.h` | `RLCD_CLOCK/main/input/` |
| `battery_soc.h` EMA + OCV + 限幅 | `battery_soc_estimate.h` + `battery_services.cpp` | `RLCD_CLOCK/main/services/` |

---

*状态说明：✅ 已实现 · 📝 待实现 · 🔴 高优先级 · 🟡 中优先级 · 🟢 低优先级 · 🔵 后期*