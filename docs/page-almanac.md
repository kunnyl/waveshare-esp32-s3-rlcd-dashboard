# 页面四：老黄历 (page_almanac)

## 屏幕规格
- Waveshare ESP32-S3-RLCD-4.2"
- **分辨率**: 400 × 300 px
- **UI 框架**: LVGL v9

---

## 屏幕分区

```
y=0   ~ 22:   顶栏 (kTopBarH=22)
y=23  ~ 24:   分隔线 (1px)
y=24  ~ 36:   上留白 14px（root_ 前）
y=36  ~ 287:  root_ (0,36) 400×251
y=287 ~ 300:  下留白 13px

root_ 内部分区（双栏布局）:
  ┌─ 左栏 [0..144] 144px ─┐  ┌─ 右栏 [144..399] 256px ─┐
  │ 2026年12月 (24px)      │  │ 农历 十一月初九 仲冬 (24px)│
  │                        │  │ 乙丑日 纳音: 海中金        │
  │    17 (大数字 92px)    │  │ ■宜 除服 疗病 出行...      │
  │    黑体 LVGL 字体      │  │ ■忌 求官 上任 开张...      │
  │                        │  │ ─── 分割线 ───             │
  │ 十一月 (24px)          │  │ 喜神:西北 福神:西南...     │
  │ 星期四                 │  │ 阳贵:西南 阴贵:正北        │
  │ ■腊八节 (节日徽章)     │  │ 冲煞 牛日冲(己未)羊        │
  │ 丙午年 马              │  │ 星宿 北方斗木獬-吉          │
  │                        │  │ ┌─ 胎神框 (自适应高) ─┐  │
  └────────────────────────┘  │ │ 今日胎神 碓磨莫移动... │  │
                              │ └──────────────────────────┘  │
                              └───────────────────────────────┘
```

---

## 左栏元素坐标（root_ 内相对坐标）

| 元素 | 字体 | x | y | 宽 | 说明 |
|------|------|---|---|----|------|
| lbl_year_month_ | zh_font_16 (16px) | 6 | 0 | 132 | 年月标题，居中 |
| lbl_big_day_ | digit_92 (92px) | 0 | 37 | 144 | 公历日，居中于年月底与十一月顶之间 |
| lbl_lunar_month_ | zh_lunar_24 (24px) | 6 | 122 | 132 | 农历月份 |
| lbl_weekday_ | zh_font_16 (16px) | 6 | 150 | 132 | 星期 |
| lbl_festival_badge_ | zh_font_16 (16px) | 居中 | 170 | AUTO | 节日徽章（黑底白字圆角） |
| lbl_gz_year_ | zh_font_16 (16px) | 6 | 204 | 132 | 干支年 + 生肖 |

### 大数字居中算法

```
年月 "2026年12月"   y=0, line_height≈19 → 底部 ≈ y=19
"十一月"            y=122               → 顶部 = y=122
中间空隙: 122 - 19 = 103px
digit_92 line_height = 66
居中 y = 19 + (103 - 66) / 2 = 37
```

### 节日徽章逻辑
```cpp
const char* fest = nullptr;
if (strlen(ctx.almanacLunarFestival) > 0) fest = ctx.almanacLunarFestival;
else if (strlen(ctx.almanacJieqi) > 0)     fest = ctx.almanacJieqi;
else if (strlen(ctx.almanacFestival) > 0)  fest = ctx.almanacFestival;
// 优先级: 农历节日 > 节气 > 公历节日
// 无节日 → LV_OBJ_FLAG_HIDDEN 隐藏（下方元素不自动上移，固定 gap）
```

---

## 右栏元素坐标

| 元素 | 字体 | x | y (root_内) | 说明 |
|------|------|---|-------------|------|
| lbl_r_title_ | zh_lunar_24 (24px) | 146 | 32 | "农历 十一月初九 仲冬" |
| lbl_r_ganzhi_ | zh_font_16 (16px) | 146 | 62 | "乙丑日 纳音: 海中金" |
| lbl_yi_badge_ + lbl_yi_val_ | zh_font_16 | 146 | 82 | 宜徽章 + 值 |
| lbl_ji_badge_ + lbl_ji_val_ | zh_font_16 | 146 | 102 | 忌徽章 + 值 |
| divider_ | 1px | 144 | 136 | 水平分割线 |
| lbl_shenwei_a_ | zh_font_16 | 146 | 148 | 神位第一行 |
| lbl_shenwei_b_ | zh_font_16 | 146 | 168 | 神位第二行 |
| lbl_chongsha_ | zh_font_16 | 146 | 188 | 冲煞 |
| lbl_xingsu_ | zh_font_16 | 146 | 208 | 星宿 |
| lbl_taishen_box_ + lbl_taishen_ | zh_font_16 | 146 | 228 | 胎神（框内自适应高度） |

