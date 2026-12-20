# Dashboard 任务清单

> 按项目 Phase 分组 · 每日更新 · 最后更新 2026-12-17

---

## Phase 1：骨架搭建 ✅ 100% 已完成

| # | 任务 | 状态 | 备注 |
|---|------|------|------|
| 1.1 | platformio.ini 环境搭建 + ESP32-S3 Dev Module 配置 | ✅ | 16MB Flash / OPI PSRAM |
| 1.2 | 文件结构 hal/core/pages/utils 分层 | ✅ | |
| 1.3 | 官方 display_bsp.cpp 移植（ST7305 驱动 + ESP-IDF SPI DMA） | ✅ | |
| 1.4 | LVGL v9 初始化 + flush 回调（RGB565→黑白） | ✅ | |
| 1.5 | 顶栏分割线 + 时钟 flex 布局 + 温湿度 flex space_evenly | ✅ | |
| 1.6 | ntp_clock NTP 同步 + 时区 + 本地计时 | ✅ | configTime("CST-8") |
| 1.7 | sensor SHTC3 I²C 温湿度 | ✅ | GPIO13(SDA)/GPIO14(SCL), 400kHz |
| 1.8 | sensor ADC 电池电压 + 3x 分压 + 校准 | ✅ | |
| 1.9 | power USB 检测（电压阈值锁定 4.02V 锁 / 3.85V 放） | ✅ | |
| 1.10 | wifi_mgr WiFi STA 连接 + RSSI 读取 | ✅ | |
| 1.11 | lunar 农历算法（1900-2100 数据表） | ✅ | |
| 1.12 | config_store DeviceConfig + Preferences 读写 | ✅ | |
| 1.13 | dataContext 统一数据结构 | ✅ | |

---

## Phase 2：架构重构 + 天气页 🔴 核心实现 ✅ 完成

| # | 任务 | 状态 | 备注 |
|---|------|------|------|
| 2.1 | **RTOS Task 体系** | ✅ | data_task (1s) + weather_task (事件驱动) |
| 2.2 | **EventGroup 任务间通信** | ✅ | kWifiConnectedBit / kForceRefreshBit / kNtpDailyBit |
| 2.3 | **SystemTasks::createAll + 依赖注入** | ✅ | SystemDeps 结构体 |
| 2.4 | **BootScreen 启动屏** | ✅ | 状态 + 详情文本 + 多阶段进度 |
| 2.5 | **DataContext Mutex 线程安全** | ✅ | lock/unlock 保护所有 task 间读写 |
| 2.6 | **GeoLookup 城市搜索** | ✅ | GeoAPI v2 + 首次启动自动 geocode |
| 2.7 | **page_clock LVGL 渲染 + 顶栏 Canvas** | ✅ | DSEG84 时钟 + 手绘 WiFi/电池 |
| 2.8 | **page_weather 完整渲染** | ✅ | Left column + 6天预报 + 详情行 + 预警 + 建议 |
| 2.9 | **data_provider Open-Meteo 兜底** | ✅ | |
| 2.10 | **data_provider QWeather 主源（6 接口）** | ✅ | now + 7d + air + alert + astronomy |
| 2.11 | **weather_task 周期调度 + 指数退避重试** | ✅ | 30s → 60s → 120s ... 上限 600s |
| 2.12 | **weather_task 低电量 / 低内存保护** | ✅ | <3.60V 或 heap <80KB 跳过 fetch |
| 2.13 | S1 按键切换页面 | ✅ | pageMgr.nextPage() |
| 2.14 | S1+BOOT 长按 → WiFiManager Portal | ✅ | |
| 2.15 | PlatformIO ArduinoJson 锁定 v6 | ✅ | 避免 v7 deprecated 警告 |
| 2.16 | ℃ 温度范围 + celsius_marker | ✅ | montserrat 字体 + 手绘°圆圈 |
| 2.17 | 天气预警标题截断修复（kAlertTitleLen 48→96） | ✅ | |
| 2.18 | weatherVersion 驱动 UI 增量渲染 | ✅ | 布局每次 render，文本 version 变化才更新 |
| 2.19 | **RLCD 局部刷新（range 合并 + RLCD_DisplayXRange）** | ✅ | SPI 量减 75%（clock 页时间更新从 15KB→3.75KB）（2026-12-17） |
| 2.20 | **weather_task WiFi fetch 完自动断电** | ✅ | `wifi->disconnect()` → `WiFi.mode(WIFI_OFF)`；fetch 前自动重连（2026-12-17） |
| 2.21 | **UI 主循环对齐秒边界** | ✅ | `delay(1000 - ms%1000)`，不再 100Hz 空转（2026-12-17） |
| 2.22 | **按键 GPIO ISR + 独立 button_task** | ✅ | 20ms 按下 / 250ms 空闲动态 poll；事件通过 FreeRTOS queue 发给主循环；支持 click / double-click / long-press / combo（2026-12-17） |
| 2.23 | **电池 EMA 滤波 + OCV 9 点查表 + +3/-5 阶梯限幅** | ✅ | `utils/battery_soc.h`，α=0.40，消除 WiFi 断电电压回弹跳格（2026-12-17） |
| 2.24 | **TopBar 元素可组合（日期/短日期/星期/农历/时间 5 个独立 flag + WiFi/电池右侧固定）** | ✅ | `TopBar::create(screen, mask)` 任意组合，隐藏后自动补位（2026-12-17） |

