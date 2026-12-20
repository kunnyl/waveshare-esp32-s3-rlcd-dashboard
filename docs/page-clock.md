# 页面一：时钟 + 仪表板 (page_clock)

## 屏幕规格
- Waveshare ESP32-S3-RLCD-4.2"
- **分辨率**: 400 × 300 px
- **驱动**: 黑白红三色墨水屏
- **UI 框架**: LVGL v9

---

## 屏幕分区（v2 · 2026-12-16 更新）

```
y=0   ~ 23:   顶栏 (kHeight=23, 含 1px 底部分隔线)
y=23  ~ 202:  时钟区 (179px)
y=200~ 201:   1px 分隔线 (clockAreaBottom=200)
y=202 ~ 240:  信息栏 Row0 (38px, 标题行)
y=240 ~ 298:  信息栏 Row1 (58px, 值行)
y=298 ~ 300:  底边距 (2px)

信息栏三等分 (精确 132px + 2px分隔):
  col0 [0..131]   132px  ─ 天气 (城市 + 温度范围 / 图标 + 描述)
  div1 [132..133]  2px
  col1 [134..265] 132px  ─ 室内温度
  div2 [266..267]  2px
  col2 [268..399] 132px  ─ 室内湿度
```

---

## 顶栏 (Top Bar)

**位置**: 从 y=3 开始绘制内容，23px 高度内含 1px 底部分隔线

| 元素 | 位置 | 字体/方法 | 内容 |
|------|------|----------|------|
| 日期 | x=14, y=3 | zh_font_16 | `2026年12月16日 周三` |
| 农历 | 日期右侧 10px | zh_font_16 | `冬月初八` (lv_obj_align_to 自动定位) |
| WiFi 图标 | 电池左侧 6px | canvas 绘制 (bitmap) | wifi_status_icon_bits |
| 电池框架 | x=334, y=3 | lv_obj 边框 | 34×16, radius=2, border_width=2 |
| 电池 tip | x=370, y居中 | lv_obj | 3×6 黑色矩形 |
| 电池内 5 段 | 边框内 | lv_obj bg_color | 每段 (34-4-8)/5 = 4px 宽 |
| 底部分隔线 | y=23 | lv_obj bg_color | 全宽 1px 黑线 |

**电池电量映射**:
```cpp
filled = (batteryLevel + 19) / 20;  // 0-19→0, 20-39→1, ..., 80-99→5
```
5 段填充：0 段=0-19%, 1 段=20-39%, ..., 5 段=100%

---

## 时钟区 (Clock Area) · y=23~202

使用两个 **LVGL canvas** 绘制 DSEG 7 段数码管：

### 主时间 canvas (HH:MM)

| 参数 | 值 |
|------|---|
| 宽 | 300px (固定) |
| 高 | 92px (DSEG84 advance_height) |
| 位置 x | `(400 - totalCW) / 2 = 36` |
| 位置 y | `23 + (179 - 92) / 2 = 65` |
| 内容 | `14:08` |
| 字体 | `kDSEG84Font` |
| baseline_in | 92 (glyph_top = 92-84 = 8px) |

### 秒数 canvas (SS)

| 参数 | 值 |
|------|---|
| 宽 | 70px (固定) |
| 高 | 40px (DSEG36 advance_height) |
| 位置 x | `time_cx + 300 + 20 = 356` |
| 位置 y | `time_cy + 92 - 40 = 117` (底部对齐主时间) |
| 内容 | `08` |
| 字体 | `kDSEG36Font` |

### Canvas buffer

```cpp
static uint8_t* s_time_buf = new uint8_t[300 * 92 * 2];   // 55KB RGB565
static uint8_t* s_sec_buf  = new uint8_t[70 * 40 * 2];    // 5.6KB RGB565
```

**刷新**: 每秒 fill_bg 白 → draw_dseg_text → invalidate 触发局部刷新

---

## 信息栏 Row0 (标题行) · y=202~240

**行高 38px**，垂直居中：

