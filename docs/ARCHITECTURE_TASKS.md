# RTOS Task 体系架构笔记

> 2026-12-16 引入 · Phase 2 架构重构

---

## 背景：从单循环到多任务

### 旧架构（setup + loop）
```
setup() { 初始化全部 → 同步填充数据 }
loop() {
    buttons.poll();         // 按键
    pageMgr.update(ctx);    // UI 渲染
    display.loop();         // LVGL tick
    delay(10);
}
```

**问题**：
- 数据获取（天气 API、NTP、传感器）和 UI 渲染在**同一个 loop** 里
- 天气 API 需要 HTTPS + gzip 解压，一次 200ms+，**阻塞 UI 刷新**
- 没有优先级机制，WiFi 断连重连时 UI 卡死
- 想加新数据源（PVE/NAS）必须塞进 loop，越来越臃肿

### 新架构（RTOS 多任务）
```
Core 1 (APP_CPU):
├── data_task    (周期 1s, priority 3)   ← 传感器 + 本地数据
└── weather_task (事件驱动, priority 2)  ← HTTPS API 串行请求

Core 0 (WiFi/BT 原生)
├── WiFi STA / BT
└── (系统调度)

loop() 只做: 按键 + 页面渲染 + LVGL tick (10ms 周期)
```

**核心设计原则**：
- **数据层与渲染层完全解耦**
- **任务间通过 DataContext + Mutex 共享数据**
- **事件组驱动 weather_task**（WiFi 连/断、强制刷新、每日 NTP）
- **Loop 永不阻塞**（HTTPS 在独立 task 里）

---

## 组件清单

| 文件 | 职责 |
|------|------|
| `core/app_event_group.h/cpp` | FreeRTOS EventGroup 封装，任务间信号通知 |
| `core/system_tasks.h/cpp` | Task 创建 + 生命周期管理 + 依赖注入 |
| `hal/boot_screen.h/cpp` | 启动屏（BootScreen::show/updateStatus/updateDetail/finish） |

---

## Event Group（事件组）

FreeRTOS EventGroup 是一个 32-bit 位掩码，每个 bit 代表一个事件：

```cpp
// app_event_group.h
inline constexpr EventBits_t kWifiConnectedBit     = 1U << 0;  // WiFi STA 连上
inline constexpr EventBits_t kWifiLostBit          = 1U << 1;  // WiFi STA 断开
inline constexpr EventBits_t kForceRefreshBit      = 1U << 2;  // 手动强制刷新
inline constexpr EventBits_t kNtpDailyBit           = 1U << 3;  // 日期变更触发每日 NTP
```

### 谁 set bits？

| Bit | 设置者 | 时机 |
|-----|--------|------|
| kWifiConnectedBit | `main.cpp::onWiFiEvent` | `ARDUINO_EVENT_WIFI_STA_CONNECTED` |
| kWifiLostBit | `main.cpp::onWiFiEvent` | `ARDUINO_EVENT_WIFI_STA_DISCONNECTED` |
| kForceRefreshBit | `system_tasks.cpp::createAll` | 启动时 set，触发首次 fetch |
| kForceRefreshBit | `weather_task` 自身 | fetch 成功后 set（让主 loop 刷新） |
| kNtpDailyBit | `data_task` | 检测到日期变更（tm_mday != lastDayKey） |

### 谁 wait bits？

只有 **weather_task** 一个消费者：
```cpp
EventBits_t bits = app_event_group_wait_bits(
    kWifiConnectedBit | kForceRefreshBit | kNtpDailyBit,
    pdTRUE,     // clear on exit
    pdFALSE,    // wait for any (OR 语义)
    pdMS_TO_TICKS(waitMs));  // 超时 = 下次预期 fetch 或 retry

if (bits & kWifiConnectedBit) { /* WiFi 刚连上，force fetch */ }
if (bits & kNtpDailyBit)    { /* 日期变了，先 forceSync NTP */ }
```

---

## data_task（周期任务）

```cpp
// system_tasks.cpp:38
static void data_task(void*) {
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(1000));  // 1s 周期

        ctx->lock();                       // Mutex 加锁

        // 1. NTP 本地时间读取
        ntp->getTime(ctx->local);
        ctx->epoch = ntp->getEpoch();

        // 2. 日期变更检测 → set kNtpDailyBit
        if (dayKey != lastDayKey) {
            app_event_group_set_bits(kNtpDailyBit);
        }

        // 3. WiFi RSSI
        ctx->wifiRSSI = wifi->getRSSI();

        // 4. SHTC3 温湿度
        sensor->readTempHumid(...);

        // 5. ADC 电池 + USB 锁定
        sensor->readBatteryVoltage();
        usbLatched = voltage > 4.02f ? true : (voltage < 3.85f ? false : usbLatched);

        // 6. 农历算法
        Lunar::solarToLunar(...)
        Lunar::formatLunarStr(...)

        ctx->unlock();
    }
}
```

