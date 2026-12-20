# 页面三：日历 (page_calendar)

## 屏幕规格
- Waveshare ESP32-S3-RLCD-4.2"
- **分辨率**: 400 × 300 px
- **UI 框架**: LVGL v9

---

## 屏幕分区

```
y=0   ~ 22:   顶栏 (kTopBarH=22, 含 1px 分隔线)
y=23  ~ 24:   分隔线 (kSepH=1)
y=24  ~ 300:  Canvas 日历主体 (全屏宽, 276px 高)
```

**整个页面是单个 LVGL canvas**，所有元素（月份标题、星期栏、日期网格、底部宜忌）都用 `lv_canvas_set_px()` 逐像素绘制。

---

## Canvas 布局参数

```cpp
// page_calendar.cpp
constexpr int kCanvasX = 0;
constexpr int kCanvasY = kTopBarH + kSepH;  // 23 + 1 = 24
constexpr int kCanvasW = 400;
constexpr int kCanvasH = 300 - kCanvasY;    // 276

constexpr int kCalWeekdays = 7;     // 日 一 二 三 四 五 六
constexpr int kCalVisibleRows = 6;  // 6 行日期网格
constexpr int kCalCellY = 32;       // 网格起始 y（给星期栏腾位置）
constexpr int kCalCellH = (kCanvasH - kCalCellY - 2) / kCalVisibleRows;  // ≈ 40px
constexpr int kCalCellW = kCanvasW / kCalWeekdays;                       // ≈ 57px
```

---

## Canvas 三行结构

```
y=0   ~ 32:    月份标题 + 导航（"2026年12月" + ← →）
y=32  ~ 52:    星期栏（日 一 二 三 四 五 六）
y=52  ~ 274:   6×7 日期网格（cell ≈ 57×40）
y=274 ~ 276:   底部宜忌摘要（"宜: ... 忌: ..."）
```

---

## 日期单元格绘制

### 网格坐标
```cpp
int cell_x = col * kCalCellW;
int cell_y = kCalCellY + kWeekRowH + row * kCalCellH;
// col = 0..6, row = 0..5
```

### 当日高亮
- 黑底白字（反转色）
- 绘制顺序：先画矩形背景 → 再画日期数字 → 再画农历小字

### 农历节日 / 节气
- 在日期下方画小徽章（圆角矩形 + 文字）
- 优先级：农历节日 > 节气 > 公历节日

### 上下月补位
- 当月首尾的上个月/下个月日期用**浅灰色**绘制（亮度 50%）
- 农历信息省略

---

## 底部宜忌摘要

- 位置：canvas 底部最后一行下方
- 字体：zh_font_16
- 格式：`宜: 除服 疗病 出行...  忌: 求官 上任 开张...`
- 数据来源：DataContext.almanacYi / almanacJi（天行老黄历 API）

---

## Canvas buffer

```cpp
// PSRAM 分配（大 buffer）
canvas_buf_ = (lv_color_t*)heap_caps_malloc(
    kCanvasW * kCanvasH * sizeof(lv_color_t),
    MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT
);
// 400 × 276 × 2 = ~216KB RGB565
```

---

## 数据源

| 数据 | 来源 | 更新周期 |
|------|------|----------|
| 日期 / 农历 | DataContext.local (struct tm) + Lunar 库 | 1s（data_task） |
| 宜忌 / 冲煞 / 节气 / 节日 | DataContext.almanac*（天行 `/lunar/index`） | 1 天（weather_task 末尾串行调用，almanacRefreshMs 限速） |
| 当日高亮 | DataContext.local.tm_mday 对比 | 每次 render |

---

## 技术实现要点

### Canvas 全量重绘策略
每次 render 时：
1. `lv_canvas_fill_bg(canvas_, lv_color_white(), LV_OPA_COVER)` — 全清白底
2. 逐行逐列画日期单元格（先背景再前景）
3. 画底部宜忌摘要
4. `lv_obj_invalidate(canvas_)` 触发 LVGL flush

**优点**：逻辑简单，不需要局部重绘计算
**缺点**：每帧刷 ~216KB SPI 数据（RLCD 能承受）

### 日期转农历
本地 C++ 库 `utils/lunar.cpp::Lunar::solarToLunar()`，零网络依赖。

### 月份翻页
- S1 双击 → 上一月
- S1 三击 → 下一月
- 或者长按组合（具体看 `hal/buttons.cpp` button_task 事件分发）

---

## 刷新策略

| 区域 | 刷新频率 | 触发 |
|------|----------|------|
| 日期网格 | 每次 render | pageMgr.update() |
| 宜忌摘要 | almanacVersion 变化时 | 天行 API 刷新后 +1 version |
| 当日高亮切换 | NtpDailyBit EventBit | 日期变更时触发 |

---

## 关键文件

```
src/
├── pages/
│   ├── page_calendar.h       # 类声明（canvas + 双缓冲 buffer）
│   └── page_calendar.cpp     # setup + canvas 全量重绘渲染（7KB）
├── utils/
│   ├── lunar.h/cpp          # 农历算法（solarToLunar）
│   └── cal_layout.h/cpp     # 日历布局计算辅助（kCalCellW/H 等）
```

---

*文档版本：v1.0 · 更新日期：2026-12-17 · 日历页实现完成*