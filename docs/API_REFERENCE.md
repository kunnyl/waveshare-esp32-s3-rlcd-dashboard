# Dashboard API 参考

> 已验证可用（2026-12-17 更新）

---

## 一、和风天气（天气 + GeoAPI + 空气质量 + 预警 + 日出日落）

### 基础信息
- 平台：和风天气开发平台（dev.qweather.com）
- 认证方式：API Key（`key` 参数）
- 协议：HTTPS
- 返回：UTF-8 JSON
- **所有 API 共用同一个 host 和 key**
- **实际 host**: `mb54e7wjcj.re.qweatherapi.com`（SDK 动态分配）
- **ArduinoJson 版本**: **v6.21.0**（锁定，避免 v7 deprecated 警告）

---

### 1.1 GeoAPI 城市搜索（Geocoder）

用户输入城市名 → 返回 LocationID + 经纬度 → 后续天气 API 用 LocationID 查询（精度更高）

```
GET https://{host}/geo/v2/city/lookup?location={城市名}&number=5&range=cn&key={key}
```

**实际测试（南京）：**
```
https://mb54e7wjcj.re.qweatherapi.com/geo/v2/city/lookup?location=南京&number=5&range=cn&key=...
→ code="200"
→ location[0] = { name:"南京", id:"101190101", lat:"32.04155", lon:"118.76741", adm1:"江苏省", adm2:"南京", rank:"11" }
```

**代码调用** `src/hal/geo_lookup.cpp::GeoLookup::query()`：
```cpp
snprintf(url, sizeof(url),
    "https://%s/geo/v2/city/lookup?location=%s&number=5&range=cn&key=%s",
    cfg.qweatherHost, encodedCity, cfg.qweatherKey);
```

**返回字段（取 rank 最小的 location[0]）：**
| 字段 | 说明 | DeviceConfig 目标 |
|------|------|------------------|
| name | 城市名 | `location` |
| id | LocationID | `locationId` |
| lat | 纬度 | `latitude` |
| lon | 经度 | `longitude` |

---

### 1.2 实时天气 now

```
GET https://{host}/v7/weather/now?location={locationId}&key={key}
```

**返回结构（官方 2026-12-16 实测）**：
```json
{
  "code": "200",
  "updateTime": "2020-06-30T22:00+08:00",
  "now": {
    "obsTime": "2020-06-30T21:40+08:00",
    "temp": "24",
    "feelsLike": "26",
    "icon": "101",
    "text": "多云",
    "wind360": "123",
    "windDir": "东南风",
    "windScale": "1",
    "windSpeed": "3",
    "humidity": "72",
    "precip": "0.0",
    "pressure": "1003",
    "vis": "16",
    "cloud": "10",
    "dew": "21"
  }
}
```

返回字段映射：
| JSON 字段 | DataContext 目标 | 备注 |
|-----------|------------------|------|
| now.icon | weatherIcon | string "101" |
| now.text | weatherDesc | string "多云" |
| now.temp | weatherTemp | ArduinoJson 自动 string→float |
| now.humidity | weatherHumidity | 同上 |
| now.feelsLike | weatherFeels | 体感温度 |

---

### 1.3 7 天预报 daily

```
GET https://{host}/v7/weather/7d?location={locationId}&key={key}
```

**返回结构（官方 2026-12-16 实测）**：
```json
{
  "code": "200",
  "daily": [
    {
      "fxDate": "2021-11-15",
      "sunrise": "06:58",
      "sunset": "16:59",
      "tempMax": "12",
      "tempMin": "-1",
      "iconDay": "101",
      "textDay": "多云",
      "iconNight": "150",
      "textNight": "晴",
      "windDirDay": "东北风",
      "windScaleDay": "1-2",
      "humidity": "65"
    }
  ]
}
```

返回字段映射：
| JSON 字段 | DataContext 目标 | 备注 |
|-----------|------------------|------|
| daily[i].fxDate | forecast[i].date | 格式 "2021-11-15" (带横杠) |
| daily[i].iconDay | forecast[i].icon | **iconDay 不是 icon** |
| daily[i].textDay | forecast[i].desc | **textDay 不是 text** |
| daily[i].tempMin | forecast[i].tempMin | |
| daily[i].tempMax | forecast[i].tempMax | |
| daily[i].humidity | forecast[i].humidity | |
| daily[i].windDirDay | forecast[i].windDir | |
| daily[i].windScaleDay | forecast[i].windScale | |
| daily[i].sunrise | forecast[i].sunrise | 纯 HH:MM 格式 |
| daily[i].sunset | forecast[i].sunset | 同上 |