**配置**：
| 参数 | 值 |
|------|---|
| 优先级 | 3（> weather_task 的 2） |
| 栈 | 4096 字节 |
| Core | 1（APP_CPU） |
| 周期 | 1000ms |

---

## weather_task（事件驱动任务）

```cpp
// system_tasks.cpp:92
static void weather_task(void*) {
    static uint32_t lastSuccessMs = 0;
    static uint32_t nextRetryMs   = 0;
    static uint32_t failures      = 0;
    static bool     forceFetch    = true;
    static bool     pendingNtpSync = false;

    uint32_t interval = cfg->weatherRefreshMs;  // 默认 1800000ms (30min)

    for (;;) {
        // 1. 计算是否该 fetch
        if (forceFetch)                              shouldFetch = true;
        else if (!ctx->weatherValid && now >= nextRetryMs) shouldFetch = true;
        else if (now - lastSuccessMs >= interval)    shouldFetch = true;

        // 2. 低电量保护 (<3.60V 且 USB 未插入)
        if (shouldFetch && lowBattery) shouldFetch = false;

        // 3. 低内存保护 (<80KB heap free)
        if (shouldFetch && freeHeap < 80*1024) shouldFetch = false;

        // 4. 执行 fetch (lock ctx)
        if (shouldFetch && wifi->isConnected()) {
            ctx->lock();
            api->fetch(*ctx);   // QWeather 6 接口串行调用 (~500ms)
            ctx->unlock();

            if (ok) {
                lastSuccessMs = millis();
                failures = 0;
                app_event_group_set_bits(kForceRefreshBit);  // 通知主 loop 刷新
            } else {
                failures++;
                delay = min(30000 * 2^(failures-1), 600000);  // 指数退避
                nextRetryMs = millis() + delay;
            }
        }

        // 5. 进入事件等待 (有超时，不会真的永等)
        waitMs = clamp(interval - elapsed, 5000, 60000);
        EventBits_t bits = app_event_group_wait_bits(..., waitMs);

        // 6. 处理事件
        if (bits & kWifiConnectedBit) { forceFetch = true; pendingNtpSync = true; }
        if (bits & kNtpDailyBit)      { pendingNtpSync = true; }
    }
}
```

**配置**：
| 参数 | 值 | 原因 |
|------|---|------|
| 优先级 | 2 | 低于 data_task（WiFi RSSI 必须周期更新） |
| 栈 | 20480 字节 | HTTPS + gzip 解压需大栈；**JSON doc 用 DynamicJsonDocument 在 heap 分配**（参考 cJSON 模式），不占栈，20480 已足够 |
| Core | 1 | 和 data_task 同核，避免跨核 Mutex |
| 周期 | cfg->weatherRefreshMs (默认 30min) | 长周期 + 事件驱动混合 |

### 指数退避重试
```
第1次失败 → 30s 后重试
第2次失败 → 60s 后重试
第3次失败 → 120s 后重试
...
上限 600s (10min)
```

---

## 依赖注入（SystemDeps）

所有 HAL/Provider 实例在 `main.cpp` 创建，通过 `SystemDeps` 结构体注入给 task 系统：

```cpp
// system_tasks.h
struct SystemDeps {
    DataContext*  ctx;
    DeviceConfig* cfg;
    WifiMgr*      wifi;
    NtpClock*     ntp;
    Sensor*       sensor;
    Power*        power;
    ApiProvider*  api;
};

// main.cpp
SystemDeps deps{&dataCtx, &deviceConfig, &wifiMgr, &ntpClock, &sensor, &power, &apiProvider};
SystemTasks::createAll(deps);
```

**好处**：Task 代码不依赖 `extern` 全局变量，单元测试友好

---

## 启动顺序