---

## API 字段 → UI 映射

### 基础信息行

| UI 显示 | DataContext 字段 | 格式化 |
|---------|------------------|--------|
| 左栏年月 "2026年12月" | `local.tm_year`, `local.tm_mon` | `snprintf("%d年%02d月", year, mon+1)` |
| 左栏大数字 "17" | `local.tm_mday` | `snprintf("%d", mday)` → **digit_92 字体** |
| 左栏农历月份 "十一月" | `almanacLunarMonthAlt` | 直接显示 → **zh_lunar_24 字体** |
| 左栏星期 "星期四" | `local.tm_wday` | 查 `kWeekdaysZh[]` → zh_font_16 |
| 左栏干支生肖 "丙午年 马" | `almanacGanzhiYear`, `almanacShengxiao` | 拼接 |
| 右栏标题 "农历 十一月初九 仲冬" | `almanacLunarMonthAlt`, `almanacLunarDay`, `almanacJianshen` | 拼接 → **zh_lunar_24 字体** |
| 右栏干支 "乙丑日 纳音: 海中金" | `almanacGanzhiDay`, `almanacWuxingNaDay` | 拼接 |

### 宜忌

| UI 显示 | DataContext 字段 | 徽章 |
|---------|------------------|------|
| ■宜 + 值 | `almanacYi` | `make_badge(parent, "宜", true)` 黑底白字 |
| ■忌 + 值 | `almanacJi` | 同上 |

### 神位字段拆分

天行 API 返回一个字段 `shenwei`，可能带前缀 `"吉神方位 "`。用 `split_shenwei()` 按 **"阳贵"关键词** 拆成两行（不是按字符数）：

```cpp
// src/pages/page_almanac.cpp:60-91 split_shenwei()
// 1. trim 两端空格 + 去掉 "吉神方位/贵神方位/吉神/贵神" 前缀
// 2. 用 strstr("阳贵") 找到分割点
// 3. 第一行: "喜神:西北 福神:西南 财神:正东"
//    第二行: "阳贵:西南 阴贵:正北"
// 4. 如果没有 "阳贵" 关键词 → 全部放第一行
split_shenwei(ctx.almanacShenwei, swa, sizeof(swa), swb, sizeof(swb));
// → lbl_shenwei_a_ = swa, lbl_shenwei_b_ = swb（空则隐藏）
```

### 冲煞 + 纳音 + 星宿

| UI 显示 | DataContext 字段 | 格式化 |
|---------|------------------|--------|
| "冲煞 牛日冲(己未)羊 岁煞东" | `almanacChong`, `almanacSha` | `snprintf("冲煞 %s 岁煞%s", chong, sha)` |
| "星宿 北方斗木獬-吉" | `almanacXingsu`, `almanacJianshen` | 拼接 |

### 胎神（换行 + 自适应高度）

天行 API 返回长文本，用 `wrap_taishen()` 处理：
```cpp
// src/pages/page_almanac.cpp:93-107 wrap_taishen()
// 1. 找最后一个 ',' 或 '、' 的位置
// 2. 在该分隔点断行：前半段 + \n + 后半段
// 3. 加 "今日胎神 " 前缀
// → "今日胎神 碓磨莫移动,厕道莫修移,\n厨灶莫相干胎神在外东南停留6天"
wrap_taishen(ctx.almanacTaishen, wrapped, sizeof(wrapped));
// → 框内显示带换行的胎神文本，框高度固定 48px（2 行高度）
```

### 节日徽章

优先级判断（代码逻辑）：
```
1. almanacLunarFestival ("腊八节" 等农历节日)
2. almanacJieqi ("冬至" 等节气)
3. almanacFestival ("圣诞节" 等公历节日)
```
三者都空 → 徽章隐藏。

---

## 字体体系