---

### 1.4 空气质量 airquality ⭐

```
GET https://{host}/airquality/v1/current/{lat}/{lon}?lang=zh&key={key}
```

**⚠️ indexes[0] 简化策略**：和风 API 将当地/语言最相关的标准 AQI 放在 indexes 数组第一个位置，代码直接取 `indexes[0]`，不遍历匹配 code。

**DataContext 目标**：
| 路径 | 字段 | 说明 |
|------|------|------|
| indexes[0].aqiDisplay | air.aqi | 优先取 aqiDisplay |
| indexes[0].category | air.category | 配合 lang=zh 返回中文等级 |

---

### 1.5 天气预警 weatheralert ⭐

```
GET https://{host}/weatheralert/v1/current/{lat}/{lon}?key={key}
```

**⚠️ 无顶层 `code` 字段**，用 `metadata.zeroResult == false` 判断是否有数据

**DataContext 目标**：
| 路径 | 字段 | 说明 |
|------|------|------|
| alerts.size() | alert.count | 最多 kMaxAlerts=3 |
| alerts[i].headline | alert.titles[i] | 缓冲区 kAlertTitleLen=96 (支持 32 汉字) |

---

### 1.6 日出日落 astronomy/sun ⭐

```
GET https://{host}/v7/astronomy/sun?location={locationId}&date=YYYYMMDD&key={key}
```

**⚠️ sunrise/sunset 是顶层字段，不是数组**

**DataContext 目标**：
| 路径 | 处理 | 目标 |
|------|------|------|
| docSun["sunrise"] | 找到 'T' 后截 `.5s` → "06:58" | ctx.sunrise |
| docSun["sunset"] | 同上 | ctx.sunset |

---

### 和风 API 调用顺序（同一次 fetch）

```
fetch_qweather(ctx, cfg)
 ├─ 1. /v7/weather/now          → 当前温度/湿度/描述
 ├─ 2. /v7/weather/7d           → 6天预报 + forecast 日出日落
 ├─ 3. /airquality/v1/current   → AQI
 ├─ 4. /weatheralert/v1/current → 预警
 └─ 5. /v7/astronomy/sun        → 精确日出日落（覆盖 forecast[0]）
```

---

## 二、老黄历（天行 API）⭐ 完整字段映射 + 实测代码

### 基础信息
- 平台：天行数据（tianapi.com）
- 接口：`/lunar/index`
- 认证方式：`key` 参数（DeviceConfig.almanacKey）
- 协议：HTTPS GET
- 返回：UTF-8 JSON
- **刷新周期**：1 天（86400000ms）
- **代码位置**：`src/core/data_provider.cpp:548-636 fetch_tianapi_almanac()`

### URL 模板
```
GET https://apis.tianapi.com/lunar/index?key={key}&date=YYYY-MM-DD
```

### DeviceConfig 配置
```cpp
// src/utils/config_store.h:18
char almanacKey[33] = "";   // 33字节，Preferences key="alm_key"
```

---

### 天行 API 实际返回结构（2026-12-17 实测）

**⚠️ 天行 API 返回结构和和风不同**：顶层是 `result` 对象（不是数组！），`code` 是 int 不是 string。

```json
{
  "code": 200,
  "msg": "success",
  "result": {
    "gregoriandate": "2026-12-17",
    "lubarmonth": "十一月",
    "lmonthname": "十一月",
    "lunarday": "初九",
    "lunar_festival": "",
    "festival": "",
    "jieqi": "",
    "tiangandizhiyear": "丙午",
    "tiangandizhimonth": "庚子",
    "tiangandizhiday": "甲子",
    "shengxiao": "马",
    "xingwest": "射手座",
    "weekday": "星期四",
    "Wuxingnaday": "海中金",
    "chongsha": "牛日冲(己未)羊",
    "suisha": "岁煞东",
    "shenwei": "喜神:西北 福神:西南 财神:正东 阳贵:西南 阴贵:正北",
    "fitness": "除服 疗病 出行 拆卸 入宅",
    "taboo": "求官 上任 开张 搬家 探病",
    "taishen": "碓磨莫移动,厕道莫修移,厨灶莫相干胎神在外东南停留6天",
    "pengzu": "甲不开仓财物耗散，子不问卜自惹祸殃"
  }
}
```