| 列 | 元素 | 字体 | 位置算法 |
|----|------|------|----------|
| **col0** 天气 | `s_lbl_city` (zh_font_16) + `s_lbl_range` (montserrat_14) | 两个 label 组合 | 测量城市名宽 + 4px gap + 温度范围宽 → 整体在 col0 内居中 |
| **col1** 温度 | `s_lbl_t_title` ("温度") | zh_font_16 | col1 内居中 |
| **col2** 湿度 | `s_lbl_h_title` ("湿度") | zh_font_16 | col2 内居中 |

### col0 温度范围格式

```cpp
// 当前: 最低/最高 (与天气页保持一致)
snprintf(buf, sizeof(buf), "%.0f C/%.0f C",
    ctx.weatherTempMin, ctx.weatherTempMax);
// 示例: "-3 C/2 C"
// celsius_marker 在 " C" 位置画°圆圈 → 显示 "-3°C/2°C"
```

**注意**: 使用 montserrat_14 字体 + `ui_enable_celsius_marker()`，marker 找到 " C" 模式画圆圈

---

## 信息栏 Row1 (值行) · y=240~298

**行高 58px**，row0:row1 = 2:3 = 1:1.5：

| 列 | 图标 (canvas) | 数值 label | 字体 | 对齐算法 |
|----|--------------|------------|------|----------|
| **col0** 天气 | qweather_icons_36 (36px) | 描述 `雾` | zh_font_16 + qweather_icons | desc + 6px gap + icon → 组合居中 col0 |
| **col1** 温度 | 🌡️ 自制 bitmap canvas | `12.3 C` | montserrat_24 + celsius_marker | icon + 6px gap + text → 组合居中 col1 |
| **col2** 湿度 | 💧 自制 bitmap canvas | `52%` | montserrat_24 | icon + 6px gap + text → 组合居中 col2 |

### 天气图标映射

```cpp
// page_clock.cpp: weather_icon_codepoint()
100-104   晴系列  → U+F101~F105
150-153   雾系列  → U+F106~F109
300-318   雨系列  → U+F10A~F11C
350-351   沙尘    → U+F11D~F11E
400-410   雪系列  → U+F120~F12A
500-504   雷暴    → U+F12E~F132
507-515   台风    → U+F133~F13B
800-807   云/风   → U+F13C~F143
默认 9999  → U+F146 (问号)
```

---

## 数据源（v2 · RTOS Task 驱动）

### 数据来源分层

| 数据 | 来源 | 更新周期 | 负责 Task |
|------|------|----------|-----------|
| 日期/农历/DataContext | SHTC3 + ADC + NTP + Lunar 库 | 1s | `data_task` |
| 天气 (now/7d/air/alert/astronomy) | QWeather 5 接口串行 | 30min (默认) | `weather_task` |
| 室内温湿度 | SHTC3 I2C | 1s | `data_task` |
| 电池电压/百分比 | ADC1 CH3 + 3x 分压 | 1s | `data_task` |
| WiFi 信号 | WiFi.RSSI() | 1s | `data_task` |

### 和风天气接口（串行调用）

| 顺序 | 接口 | URL | DataContext 目标 |
|------|------|-----|------------------|
| 1 | 实时天气 | `/v7/weather/now` | weatherTemp, weatherIcon, weatherDesc, weatherHumidity |
| 2 | 7天预报 | `/v7/weather/7d` | forecast[0..5] + forecast[0] 日出日落 |
| 3 | 空气质量 | `/airquality/v1/current/{lat}/{lon}` | air.aqi, air.category |
| 4 | 天气预警 | `/weatheralert/v1/current/{lat}/{lon}` | alert.titles[0] |
| 5 | 日出日落 | `/v7/astronomy/sun?date=YYYYMMDD` | sunrise, sunset (覆盖 forecast[0]) |

**空气质量 indexes 解析**（2026-12-16 对齐参考项目简化）：
- 和风 airquality API 的 indexes[] 数组**第一个元素就是当前地区的标准 AQI**
- 中国 + `lang=zh` → `indexes[0].code == "cn-mee"`（AQI 64, "良"）
- 美国 → `indexes[0].code == "us-epa"`
- **代码直接取 `indexes[0]`**（对齐参考项目 wickenzh 策略），简洁且跨地区通用
- 早期误以为要遍历找特定 code，实际和风已经帮我们排好序了

### ArduinoJson 版本