---

## Phase 3：剩余页面 + 配网 🟡 部分完成（老黄历 + 群晖已完成）

| # | 任务 | 状态 | 备注 |
|---|------|------|------|
| 3.1 | page_almanac 老黄历页渲染 | ✅ | 天行 `/lunar/index` 完整接入 · 22 字段映射 · shenwei/taishen 拆分算法（2026-12-17） |
| 3.2 | page_pomodoro 番茄钟完整实现 | 📝 | DataContext.pomodoro 字段已预留 |
| 3.3 | WiFiManager Portal 配网页美化 | 📝 | 当前可用但简陋 |
| 3.4 | 番茄钟 S1 交互（开始/暂停/reset） | ⏳ | 状态机未实现 |
| 3.5 | 页面切换动画 | ⚪ | LVGL transition |
| 3.6 | 错误降级显示（API 失败显示 "--"） | 📝 | weather_task 已做但 UI 未做 |
| 3.7 | page_synology 群晖 DSM 监控页 | ✅ | Header + 4 状态卡 + 存储进度条 + Docker 计数 · 详见 docs/page-synology.md（2026-12-19） |
| 3.8 | synology_task visible-only 架构 | ✅ | 页面可见时 force_fetch + 10s/30s/30min 周期刷新；后台由 weather_task 顺带拉群晖（2026-12-19） |
| 3.9 | DSM 版本号解析 | ✅ | "DSM 7.2.1-69057 Update 14" → "DSM 7.2.1 Up14" |
| 3.10 | DSM API 认证 + sid 会话管理 | ✅ | SYNO.API.Info 动态发现 + Auth.login + 400 自动重登 |
| 3.11 | Docker API 接入（/containers/json） | ✅ | 运行/停止/异常计数 |

---

## Phase 4：省电优化 🟡 部分完成

> 完整策略分析见 `docs/POWER_SAVING.md`

| # | 任务 | 状态 | 备注 |
|---|------|------|------|
| ~~4.1~~ | ~~weather_task 空闲时 CPU Light Sleep~~ | ✅ 已替代 | 主循环对齐秒边界 + WiFi 自动断电 + 按键独立 task 已解决空转问题 |
| ~~4.2~~ | ~~Light Sleep + WiFi 按需唤醒策略~~ | 🔜 待做 | 见 P4.7 ESP32-S3 Light Sleep |
| ~~4.3~~ | ~~Deep Sleep + 定时唤醒重绘测试~~ | ⚪ 暂不考虑 | Deep Sleep 会断 RAM，恢复成本太高；Light Sleep 足够 |
| 4.4 | USB/电池供电自动切换策略 | ✅ | `Power::begin()` 已实现，4.02V 锁充 / 3.85V 放 |
| ~~4.5~~ | ~~RLCD 刷新策略优化（局刷/全刷）~~ | ✅ 已完成 | 见 2.19 |
| **4.6** | **WiFi fetch 完自动断电** | ✅ | 见 2.20 |
| **4.7** | **ESP32-S3 Light Sleep（后期大动作）** | ⚪ | CPU 暂停 → ~10μA 待机；需配置唤醒源（LVGL timer / 按键 / WiFi）；需全面测试所有外设 sleep/wake |
| **4.8** | **低电量分钟级 idle（中期）** | 📝 | 电量 < 20% 时 clock 页从每秒刷 → 每分钟刷；参考 `ui_low_battery_minute_idle()` |
| **4.9** | **电池读失败容错（中期）** | 📝 | ADC 连续读失败 grace 计数；参考 `battery_policy.h`：空闲 ≤ 1 次 / 充电 ≤ 5 次，超过 reset tracker |
| **4.10** | **UI 按页面降频刷新** | 📝 | weather/config 页翻页后几秒 idle → 自动降到低刷新率；参考 `ui_low_refresh_page_minute_idle()` |

---

## Phase 4.1：后续对齐参考项目 📝 中期待做

> 完整对齐清单见 `docs/POWER_SAVING.md` 末尾「参考映射」表

| # | 任务 | 对齐参考模块 | 备注 |
|---|------|-------------|------|
| A1 | WiFi 引用计数锁（acquire_network_awake_lock / release） | `power_services.h` | 支持 OTA/配网期间保持 WiFi 常连，不被 fetch 完的 disconnect 误关 |
| A2 | LVGL 渲染变更检测（只在值变了才 invalidate） | 参考项目 `weatherVersion` 模式 | 减少不必要 flush → 减少 RLCD_Display() 调用 |
| A3 | OTA 升级 + Web Serial 刷机页 | `host_web/vendor/esptool-js` | 参考项目有完整的浏览器端刷机工具 |
| A4 | UI 模拟器（LVGL + SDL2 Emscripten 编译 → WebAssembly） | `host_web/simulator-ui.js` | 400×300 虚拟设备预览各页面效果 |