---

### 天行字段 → DataContext 完整映射表（代码实测）

| # | 天行 API 实际字段 | 代码 fallback | DataContext 字段 | 缓冲区 | 页面使用 |
|---|------------------|--------------|-----------------|--------|----------|
| 1 | (本地格式化) | — | `almanacDate[12]` | 12B | 日志校验 |
| 2 | `tiangandizhiyear` | — | `almanacGanzhiYear[8]` | 8B | 左栏干支年 |
| 3 | `tiangandizhimonth` | — | `almanacGanzhiMonth[8]` | 8B | 预留 |
| 4 | `tiangandizhiday` | — | `almanacGanzhiDay[8]` | 8B | 右栏 "乙丑日" |
| 5 | `shengxiao` | — | `almanacShengxiao[8]` | 8B | 左栏 "马" |
| 6 | `xingwest` | `constellation` | `almanacConstellation[16]` | 16B | 预留（星座） |
| 7 | `Wuxingnaday` | `wuxingnaday` \| `wuxingjiazi` | `almanacWuxingNaDay[16]` | 16B | 右栏 "纳音: 海中金" |
| 8 | `chongsha` | `chong` | `almanacChong[32]` | 32B | 右栏 "冲煞" |
| 9 | `suisha` | `sha` | `almanacSha[24]` | 24B | 右栏 "岁煞" |
| 10 | `shenwei` | — | `almanacShenwei[80]` | 80B | 右栏神位（split 成两行） |
| 11 | `fitness` | `yi` | `almanacYi[80]` | 80B | 右栏 "宜" 值 |
| 12 | `taboo` | `ji` | `almanacJi[80]` | 80B | 右栏 "忌" 值 |
| 13 | `taishen` | — | `almanacTaishen[120]` | 120B | 右栏胎神框 |
| 14 | `pengzu` | — | `almanacPengzu[32]` | 32B | 预留（彭祖百忌） |
| 15 | `festival` | — | `almanacFestival[16]` | 16B | 节日徽章第三优先级 |
| 16 | `lunar_festival` | — | `almanacLunarFestival[16]` | 16B | 节日徽章第一优先级 |
| 17 | `jieqi` | — | `almanacJieqi[16]` | 16B | 节日徽章第二优先级 |
| 18 | `lubarmonth` | — | `almanacLunarMonth[16]` | 16B | 农历月（数字形式） |
| 19 | `lmonthname` | — | `almanacLunarMonthAlt[16]` | 16B | 左栏 "十一月"（中文月） |
| 20 | `lunarday` | — | `almanacLunarDay[16]` | 16B | 右栏 "初九" |
| 21 | `xingsu` | `xingxiu` | `almanacXingsu[32]` | 32B | 右栏星宿 |
| 22 | `jianshen` | — | `almanacJianshen[16]` | 16B | 右栏 "仲冬"（季节） |

**fallback 说明**：代码使用 ArduinoJson `|` 运算符做多级 fallback，如 `r["xingwest"] | r["constellation"] | ""`，兼容不同天行 API 版本的字段名差异。

---

### 天行字段 → 页面 UI 映射（page_almanac.cpp render()）

| UI 元素 | 显示内容 | 数据字段 | 处理函数 |
|---------|----------|---------|----------|
| 左栏大数字 | `17` | `local.tm_mday` | sprintf → **digit_92 字体** |
| 左栏农历月 | `十一月` | `almanacLunarMonth` | trim → **zh_lunar_24 字体** |
| 左栏干支生肖 | `丙午年 马` | `almanacGanzhiYear` + `almanacShengxiao` | `snprintf("%s年 %s", ...)` |
| 节日徽章 | `腊八节` | `almanacLunarFestival` > `almanacJieqi` > `almanacFestival` | 优先级判断 + 空则 HIDDEN |
| 右栏标题 | `农历 十一月初九 仲冬` | `almanacLunarMonth` + `almanacLunarDay` + `almanacLunarMonthAlt` | 拼接 → **zh_lunar_24 字体** |
| 右栏干支纳音 | `乙丑日 纳音: 海中金` | `almanacGanzhiDay` + `almanacWuxingNaDay` | 拼接 |
| 宜徽章值 | `除服 疗病 出行 拆卸 入宅` | `almanacYi` | trim + `.` → `空格` 替换 + WRAP |
| 忌徽章值 | `求官 上任 开张 搬家 探病` | `almanacJi` | 同上 |
| 神位两行 | 自动按"阳贵"拆 | `almanacShenwei` | `split_shenwei()` |
| 冲煞 | `冲煞 牛日冲(己未)羊 岁煞东` | `almanacChong` + `almanacSha` | 拼接 |
| 星宿 | `星宿 XXX` | `almanacXingsu` | trim + "星宿 " 前缀 |
| 胎神框 | `今日胎神 XXX\nXXX` | `almanacTaishen` | `wrap_taishen()` 自动换行 |

