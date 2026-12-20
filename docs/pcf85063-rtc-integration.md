# PCF85063 硬件 RTC 集成说明

## 背景

ESP32-S3 内置 SNTP 同步网络时间，但在以下场景下会失效：
- 开机时 WiFi 还没连上 → 顶栏显示 1970
- NTP 服务器超时 → 时间丢失
- 用户在无 WiFi 环境使用 → 永远 1970

PCF85063 是一个 I2C 接口的硬件实时时钟芯片，主板上已预留电路（地址 `0x51`），配合纽扣电池可在主电源断开时继续走时。本项目对齐参考设计 `reference/wickenzh` 的 RTC 处理策略，实现「先恢复 → 后同步 → 自动回写」的双保险时间系统。

## 硬件连接

| 引脚 | 连接 |
|------|------|
| SDA | 主板 I2C SDA |
| SCL | 主板 I2C SCL |
| VCC | 3.3V（主电源） |
| VBAT | 纽扣电池（主电源断电后由电池供电） |
| 地址 | `0x51` |

## 文件清单

| 文件 | 作用 |
|------|------|
| `src/hal/pcf85063.h` / `pcf85063.cpp` | 设备驱动层：I2C 探测、寄存器读写、BCD 编解码 |
| `src/main.cpp` | 启动层：开机 restoreToSystem()，NTP sync 后 syncFromSystem() |
| `src/core/system_tasks.cpp` | 任务层：weather_task forceSync 成功后回写 RTC |
| `src/hal/sensor.h` | 暴露已有 I2C 总线句柄给 RTC 驱动 |

## 启动时序

```
main()
 ├─ sensor.begin()            ← I2C bus 初始化
 ├─ rtc.begin(i2c_handle)     ← PCF85063 探测 + 24H 模式 + start()
 │    ├─ RAM register 可写性探测（区分 PCF85063 / PCF8563）
 │    ├─ 配置 CTRL1：清除 12H 模式位 + 清除 stop 位
 │    └─ ready_ = true
 │
 ├─ rtc.restoreToSystem()     ← ⚡ 优先从 RTC 恢复
 │    ├─ OS flag 检查（bit7 of sec reg）→ 振荡停了就放弃
 │    ├─ BCD → 十进制 解析 7 个时间寄存器
 │    ├─ 字段范围校验 year∈[2024,2035], month∈[1,12], ...
 │    ├─ mktime(&tm) → epoch
 │    ├─ localtime_r(&epoch) 反归一化 → 防 Feb 30 这类非法日期
 │    ├─ 归一化结果 vs 原始寄存器值 → 不匹配则放弃
 │    └─ settimeofday(&epoch)  ← 写入 ESP32 系统时间
 │
 ├─ WiFi connect → NTP sync()
 │    └─ sync 成功
 │         └─ rtc.syncFromSystem()  ← 回写到 RTC
 │
 └─ weather_task（后台运行）
      └─ 每 30min / NTP 失效时 forceSync()
           └─ 成功 → rtc.syncFromSystem()  ← 再次回写
```

## 三层校验策略（对齐 wickenzh）

### Layer 1: OS Flag（硬件级）
```
sec register bit 7 = 1 → 振荡器停振，RTC 时间无效 → 直接放弃
```
芯片掉电太久或电池耗尽会触发此标志。

### Layer 2: 字段范围检查（数据级）
```
year  ∈ [2024, 2035]    ← 参考设计 app_time_constants.h
month ∈ [1, 12]
day   ∈ [1, 31]
hour  ∈ [0, 23]
minute/second ∈ [0, 59]
```
BCD 编码错误或寄存器脏数据会被拦截。

### Layer 3: 归一化交叉验证（逻辑级，wickenzh 独有）
```cpp
time_t epoch = mktime(&tm);
struct tm normalized;
localtime_r(&epoch, &normalized);

// 如果 RTC 存了 Feb 30，mktime 会变成 Mar 2
// normalized.tm_mday 就是 2 ≠ 原始的 30 → 拒绝
if (normalized.tm_mday != rtc.day) return false;
```
这是最关键的一层，防止「日期格式合法但语义非法」（比如 2 月 30 日、4 月 31 日）。

## RTC 写保护

`syncFromSystem()` 不会把垃圾数据写进 RTC：

