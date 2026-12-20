# 页面二：天气 (page_weather)

## 屏幕规格
- Waveshare ESP32-S3-RLCD-4.2"
- **分辨率**: 400 × 300 px
- **驱动**: 黑白红三色墨水屏
- **UI 框架**: LVGL v9

---

## 屏幕分区

```
y=0   ~ 22:   顶栏 (TOP_BAR_H=23, 同时钟页)
y=23  ~ 20:   分隔线
y=20  ~ 196:  天气主体区 (Forecast area + 当前天气 Left column)
y=196 ~ 197:  分隔线
y=197 ~ 225:  详情行 (Y=202 + Y=224)
y=225 ~ 226:  分隔线
y=246 ~ 272:  预警行 (Y=246)
y=272 ~ 300:  建议行 (Y=272)

水平分区:
  Left column [20..157]   137px  ─ 当前天气 (城市名+温度+图标+今日范围)
  Forecast cards [138..382] 244px ─ 6天预报 (6列, 每列 34px)
  
详情行三等分:
  col1 [20..132]   112px  ─ AQI / 湿度 / 风力 (Y=202) + 日出 / 日落 / 距日出 (Y=224)
  col2 [133..147]   15px  ─ 间隙
  col2 [148..276]  129px  ─ AQI / 湿度 / 风力 (Y=202) + 日出 / 日落 / 距日出 (Y=224)
  col3 [277..399]  123px  ─ AQI / 湿度 / 风力 (Y=202) + 日出 / 日落 / 距日出 (Y=224)
```

---

## Left Column：当前天气

4 行自适应垂直布局，行高 = 自然高度，间距自动均分：

| 行 | 元素 | 位置 X | 字体 | 内容 |
|----|------|--------|------|------|
| Row1 | 城市名 | CURR_CITY_X=20 | zh_font_16 | `南京` |
| Row2 | 当前温度 | CURR_TEMP_X=20 | montserrat_48 | `1` (大字号) |
| Row2 | ℃ 单位 | 温度右侧 | montserrat_24 + celsius_marker | ` C` (marker 画°圆圈) |
| Row3 | 天气图标 | CURR_ICON_X=20 | qweather_icons_36 | `雾` (字体编码) |
| Row3 | 天气描述 | CURR_TEXT_X=62 | zh_font_16 | `雾` |
| Row4 | 今日温度范围 | TODAY_RANGE_X=20 | zh_font_16 + celsius_marker | `-3°C/2°C` (最低/最高) |

**布局算法**: 测量所有 label 自然高度后，5 个间距均分剩余空间
```
available = FORECAST_BOTTOM_Y - FORECAST_TOP_Y - FORECAST_PAD * 2 = 160px
gap = (available - sum_rows) / 5
y = FORECAST_TOP_Y + FORECAST_PAD + gap
```

---

## Forecast Cards：6 天预报

6 列水平卡片，固定 X 坐标：

```
CARD_X = [138, 180, 222, 264, 306, 348]  (间距 42px)
CARD_W = 34px
```

每张卡片 4 行（日期 / 图标 / 描述 / 温度范围），自然高度测量后垂直均分：

| 行 | 字体 | 内容示例 |
|----|------|---------|
| 日期 | zh_font_16 | `周三\n16` (换行) |
| 图标 | qweather_icons_36 | 天气图形 |
| 描述 | zh_font_16 | `雾` / `小雨` / `晴` |
| 温度范围 | montserrat_14 | `-3/2` |

**Y 布局算法**: 同 Left Column，测量自然高度 +均分剩余间距

---

## Detail Rows：环境 + 天文

### Row1 (Y=202)：三列等分

| 列 | X | 内容 | 字体 | 数据来源 |
|----|---|------|------|---------|
| AQI | 20 | `AQI 70 良` | zh_font_16 | QWeather `/airquality/v1/current` |
| 湿度 | 148 | `湿度 86%` | zh_font_16 | forecast[0].humidity |
| 风力 | 277 | `西南风 1-3级` | zh_font_16 | forecast[0].windDir + windScale |

### Row2 (Y=224)：三列等分

| 列 | X | 内容 | 字体 | 数据来源 |
|----|---|------|------|---------|
| 日出 | 20 | `日出 06:58` | zh_font_16 | forecast[0].sunrise |
| 日落 | 148 | `日落 17:02` | zh_font_16 | forecast[0].sunset |
| 距日出 | 277 | `距日出 11:00` | zh_font_16 | 本地时间 + 日出/日落计算 |

**距日出/日落计算**:
- 如果当前时间在今天日出前 → 距今日日出
- 如果当前时间在今日日出后日落前 → 距今日日落（显示 "距日落"）
- 如果当前时间在今日日落之后 → 距明日日出

---

## Alert + Advice

| 区域 | Y | 宽度 | 字体 | 内容 | 数据来源 |
|------|---|------|------|------|---------|
| 预警 | 246 | 360px | zh_font_16 | `预警 {headline}` | QWeather `/weatheralert/v1/current` |
| 建议 | 272 | 360px | zh_font_16 (WRAP) | 智能文案 | 本地算法（温度/湿度/风力触发） |