---

### 天行 shenwei 字段拆分算法（代码实测）

天行返回单个长字符串，可能带前缀 `"吉神方位 "`：
```
原始: "吉神方位 喜神:西北 福神:西南 财神:正东 阳贵:西南 阴贵:正北"
```

```cpp
// src/pages/page_almanac.cpp:60-91
static void split_shenwei(const char* src, char* out_a, size_t a_max,
                          char* out_b, size_t b_max) {
    // 1. trim 两端空格
    // 2. 去掉前缀 "吉神方位" / "贵神方位" / "吉神" / "贵神"
    // 3. 按 "阳贵" 关键词拆两行
    //    → 第一行: "喜神:西北 福神:西南 财神:正东"
    //    → 第二行: "阳贵:西南 阴贵:正北"
    // 4. 只有一行时 out_b 留空
}
```

**关键**：不是按字符数拆，而是按"阳贵"这个分割点拆。这样两行都不会太长。

### 天行 taishen 字段换行算法（代码实测）

天行返回最长字段（可达 60+ 汉字），用逗号 `,` 或顿号 `、` 分隔：
```
原始: "碓磨莫移动,厕道莫修移,厨灶莫相干胎神在外东南停留6天"
```

```cpp
// src/pages/page_almanac.cpp:93-107
static void wrap_taishen(const char* src, char* out, size_t maxlen) {
    // 1. 找最后一个 ',' 或 '、' 的位置
    // 2. 在该分隔点断行：前半段 + \n + 后半段
    // 3. 加 "今日胎神 " 前缀
    // → "今日胎神 碓磨莫移动,厕道莫修移,\n厨灶莫相干胎神在外东南停留6天"
    // 胎神框根据实际行数自适应高度
}
```

---

### 天行 API 调用要点（2026-12-17 页面实测总结）

| 事项 | 说明 |
|------|------|
| **顶层字段** | `result` 对象（**不是** `newslist[]` 数组！代码 `doc["result"]`） |
| **code 类型** | int `200`，不是 string `"200"`！（和风是 string） |
| **字段名差异** | 字段名带 `tiangandizi` 前缀（`tiangandizhiyear`），且大小写写法不一致（`Wuxingnaday` 首字母大写） |
| **字段缺失** | `/lunar/index` 不返回 `jianshen`（仲冬/季夏），也不返回 `weekday` 以外的农历辅助字段 |
| **fallback 策略** | 代码中大量使用 ArduinoJson `|` 运算符做多级 fallback，如 `r["Wuxingnaday"] | r["wuxingnaday"] | r["wuxingjiazi"] | ""` |
| **空字段** | 节日/节气字段在无值时返回空字符串 `""`，页面需 strlen > 0 判断 |
| **shenwei 前缀** | 部分返回带 `"吉神方位 "` 前缀，`split_shenwei()` 自动剥离 |
| **宜忌格式化** | 原始字段用 `.` 分隔各事项，页面显示时替换为空格（`for (*p == '.') *p = ' '`） |
| **fetch 时机** | 复用 weather_task 同一次 fetch，在 `ApiProvider::fetch()` 末尾串联调用 |
| **无独立 task** | 天行 fetch 走 weather_task（30min 同周期，API 内部按 almanacRefreshMs=1天 判断跳过） |

---

### DataContext 数据源总览（almanac 部分）