---

## Phase 5：第二期扩展（按需）

| # | 任务 | 状态 |
|---|------|------|
| 5.1 | Docker 轻量聚合服务 | ⚪ |
| 5.2 | ServerProvider WebSocket 推数据 | ⚪ |
| 5.3 | PagePVE / PageNAS | ⚪ |
| 5.4 | 报警通知逻辑 | ⚪ |

---

## 已知问题 & 技术债

| # | 事项 | 类别 | 优先级 | 备注 |
|---|------|------|--------|------|
| F1 | `.vscode/c_cpp_properties.json` 是自动生成文件，不能手动 Edit | 构建 | 🟡 | PlatformIO 负责，改 platformio.ini 即可 |
| F2 | ArduinoJson v6→v7 破坏性升级 | 依赖 | 🟢 | 已锁定 v6，暂不需要升级 |
| F3 | weather_task 栈 20480 字节 | 内存 | 🟢 | DynamicJsonDocument 后 JSON doc 在 heap 分配，栈消耗大幅减少，20480 已足够 |
| F4 | display_bsp RGB565→黑白逐像素转换慢 | 性能 | 🟡 | 12 万像素循环，墨水屏刷新本来就慢 |
| F5 | WiFiManager Portal 用 HTTP（非 HTTPS） | 安全 | 🟢 | 配网阶段无敏感数据 |
| F6 | 电量百分比校准精度 | 校准 | 🟡 | 3.97V → 86%，需万用表实测 |
| F7 | 和风天气 5000 次/月配额 | 配额 | 🟢 | 30min 刷新 → 每天 48 次 → 每月 1440 次，够用 |
| F8 | 天气预警 API 只取第一条 | 功能 | 🟢 | 参考项目策略，最严重的先展示 |
| ~~F9~~ | ~~空气质量 indexes[].code=="aqi" 永远找不到~~ | Bug | ✅ 已修 | 和风返回 "cn-mee"/"us-epa"/"qaqi"，简化为直接取 indexes[0]（和风把当地标准 AQI 放第一个）（2026-12-16） |
| ~~F10~~ | ~~天气预警标题最后一个字截断~~ | Bug | ✅ 已修 | kAlertTitleLen 48→96（2026-12-16） |
| ~~F11~~ | ~~GeoLookup 每次启动重复发 HTTPS~~ | 性能 | ✅ 已修 | 加了 `if (cfg.locationId[0]) return true;` skip guard（2026-12-16） |
| ~~F12~~ | ~~StaticJsonDocument 栈分配导致 weather_task 栈溢出~~ | Bug | ✅ 已修 | 全项目 7 处 StaticJsonDocument → DynamicJsonDocument（heap 分配，与参考项目 cJSON 一致）；同时修复 payload/doc buffer 大小不足（2026-12-16） |

---

## API 实测记录（已验证 ✅）

| API | URL | 测试时间 | 结果 |
|-----|-----|---------|------|
| 和风天气 now | `/v7/weather/now` | 2026-12-15 | ✅ code=200 |
| 和风天气 7d | `/v7/weather/7d` | 2026-12-16 | ✅ 6天预报 + sunrise/sunset |
| 和风 GeoAPI v2 | `/geo/v2/city/lookup` | 2026-12-15 | ✅ code=200, locationId=101190101 |
| 和风空气质量 | `/airquality/v1/current` | 2026-12-16 | ✅ code=200, indexes 数组 |
| 和风天气预警 | `/weatheralert/v1/current` | 2026-12-16 | ✅ code=200, alerts[].headline |
| 和风日出日落 | `/v7/astronomy/sun` | 2026-12-16 | ✅ code=200, 精确天文计算 |
| Open-Meteo 兜底 | `api.open-meteo.com` | 2026-12-15 | ✅ 无 Key 备用 |
| 天行老黄历 | `apis.tianapi.com/lunar/index` | 2026-12-15 | ✅ code=200 |

---

## 构建配置备忘

### platformio.ini 关键项

```ini
# loop() 栈必须 16KB，否则 weather_task 启动后 loop 也会 OOM
-DARDUINO_LOOP_STACK_SIZE=16384

# ArduinoJson v6 锁定（v7 deprecated）
bblanchon/ArduinoJson@^6.21.0
```

### RTOS Task 配置

| Task | Stack | Priority | Core | Period |
|------|-------|----------|------|--------|
| data_task | 4096 | 3 | 1 | 1000ms |
| weather_task | 20480 | 2 | 1 | 30min (event-driven) |

### Mutex

```cpp
DataContext() { mutex = xSemaphoreCreateMutex(); }
// 所有 task 读写 DataContext 必须 lock/unlock
// lock 粒度：整个数据获取过程加锁
```

---

*状态说明：✅ 完成 · 🟡 进行/暂缓 · 🟢 低优先级 · ⏳ 代码已写待测试 · 📝 代码未写但接口已验证 · ⚪ 未开始*