**预警策略**: 只取最严重的一条（index 0），API 返回的 `headline` 完整展示
**预警缓冲区**: `kAlertTitleLen = 96` 字节（支持 32 个完整汉字）

**建议触发规则**:
```
if windScale >= 6           → "今日风力较大，注意高空坠物。"
if tmax >= 30 && humidity >= 70 → "天气闷热，注意防暑补水。"
if humidity <= 30            → "空气干燥，注意补水润唇。"
if humidity >= 85            → "空气潮湿，衣物注意防潮。"
default                      → 根据季节/日期生成通用建议
```

---

## 数据源

### 和风天气 API（6 个接口串行调用）

| 接口 | URL | 用途 | DataContext 目标 |
|------|-----|------|------------------|
| 实时天气 | `/v7/weather/now` | 当前温度、图标、描述、湿度 | weatherTemp, weatherIcon, weatherDesc, weatherHumidity |
| 7天预报 | `/v7/weather/7d` | 6天日期/图标/描述/温度/湿度/风向/日出/日落 | forecast[0..5] + sunrise + sunset |
| 空气质量 | `/airquality/v1/current` | AQI + 等级 | air.aqi, air.category |
| 天气预警 | `/weatheralert/v1/current` | 预警 headline | alert.active, alert.count, alert.titles[] |
| 日出日落 | `/v7/astronomy/sun` | 今日精确日出/日落 | sunrise, sunset (覆盖 forecast[0]) |

**调用顺序**: now → 7d → air → alert → astronomy，同一次 HTTPS session 串行请求

---

## 技术实现要点

### 布局测量与自适应

```cpp
// 先设置文本 → 再测量自然高度 → 计算均分间距 → 设位置
lv_obj_refr_size(s_lbl_city);
int city_h = lv_obj_get_height(s_lbl_city);
// ... 测量所有行 ...
int gap = (available - sum_rows) / (rows + 1);
// 逐行设位置
```

**关键**: 布局位置**每次 render 都重算**，避免首次渲染时 label 停留在 (0,0) 默认位置

### 6 天预报 X 坐标固定

```cpp
constexpr int CARD_X[6] = {138, 180, 222, 264, 306, 348};
// 固定在 FORECAST_TOP_Y=22 创建，render 时只重设 Y 位置
```

### 温度范围格式

```cpp
snprintf(buf, sizeof(buf), "%.0f°C/%.0f°C", weatherTempMin, weatherTempMax);
// 最低/最高 顺序（与时钟页信息栏一致）
```

### 预警截断修复

`kAlertTitleLen` 从 48 字节 → 96 字节，避免 UTF-8 多字节字符被 `snprintf` 截断最后一字节（如 "预警江苏省气象台发布道路结冰黄色预警" → 最后 "警" 字被截成半个 "预"）

---

## 刷新策略

| 区域 | 刷新频率 | 触发 |
|------|----------|------|
| 主体布局 | 每次页面 render | pageMgr.update() |
| 温度/图标/描述 | weatherVersion 变化时 | 天气 task 拉完 API 递增 version |
| 预警 | 同天气版本 | 跟随 weatherTask 周期 |
| 距日出倒计时 | 每次 render | 本地时间计算，无需网络 |

---

## 关键文件

```
src/
├── pages/
│   ├── page_weather.h         # 类声明
│   └── page_weather.cpp       # setup + render + layout (24KB)
├── core/
│   ├── data_context.h         # DataContext + ForecastDay + AlertInfo 结构体
│   ├── data_provider.cpp      # QWeather 6 接口串行 fetch
│   ├── system_tasks.cpp       # weather_task RTOS 任务（周期调度+重试）
│   └── app_event_group.cpp    # 事件组（WiFiConnected/ForceRefresh/NtpDaily）
└── hal/
    └── geo_lookup.cpp         # GeoAPI 城市搜索
```

---

## 关键依赖版本

| 库 | 版本 | 用途 |
|----|------|------|
| LVGL | v9.x | UI 框架 |
| ArduinoJson | **v6.21.0** | JSON 解析（锁定 v6，避免 v7 deprecated 警告） |
| ESP-IDF | v5.x | esp_http_client + gzip miniz 解压 |

---

## 构建配置 (platformio.ini)

```ini
build_flags =
    -DBOARD_HAS_PSRAM
    -DARDUINO_USB_MODE=1
    -DARDUINO_USB_CDC_ON_BOOT=1
    -DARDUINO_LOOP_STACK_SIZE=16384

lib_deps =
    bblanchon/ArduinoJson@^6.21.0
    tzapu/WiFiManager
    lvgl/lvgl@^9.0.0
```

---

*文档版本：v1.0 · 更新日期：2026-12-16 · 天气页完整实现 + RTOS Task 体系 + API 对接全部打通*