```
DataContext 天行老黄历（weather_task 同周期 · 1天 almanacRefreshMs）
  ├── almanacValid           ← code==200
  ├── almanacVersion         ← fetch 成功 +1
  ├── almanacDate[12]        ← 本地格式化 YYYY-MM-DD
  ├── almanacYi[80]          ← fitness | yi
  ├── almanacJi[80]          ← taboo | ji
  ├── almanacChong[32]       ← chongsha | chong
  ├── almanacSha[24]         ← suisha | sha
  ├── almanacShenwei[80]     ← shenwei
  ├── almanacXingsu[32]      ← xingsu | xingxiu
  ├── almanacJianshen[16]    ← jianshen（仲冬/季夏）
  ├── almanacPengzu[32]      ← pengzu
  ├── almanacGanzhiDay[8]    ← tiangandizhiday
  ├── almanacGanzhiYear[8]   ← tiangandizhiyear
  ├── almanacGanzhiMonth[8]  ← tiangandizhimonth
  ├── almanacShengxiao[8]    ← shengxiao
  ├── almanacWuxingNaDay[16] ← Wuxingnaday | wuxingnaday | wuxingjiazi
  ├── almanacTaishen[120]    ← taishen
  ├── almanacFestival[16]    ← festival
  ├── almanacLunarFestival[16] ← lunar_festival
  ├── almanacJieqi[16]       ← jieqi
  ├── almanacConstellation[16] ← xingwest | constellation
  ├── almanacLunarMonth[16]  ← lubarmonth
  ├── almanacLunarMonthAlt[16] ← lmonthname
  └── almanacLunarDay[16]    ← lunarday
```

---

## 三、Open-Meteo 兜底

QWeather 失败时的备用天气源（免费 + 无 Key）：

```
GET https://api.open-meteo.com/v1/forecast
  ?latitude=LAT&longitude=LON
  &current=temperature_2m,relative_humidity_2m,weather_code,is_day
  &daily=temperature_2m_max,temperature_2m_min
  &timezone=Asia%2FShanghai
```

---

## 四、DataContext 数据源总览（完整更新）

```
DataContext 字段：
  ├── 设备传感器（1s 周期 · data_task）
  │   ├── indoorTemp      ← SHTC3 I2C
  │   ├── indoorHumid     ← SHTC3 I2C
  │   ├── batteryVoltage  ← ADC1 CH3 + 3x 分压
  │   ├── batteryLevel    ← ADC + OCV 9 点查表 + EMA 滤波
  │   └── isUSBPowered    ← 电压阈值锁定 (>4.02V / <3.85V)
  │
  ├── 网络/时间（1s 周期 · data_task）
  │   ├── local (struct tm) ← NTP + 本地计时
  │   ├── epoch            ← NTP
  │   └── wifiRSSI         ← WiFi.RSSI()
  │
  ├── 本地农历（1s 周期 · data_task · 本地计算零网络依赖）
  │   ├── lunarDate        ← Lunar::solarToLunar()
  │   ├── lunarGanZhi      ← Lunar::formatGanZhiStr()
  │   ├── almanacLunarMonth[16]     ← 本地算
  │   ├── almanacLunarMonthAlt[16]  ← 天行 monthalternate 或本地算
  │   ├── almanacLunarDay[16]       ← 本地算
  │   └── almanacJianshen[16]       ← cal_lunar 本地算
  │
  ├── 第三方 API · 和风天气（weather_task · 30min）
  │   ├── weatherValid     ← code=="200"
  │   ├── weatherVersion   ← fetch 成功 +1
  │   ├── weatherCity      ← DeviceConfig.location
  │   ├── weatherIcon      ← now.icon
  │   ├── weatherDesc      ← now.text
  │   ├── weatherTemp      ← now.temp
  │   ├── weatherFeels     ← now.feelsLike
  │   ├── weatherTempMin   ← daily[0].tempMin
  │   ├── weatherTempMax   ← daily[0].tempMax
  │   ├── weatherHumidity  ← now.humidity
  │   ├── weatherWind      ← now.windSpeed
  │   ├── sunrise          ← astronomy/sun (精确)
  │   ├── sunset           ← astronomy/sun (精确)
  │   │
  │   ├── forecast[kForecastDays=6]  ← 7d daily[]
  │   │   ├── date
  │   │   ├── icon
  │   │   ├── desc
  │   │   ├── tempMax / tempMin
  │   │   ├── humidity
  │   │   ├── windDir / windScale
  │   │   └── sunrise / sunset
  │   │
  │   ├── air  ← airquality
  │   │   ├── valid
  │   │   ├── aqi
  │   │   └── category
  │   │
  │   └── alert  ← weatheralert
  │       ├── active
  │       ├── count        (kMaxAlerts=3)
  │       └── titles[][]   (kAlertTitleLen=96)
  │
  └── 第三方 API · 天行老黄历（almanac_task · 1天） ⭐ 2026-12-17 完整字段映射
      ├── almanacValid      ← code==200
      ├── almanacVersion    ← fetch 成功 +1
      ├── almanacDate[12]       ← gregoriandate
      ├── almanacYi[80]         ← fitness
      ├── almanacJi[80]         ← taboo
      ├── almanacChong[32]      ← chongsha
      ├── almanacSha[24]        ← suisha
      ├── almanacShenwei[80]    ← shenwei（合并 6 个神位字段）
      ├── almanacXingsu[32]     ← 预留（天行缺此字段）
      ├── almanacJianshen[16]   ← 本地 cal_lunar 算（仲冬/季夏）
      ├── almanacPengzu[32]     ← pengzu（彭祖百忌）
      ├── almanacGanzhiDay[8]   ← ganzhiday
      ├── almanacGanzhiYear[8]  ← ganzhiyear
      ├── almanacGanzhiMonth[8] ← ganzhimonth
      ├── almanacShengxiao[8]   ← shengxiao
      ├── almanacWuxingNaDay[16]← wuxingna
      ├── almanacTaishen[120]   ← taishen（最长字段，需换行）
      ├── almanacFestival[16]   ← festival
      ├── almanacLunarFestival[16] ← lunarfestival
      ├── almanacJieqi[16]      ← jieqi
      └── almanacConstellation[16] ← star
```