| 字体 | 大小 | 用途 | 字符集 | Flash |
|------|------|------|--------|-------|
| zh_font_16 | 16px | 正文（宜忌值、神位、冲煞、星宿、胎神） | 全量汉字 | ~1.2MB |
| **zh_lunar_24** | 24px | 左栏农历月份 + 右栏标题 | 农 历 初 正 冬 腊 月 日 年 孟 仲 季 春 夏 秋 冬 一~十 廿 空格 | **14KB** |
| **digit_92** | 92px | 左栏大公历日数字 | 0-9 | **21KB** |

### 字体生成命令

```bash
# zh_lunar_24 (24px 农历汉字子集)
lv_font_conv --font "C:\Windows\Fonts\simhei.ttf" --size 24 --bpp 1 \
  --symbols "农历初正冬腊月日年孟仲季春夏秋冬一二三四五六七八九十廿 " \
  --format lvgl --lv-include lvgl.h --lv-font-name zh_lunar_24 \
  -o src/assets/zh_lunar_24.c

# digit_92 (92px 黑体数字)
lv_font_conv --font "C:\Windows\Fonts\simhei.ttf" --size 92 --bpp 1 \
  --symbols "0123456789" \
  --format lvgl --lv-include lvgl.h --lv-font-name digit_92 \
  -o src/assets/digit_92.c
```

**bpp=1** 关键：单色压缩，体积比默认 bpp=4 小 4 倍。

### LVGL 字体 vs 位图字体

| 维度 | LVGL 自定义字体 (digit_92) | 位图字体 (DsegFont kDSEG84) |
|------|---------------------------|----------------------------|
| 渲染 | `lv_label_set_text()` 一行 | `draw_dseg_text()` 逐像素画 canvas |
| 内存 | **0**（无 buffer） | 需要 canvas buffer（27KB） |
| Flash | 21KB（LVGL fmt_txt 格式开销） | ~5KB（极简结构体 + 原始像素） |
| 字距 | LVGL 自动 advance_width | 手动计算 total_adv 做居中 |
| 可靠性 | 大尺寸（>48px）可能渲染失败 | 永远稳定 |

**结论**：ESP32-S3 + RLCD 场景下，LVGL 自定义字体（bpp=1 + 字符子集）是最优方案。之前 96px 字体失败是因为**没设 bpp=1** 而非技术路线问题。

---

## 绝对坐标布局原则

所有元素硬编码坐标，不使用 LVGL flex/flow。

**原因**：
- ESP32-S3 性能有限，flex 布局计算有开销
- RLCD 页面元素少（20~30 个控件），手动坐标简单可靠
- 绝对定位避免 flex 嵌套冲突（之前踩过坑）

**基准**：
```
root_ 上留白: 14px  (topbar 底 → root_ 顶)
root_ 下留白: 13px  (root_ 底 → 屏幕底)
左栏宽度:    144px
右栏起点 x:   146px
右栏宽度:    250px
```

---

## 徽章样式

```cpp
// 深色阴刻徽章（黑底白字圆角）
lv_obj_t* make_badge(lv_obj_t* parent, const char* text, bool dark);
// dark=true  → 背景 black, 文字 white, radius=4
// dark=false → 背景 white, 文字 black, 1px 边框
```

用于：宜/忌/节日徽章。

---

## 数据源

### 天行老黄历 API

```
GET https://apis.tianapi.com/lunar/index?key={key}&date=YYYY-MM-DD
```

完整字段映射见 `docs/API_REFERENCE.md` 第二节。

### DataContext 字段总览

```
almanacValid          bool     API 是否返回 code=200
almanacVersion        uint32_t fetch 成功 +1（UI 据此刷新）
almanacDate           char[12] API 请求日期
almanacYi             char[80] 宜（原始 API 字段 fitness）
almanacJi             char[80] 忌（原始 API 字段 taboo）
almanacChong          char[32] 冲煞
almanacSha            char[24] 岁煞
almanacShenwei        char[80] 神位（喜神:西北 福神:西南 ...）
almanacXingsu         char[32] 星宿
almanacJianshen       char[16] 纳音 / 干支辅助
almanacPengzu         char[32] 彭祖百忌（预留）
almanacGanzhiDay      char[8]  日干干支
almanacGanzhiYear     char[8]  年干支
almanacGanzhiMonth    char[8]  月干支
almanacShengxiao      char[8]  生肖
almanacLunarMonth     char[16] 农历月（数字）
almanacLunarMonthAlt  char[16] 农历月（正/二/三...）
almanacLunarDay       char[16] 农历日（初一/初二/...）
almanacWuxingNaDay    char[16] 纳音五行
almanacTaishen        char[120] 胎神位置
almanacFestival       char[16] 公历节日
almanacLunarFestival  char[16] 农历节日
almanacJieqi          char[16] 节气
almanacConstellation  char[16] 星座
```