```ini
# platformio.ini: 锁定 v6 避免 v7 deprecated 警告
bblanchon/ArduinoJson@^6.21.0
```

---

## 技术实现要点

### ℃ 度数符号 (celsius_marker)

zh_font_16 中文字体不含 UTF-8 ℃ glyph。使用自制 marker 画圆圈：

```cpp
ui_enable_celsius_marker(label);
// marker 遍历文本找 " C" 模式 (空格 + 'C')
// 在空格位置上方画 3px 直径 1px 边框圆圈作为 °
// montserrat_14/24 字体确保 marker letter_pos 计算正确
```

### 天气增量渲染

```cpp
// page_clock.cpp: render()
static uint32_t s_lastWeatherVersion = 0;
bool weatherChanged = (ctx.weatherVersion != s_lastWeatherVersion);
if (weatherChanged) {
    // 只在天气版本变化时更新文本内容
    lv_label_set_text(s_lbl_city, ctx.weatherCity);
    lv_label_set_text(s_lbl_range, buf);  // 温度范围
    lv_label_set_text(s_lbl_weather_icon, utf8);
    lv_label_set_text(s_lbl_weather_desc, ctx.weatherDesc);
    s_lastWeatherVersion = ctx.weatherVersion;
}
// 但 layout 位置每帧都重算 (自适应 label 宽度)
```

### Canvas bitmap 绘制

```cpp
// 顶栏 WiFi / 电池充电动画未实现
// 时钟 DSEG / 温湿度图标 / 天气图标 用 lv_canvas
lv_canvas_fill_bg(canvas, lv_color_white(), LV_OPA_COVER);  // 先清白底
draw_dseg_text(canvas, font, text, x, baseline_in);        // 7段数码管绘制
draw_bitmap(canvas, icon_bits, W, H, bytes_per_row, 0, 0); // bitmap 绘制
lv_obj_invalidate(canvas);                                  // 触发 LVGL flush
```

### 栈溢出规避

ESP32 loop task 默认栈 8KB，大 buffer 全部 static：
```ini
-DARDUINO_LOOP_STACK_SIZE=16384
```

---

## 刷新策略（v2）

| 区域 | 刷新频率 | 触发机制 |
|------|----------|----------|
| 日期标签 | 每秒 render | TopBar::update(ctx) 在 PageClock::render() 内调用 |
| 时钟 canvas HH:MM | 每秒重绘 | lv_canvas_fill_bg + draw_dseg + invalidate |
| 秒 canvas SS | 每秒重绘 | 同上 |
| WiFi/电池 | 每秒 render | top_bar.cpp update() 读取 ctx.batteryLevel / ctx.wifiRSSI |
| 天气文本 | weatherVersion 变化时 | RTOS weather_task fetch 成功 +1 version |
| 信息栏 layout | 每次 render | 自适应 label 宽度重新计算位置 |
| 室内温湿度 | 每秒 | data_task 1s 周期更新 DataContext |

---

## 关键文件

```
src/
├── pages/
│   ├── page_clock.h/cpp      # setup (220行) + render (134行)
├── hal/
│   ├── top_bar.h/cpp          # 顶栏 (23px)
│   ├── dseg_render.h/cpp      # DSEG 7段数码管绘制
│   └── ui_celsius_marker.h    # ℃ 手绘圆圈 marker
├── core/
│   ├── system_tasks.cpp       # data_task + weather_task
│   ├── data_provider.cpp      # QWeather 5 接口 + 指数退避重试
│   └── app_event_group.cpp    # 事件组
```

---

## 关键依赖版本

| 库 | 版本 | 用途 |
|----|------|------|
| LVGL | v9.x | UI 框架 |
| ArduinoJson | **v6.21.0** | JSON 解析（锁定，避免 v7 deprecated 警告） |
| ESP-IDF | v5.x | esp_http_client + gzip miniz 解压 |

---

*文档版本：v2.1 · 更新日期：2026-12-16 · 屏幕分区修正 (clockAreaBottom=200) · 信息栏 row0:row1=2:3 · 顶栏电池 5 段 · RTOS Task 驱动描述 · 温度最低/最高顺序 · AQI 解析简化为 indexes[0]（对齐参考项目）*