---

## 五、DeviceConfig 完整字段（2026-12-17 代码对齐）

```cpp
// src/utils/config_store.h:6-25
struct DeviceConfig {
    char wifiSSID[33] = "";       // Preferences key="wifi_ssid"
    char wifiPassword[65] = "";   // Preferences key="wifi_pswd"

    // GeoAPI 解析后写入
    char location[32]   = "";     // Preferences key="location"
    char locationId[16] = "";     // Preferences key="loc_id"
    float latitude  = 0.0f;      // Preferences key="lat"
    float longitude = 0.0f;      // Preferences key="lon"

    char weatherSource[16] = "qweather";  // Preferences key="w_src"

    // 和风天气
    char qweatherKey[64] = "";    // Preferences key="q_key"
    char qweatherHost[64] = "";   // Preferences key="q_host"

    // 天行老黄历
    char almanacKey[33] = "";     // Preferences key="alm_key" ⭐ 实际字段名

    // 刷新周期（毫秒）
    uint32_t clockRefreshMs      = 1000;      // Preferences key="clk_ms"
    uint32_t weatherRefreshMs    = 1800000;   // Preferences key="w_ms" (30min)
    uint32_t almanacRefreshMs    = 86400000;  // Preferences key="alm_ms" (1天)

    bool usbPowered = true;
};
```

---

## 六、API 实测记录（已验证 ✅）

| API | URL | 测试时间 | 结果 |
|-----|-----|---------|------|
| 和风天气 now | `/v7/weather/now` | 2026-12-15 | ✅ code=200 |
| 和风天气 7d | `/v7/weather/7d` | 2026-12-16 | ✅ 6天预报 + sunrise/sunset |
| 和风 GeoAPI v2 | `/geo/v2/city/lookup` | 2026-12-15 | ✅ code=200 |
| 和风空气质量 | `/airquality/v1/current` | 2026-12-16 | ✅ code=200 |
| 和风天气预警 | `/weatheralert/v1/current` | 2026-12-16 | ✅ code=200 |
| 和风日出日落 | `/v7/astronomy/sun` | 2026-12-16 | ✅ code=200 |
| Open-Meteo 兜底 | `api.open-meteo.com` | 2026-12-15 | ✅ 无 Key 备用 |
| **天行老黄历** | `apis.tianapi.com/lunar/index` | 2026-12-15 | ✅ code=200 · **2026-12-17 完整字段映射 + 页面 UI 对齐** |

---

*文档版本：v6.0 · 更新日期：2026-12-17 · 天行 API 返回结构修正（result 对象，非 newslist 数组）· 字段名全对齐代码实测（tiangandizhiyear/Wuxingnaday 等）· fetch_tianapi_almanac() 已实现 · DeviceConfig.almanacKey 字段名修正 · shenwei 按"阳贵"拆分（非字符数）· taishen 按逗号/顿号断行*