### 更新周期
- **1 天**（86400000ms）
- `DeviceConfig.almanacRefreshMs = 86400000`
- 当前：复用 weather_task（同一次 fetch 串行调用），后期独立 almanac_task

---

## 刷新策略

| 区域 | 刷新频率 | 触发 |
|------|----------|------|
| 全部静态元素 | 每次 render | pageMgr.update() |
| 文本内容 | almanacVersion 变化时 | 天行 API fetch 成功 +1 |
| 大数字 canvas | 同文本内容 | 普通 lv_label，自动走 LVGL 刷新路径 |

---

## 关键文件

```
src/
├── pages/
│   ├── page_almanac.h            # 类声明（20+ lv_obj_t* 成员）
│   └── page_almanac.cpp          # setup + build_static_ui + render（461行）⭐ 完整实现
├── assets/
│   ├── digit_92.c                # 92px 黑体数字（bpp=1, 21KB）
│   ├── zh_lunar_24.c             # 24px 农历汉字子集（bpp=1, 14KB）
│   ├── zh_font_16.c              # 基础中文 ~1.2MB
│   └── lv_font_custom.h          # 字体 extern 声明入口
├── hal/
│   └── top_bar.cpp               # 顶栏复用（所有页面共用）
├── core/
│   ├── data_context.h            # almanac* 22 字段完整定义
│   └── data_provider.cpp         # fetch_tianapi_almanac() 已实现 ⭐
└── utils/
    ├── config_store.h            # DeviceConfig.almanacKey 字段
    └── lunar.h/cpp               # 本地农历算法（部分字段本地算）
```

---

## 技术债 / 待优化

| # | 事项 | 优先级 | 备注 |
|---|------|--------|------|
| ~~D1~~ | ~~天行 API fetch 未实现~~ | ✅ 已修 | `fetch_tianapi_almanac()` 已实现，weather_task 末尾串联调用（2026-12-17） |
| ~~D2~~ | ~~无天行 Key fallback~~ | ✅ 已修 | `DeviceConfig.almanacKey` + Preferences `"alm_key"` 持久化（2026-12-17） |
| D3 | 天行字段名和 DataContext 不一致 | 低 | API 原始 `fitness/taboo` → `almanacYi/almanacJi`（有代码 fallback 处理） |
| D4 | 节日徽章隐藏时下方元素不自动上移 | 低 | 当前固定 gap，视觉上没明显问题 |
| D5 | 天行 fetch 无独立 task | 低 | 复用 weather_task（30min 同周期），内部靠 `almanacRefreshMs=1天` 自动限速 |
| D6 | 星宿字段天行可能不返回 | 低 | 代码有 fallback 到 `xingsu | xingxiu`，空值时页面显示为空行 |

---

## 踩坑记录

| 日期 | 问题 | 根因 | 解决方案 |
|------|------|------|----------|
| 2026-12-17 | 96px Inter 字体渲染失败 | 大尺寸 glyph bitmap + bpp=4 内存分配异常 | 换用 bpp=1 + simhei.ttf + digit_92（实际 line_height=66px，不是 92px） |
| 2026-12-17 | 右栏标题方框乱码 | zh_lunar_24 缺"空格"和"廿"字 | 重新生成补全字符集 |
| 2026-12-17 | 节日徽章居中偏移 | `lv_label_set_text()` 后立即 `lv_obj_get_width()`，LVGL 布局未刷新 | 加 `lv_refr_now(NULL)` 强制刷新后再取宽度 |
| 2026-12-17 | 大数字 y 坐标偏上 | 按 `--size 92` 当作实际像素高度，实际 line_height=66 | 读 glyph_dsc[] 拿到真实 box_h ≈ 65px，重新算居中 |

---

*文档版本：v1.0 · 更新日期：2026-12-17 · 老黄历页面实现完成 · 大数字 LVGL 字体方案确定 · zh_lunar_24 + digit_92 字体生成*