| 检查 | 不通过时 |
|------|----------|
| `time(nullptr) >= 1700000000` | 系统时间是 1970 → skip sync |
| `localtime_r` 成功 | 时间不可解析 → skip |
| `isTmPlausible(year ∈ [2024,2035])` | 年份越界 → skip |

这意味着：如果 NTP 一直没连上，系统时间停在 1970，**不会把 1970 回写给 RTC**，下次重启还能从 RTC 恢复正确时间。

## BCD 编解码

PCF85063 的时间寄存器全部使用 BCD（Binary-Coded Decimal）编码：

```
十进制 45 → BCD 0x45 → 高 4 位 = 4, 低 4 位 = 5
十进制  5 → BCD 0x05
```

```cpp
static uint8_t decToBcd(uint8_t d) { return ((d / 10) << 4) | (d % 10); }
static uint8_t bcdToDec(uint8_t b) { return ((b >> 4) * 10) + (b & 0x0F); }
```

## 寄存器映射

| 寄存器 | 名称 | 位域 |
|--------|------|------|
| 0x00 | CTRL1 | bit5=stop, bit1=12h/24h |
| 0x03 | RAM | 通用 RAM（用于芯片识别） |
| 0x04 | SEC | bit7=OS, [6:0]=秒 BCD |
| 0x05 | MIN | [6:0]=分 BCD |
| 0x06 | HOUR | [5:0]=时 BCD（24h 模式） |
| 0x07 | DAY | [5:0]=日 BCD |
| 0x08 | WEEKDAY | [2:0]=星期 |
| 0x09 | MONTH | [4:0]=月 BCD |
| 0x0A | YEAR | [7:0]=年后两位 BCD（+2000） |

## 运行时自愈场景

| 场景 | 行为 |
|------|------|
| 开机有电池 + 有 NTP | RTC restore → NTP sync → 回写 RTC |
| 开机有电池 + 无 WiFi | RTC restore → 用 RTC 时间 |
| 开机无电池 + 有 NTP | restore 失败 → 等 NTP → 回写 RTC |
| 开机无电池 + 无 WiFi | 显示 1970（唯一无法兜底的场景） |
| NTP 运行中突然失效 | weather_task 检测 → forceSync → 回写 RTC |

## 日志关键字

| 日志 | 含义 |
|------|------|
| `[RTC] PCF85063 detected and configured` | 探测成功 |
| `[RTC] restored: 2026-12-17 08:30:00` | 从 RTC 恢复成功 |
| `[RTC] OS flag set - oscillator stopped` | 电池没电/掉太久，RTC 无效 |
| `[RTC] normalized date mismatch` | RTC 存了非法日期（罕见） |
| `[RTC] synced from system: ...` | NTP 同步后回写成功 |
| `[RTC] system time not valid, skip sync` | 保护机制：不写 1970 进 RTC |

## 与参考设计的差异

| 方面 | wickenzh 参考 | 本项目 |
|------|--------------|--------|
| 驱动库 | SensorPCF85063.hpp（SensorLib） | 直接 I2C 寄存器操作 |
| 架构 | 两层（设备函数 + 服务函数） | 单类封装 |
| 年份范围 | [2024, 2035] | 对齐 [2024, 2035] |
| 归一化校验 | ✅ | ✅ 对齐 |
| isTmPlausible | ✅ | ✅ 对齐 |
| RAM 探测 | ✅ | ✅ 对齐 |
| OS flag 检查 | ✅ (isClockIntegrityGuaranteed) | ✅ |

选择直接 I2C 而非 SensorLib 的原因：避免引入 SensorPlatform/SensorComm 等 6+ 个依赖头文件，减少编译体积和维护负担。功能等价。

## 注意事项

1. **纽扣电池**：VBAT 引脚需要电池才能在主电源断开时保持时间。CR2032 或同规格即可。
2. **年份范围**：如果产品卖到 2036 年之后，需要同步修改 `kMaxValidYear`（驱动和参考设计都要改）。
3. **电池耗尽**：如果 OS flag 一直置位，说明该换电池了，此时 RTC 完全无效，等同于没有 RTC。
4. **写放大**：RTC 时间寄存器可以无限次写入（非 flash），不用担心磨损。