```
setup()
 ├─ display.begin()        → LVGL init → BootScreen::show()
 ├─ power.begin()
 ├─ buttons.begin()
 ├─ sensor.begin()
 ├─ tryLoadConfig()        → Preferences 加载 DeviceConfig
 ├─ wifiMgr.begin() + WiFi.onEvent()
 ├─ wifiMgr.connect(15s)   → 失败则 runConfigPortal()
 ├─ GeoLookup::query()     → 首次启动时把城市名转 locationId + lat/lon；**有缓存（locationId[0] 非空）则 skip**（避免每次启动多 ~500ms HTTPS）
 ├─ ntpClock.begin() + sync()
 ├─ fillDataContextSync()  → 启动时填一次数据（等 RTOS task 接管后）
 ├─ SystemTasks::createAll(deps)  ← 创建 data_task + weather_task
 ├─ SynologyTask::start(deps)          ← 创建 syno_task（visible-only）
 ├─ pageMgr.registerPage(&pageClock)
 ├─ pageMgr.registerPage(&pageWeather)
 ├─ pageMgr.registerPage(&pageSynology)
 ├─ pageMgr.begin()
 └─ BootScreen::finish()
```

---

## BootScreen（启动屏）

启动期间的文字进度反馈，让用户知道设备在做什么：

```cpp
BootScreen::show();
BootScreen::updateStatus("正在连接 WiFi...");
BootScreen::updateDetail("SSID");
BootScreen::updateStatus("解析位置...");
BootScreen::updateStatus("同步时间...");
BootScreen::updateStatus("创建系统任务...");
BootScreen::finish();
```

---

## DataContext 线程安全

所有 task 通过 `ctx->lock()` / `ctx->unlock()` 保护 DataContext：

```cpp
// 创建时一次性初始化
DataContext() {
    mutex = xSemaphoreCreateMutex();
}

void lock()   { xSemaphoreTake(mutex, portMAX_DELAY); }
void unlock() { xSemaphoreGive(mutex); }
```

**lock 的粒度**：整个数据获取过程加锁（sensor read + JSON 解析 + 字段写入），避免 UI 渲染时读到半更新的数据

---

## 主 Loop（现在只剩 UI）

```cpp
void loop() {
    // 1. 按键 (10ms 轮询)
    Buttons::Event ev = buttons.poll();
    switch (ev) {
        case S1Click:     pageMgr.nextPage(); break;
        case S1BootLong:  runConfigPortal(); break;
    }

    // 2. UI 渲染 (加锁读 DataContext)
    dataCtx.lock();
    pageMgr.update(dataCtx);
    dataCtx.unlock();

    // 3. LVGL tick + flush
    display.loop();

    delay(10);
}
```

**Loop 不再包含任何数据获取逻辑**，永远不会被 HTTPS 阻塞

---

## 架构总结图

```
                    ┌─────────────────────────────────────┐
                    │         FreeRTOS EventGroup          │
                    │  WiFiConnected | ForceRefresh | ...  │
                    └──────┬──────────────────────┬───────┘
                           │                      │
    ┌──────────────────────▼──────────────────────▼──────────────┐
    │                      Core 1 (APP_CPU)                       │
    │                                                             │
    │  ┌─────────────┐  ┌──────────────────┐  ┌────────────────┐  │
    │  │  data_task  │  │  weather_task    │  │   loop()       │  │
    │  │  (1s cycle) │  │  (event driven)  │  │  (10ms tick)   │  │
    │  │             │  │                  │  │                │  │
    │  │ NTP 本地时间│  │ QWeather 6 接口  │  │ Buttons::poll()│  │
    │  │ WiFi RSSI   │  │ (串行 HTTPS +    │  │ PageManager    │  │
    │  │ SHTC3 温湿  │  │  gzip + JSON)   │  │  .update(ctx)  │  │
    │  │ ADC 电池   │  │ + 后台顺带拉群晖  │  │ Display::loop()│  │
    │  │ 农历算法   │  │   refresh_all()  │  │                │  │
    │  └──────┬──────┘  └────────┬─────────┘  └───────┬────────┘  │
    │                            │                     │           │
    │                            │  kSynoPageVisibleBit            │
    │                     ┌──────▼──────────┐                       │
    │                     │   syno_task     │                       │
    │                     │ (visible-only)  │                       │
    │                     │  force_fetch    │                       │
    │                     │  + 周期刷新     │                       │
    │                     └────────┬────────┘                       │
    │         │                  │                     │           │
    │         └────────┬─────────┴─────────┬──────────┘           │
    │                  ▼                   ▼                       │
    │           ┌─────────────────────────────┐                    │
    │           │    DataContext (Mutex)       │                    │
    │           │  所有 task 共享，lock/unlock │                    │
    │           └─────────────────────────────┘                    │
    └─────────────────────────────────────────────────────────────┘

    ┌──────────────────────────────────────────────────────────────┐
    │                   Core 0 (系统/原生)                          │
    │               WiFi STA · BT · USB CDC                         │
    └──────────────────────────────────────────────────────────────┘
```

---

## 新增文件清单

| 文件 | 行数 | 用途 |
|------|------|------|
| `src/core/system_tasks.h` | 32 | Task 创建接口 + 依赖注入结构体 |
| `src/core/system_tasks.cpp` | 286 | data_task + weather_task 实现 |
| `src/core/app_event_group.h` | 21 | EventGroup C 接口封装 |
| `src/core/app_event_group.cpp` | 33 | EventGroup 实现（StaticEventGroup_t 静态分配） |
| `src/hal/boot_screen.h` | 17 | 启动屏接口 |
| `src/hal/boot_screen.cpp` | 65 | 启动屏渲染（状态 + 详情文本） |

---

## 踩坑记录：StaticJsonDocument → DynamicJsonDocument

### 问题

`StaticJsonDocument<N>` 将 N 字节 **完整分配在栈上**，`StaticJsonDocument<8192>` 直接吃掉 8KB 栈空间。weather_task 栈 20KB，放 3 个大 doc（8KB + 8KB + 4KB）再叠上函数调用链 → **栈溢出 → ESP32 循环重启**。

```
Debug exception reason: Stack canary watchpoint triggered (weather_task)
```

### 参考项目为什么没这个问题？

参考项目 **wickenzh/RLCD_CLOCK** 用 **cJSON**（`malloc` 堆分配），所有解析内存都在 heap 上，栈只剩函数帧（4-6KB），20KB 栈绰绰有余。

### 修复

全项目 **7 处** `StaticJsonDocument<N>` → `DynamicJsonDocument(N)`：

| 文件 | 位置 | 旧 | 新 |
|------|------|----|----|
| `data_provider.cpp` | Open-Meteo fallback | `StaticJsonDocument<512>` | `DynamicJsonDocument(512)` |
| `data_provider.cpp` | QWeather now | `StaticJsonDocument<2048>` | `DynamicJsonDocument(2048)` |
| `data_provider.cpp` | 7d daily | `StaticJsonDocument<8192>` | `DynamicJsonDocument(8192)` |
| `data_provider.cpp` | airquality | `StaticJsonDocument<4096>` | `DynamicJsonDocument(4096)` |
| `data_provider.cpp` | weatheralert | `StaticJsonDocument<8192>` | `DynamicJsonDocument(8192)` |
| `data_provider.cpp` | astronomy/sun | `StaticJsonDocument<512>` | `DynamicJsonDocument(512)` |
| `geo_lookup.cpp` | GeoAPI 解析 | `StaticJsonDocument<2048>` | `DynamicJsonDocument(2048)` |

### DynamicJsonDocument vs StaticJsonDocument

| 维度 | StaticJsonDocument\<N\> | DynamicJsonDocument(N) |
|------|------------------------|----------------------|
| 内存位置 | **栈上**（编译时确定） | **堆上**（malloc，运行时） |
| 栈消耗 | N 字节 | 8 字节（仅指针） |
| 与 cJSON 行为 | 不同 | **一致** |
| 适合场景 | N 很小（<512B）且栈充足 | **绝大多数场景** |

**对齐参考项目策略**：payload buffer 也统一放大——7d/doc→8192，alert payload→16384（参考项目 alert buffer=16384）。

---

## Synology Task（已实现 · 2026-12-19）

> 完整文档见 docs/page-synology.md

synology_task 采用 **visible-only** 模式，后台数据由 weather_task 兼职获取：

| 角色 | 职责 |
|------|------|
| **weather_task** | 拉完天气后、关 WiFi 前，调用 SynologyTask::refresh_all() 顺带拉群晖数据 |
| **syno_task** | 仅群晖页面可见时运行：visible=false->true 触发 force_fetch，之后按 10s/30s/30min 周期刷新 |

**HTTP 永远串行**：weather_task 和 syno_task 不会同时发 HTTP 请求。

新增 EventGroup Bit：kSynoPageVisibleBit（page_manager 写，syno_task 读）

weather_task 改动片段（关 WiFi 之前）：

`cpp
if (syno_visible) {
    // 保持 WiFi 开着（syno_task 会处理）
} else {
    SynologyTask::refresh_all();   // 顺带拉群晖
    wifi->disconnect();
}
`

## 未来扩展点

- **PVE 监控**：直接加一个 pve_task，同 syno_task 模式（visible-only + weather_task 顺带后台拉）
- **Deep Sleep**：weather_task 完成一次 fetch 后 set 一个 kEnterSleepBit，loop 检测后进入休眠
- **Task 监控**：心跳计数 + 看门狗（data_task 停了 3s 重启 ESP）
- **低功耗**：weather_task 空闲时 CPU 可以 light sleep

---

*文档版本：v1.0 · 创建日期：2026-12-16*