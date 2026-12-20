# 群晖 DSM 监控页面

> 实时监控群晖 NAS 的 CPU / 内存 / 温度 / 网络 / 存储 / Docker 容器状态

---

## 一、页面布局

`
┌─────────────────────────────────────────┐
│ TopBar (日期 星期 农历 时间 WiFi 电池)   │
├─────────────────────────────────────────┤
│ 📦 群晖监控            ┌──────────────┐ │
│   DS918+ DSM 7.2.1 Up14│  群晖在线    │ │  ← Header Card (y=30)
│   已运行 19天4小时      └──────────────┘ │
├────────┬────────┬────────┬──────────────┤
│ 🔲 CPU │ 💾 内存│ 🌡 温度│ 📡 网络      │  ← 4 个状态小卡 (y=100)
│  4%    │ 24%   │ 37°C   │ ↓↑ 0 KB/s   │
├────────┴────────┴────────┴──────────────┤
│ 💾 存储                                 │  ← Storage Card (y=154)
│ 磁盘 正常                               │
│ ┌─────────────────────────────────────┐ │
│ │ 硬盘1 WDC8TB    ████░░░░ 2.1/7.2TB │ │
│ │ 硬盘2 TOS 12TB  ██░░░░░░ 4.3/10.9TB│ │
│ │ 硬盘3 SS 4TB    ███░░░░░ 1.0/3.6TB │ │
│ └─────────────────────────────────────┘ │
├─────────────────────────────────────────┤
│ 🐳 容器     运行 21    停止 4    异常 0 │  ← Docker Card (y=250)
└─────────────────────────────────────────┘
`

---

## 二、文件清单

| 文件 | 用途 |
|------|------|
| src/pages/page_synology.h | 页面接口声明 |
| src/pages/page_synology.cpp | setup + render + 版本号解析 |
| src/core/synology_task.h | 任务接口 + refresh_all() 公共方法 |
| src/core/synology_task.cpp | HTTP 客户端 + JSON 解析 + 定时拉取 |
| src/assets/synology_icons.h | 1-bit 单色图标位图 |

---

## 三、Synology DSM API

### API 端点

| API | 用途 | 频率 | 返回大小 |
|-----|------|------|---------|
| SYNO.API.Info | 动态发现各 API 的 path + maxVersion | 首次启动 1 次 | ~400B |
| SYNO.API.Auth.login | 获取 session sid | sid 失效时重登 | ~300B |
| SYNO.Core.System.info | 型号 / 固件版本 / uptime / 系统温度 | 可见时 30s / 后台 30min | ~1KB |
| SYNO.Core.System.Utilization.get | CPU / 内存 / 网络吞吐 | 可见时 10s / 后台 30min | ~1.7KB |
| SYNO.Storage.CGI.Storage.load_info | 磁盘列表 + 卷容量 | 可见时 30min / 后台 30min | ~18KB |
| Docker /containers/json?all=1 | 容器状态 | 可见时 30min / 后台 30min | ~50KB |

### 认证流程

`
1. GET /webapi/query.cgi?api=SYNO.API.Info&method=query&version=1&query=...
   → 拿到各 API 的 path 和 maxVersion（如 entry.cgi / v7）
2. GET /webapi/{path}?api=SYNO.API.Auth&method=login&version=7
     &account=...&passwd=...&session=DSM&format=sid
   → 返回 session sid（86 字符，会话级）
3. 后续所有 API 请求带 _sid={sid}
4. API 错误码 400 → sid 失效 → 重新 login
`

### 固件版本解析

DSM 7.2+ 的 firmware_ver 格式：
`
"RR v26.9.0 / DSM 7.2.1-69057 Update 14"
                       ← 提取 DSM 主版本
                                             ← Update 后缀
`
页面显示格式：**DS918+ DSM 7.2.1 Up14**

### 已验证 DSM 版本

| 版本 | 测试时间 | 结果 |
|------|---------|------|
| DSM 7.2.1 Up14 | 2026-12-19 | OK 所有 API 正常 |

---

## 四、synology_task 架构

### 核心职责

synology_task **只负责群晖页面可见时的实时数据刷新**，后台数据获取完全由 weather_task 兼职完成。

### 设计原理

**问题**：如果 syno_task 后台也跑 force_fetch，和 weather_task 的 HTTP 请求并发 → socket 冲突 → storage/util API 失败。

**解决方案**：两个任务职责分离，互不干扰：

`
┌─────────────────────────────────────────────────────────────┐
│ weather_task（兼职后台拉群晖）                                │
│                                                              │
│   拉天气数据（串行 HTTPS + gzip）                              │
│   ↓                                                          │
│   if (群晖页面不可见) {                                       │
│     SynologyTask::refresh_all();  ← 顺带拉群晖（WiFi 已开）   │
│     wifi->disconnect();                                   │
│   } else {                                                   │
│     保持 WiFi 开着（syno_task 会处理）                        │
│   }                                                          │
└─────────────────────────────────────────────────────────────┘

┌─────────────────────────────────────────────────────────────┐
│ syno_task（仅页面可见时运行）                                 │
│                                                              │
│   for (;;) {                                                 │
│     if (!visible) continue;  ← 后台完全跳过                  │
│                                                              │
│     if (visible && !prev_visible) {                          │
│       force_fetch = true;    ← 进页立即刷新                  │
│     }                                                        │
│                                                              │
│     if (force_fetch) {                                       │
│       do_full_fetch();       ← 4 个串行 API                  │
│     } else {                                                 │
│       按周期刷新：                                            │
│         util  = 10s                                          │
│         sys   = 30s                                          │
│         stor  = 30min                                        │
│         docker= 30min                                        │
│     }                                                        │
│   }                                                          │
└─────────────────────────────────────────────────────────────┘
`

### 进入页面的数据流

`
1. weather_task 在后台已经把群晖数据缓存好了
   （半小时拉天气时顺带拉群晖）
2. 用户按 S1 切到群晖页
   → pageMgr 设置 kSynoPageVisibleBit
   → syno_task 检测到 visible=false→true → force_fetch=true
3. render() 用缓存数据立即渲染 → 秒开！
4. syno_task 的 force_fetch 完成 → 触发 e-paper 刷新 → 最新数据
`

### 离开页面的数据流

`
1. 用户按 S1 切到下一页
   → pageMgr 清除 kSynoPageVisibleBit
   → syno_task 检测到 visible=false → 主循环 continue 跳过
2. 下一次 weather_task 拉天气时
   → 顺带拉最新群晖数据 → 缓存更新
3. 下次进群晖页 → 又是秒开
`

### HTTP 时序保证

所有 syno_task 的 HTTP 请求都在 **weather_task 已完成自己的请求之后** 才发出：

| 场景 | 谁拉 | HTTP 顺序 |
|------|------|----------|
| 后台（页面不可见） | weather_task | 天气 API 串行完成 → Syno 4 个 API 串行 → 关 WiFi |
| 页面可见 | syno_task | Syno 4 个 API 串行（weather_task 此时已 skip，因为 visible=true） |

**永远不会有两个任务同时发 HTTP 请求。**

### 任务配置

| 参数 | 值 | 原因 |
|------|---|------|
| 优先级 | 2 | 和 weather_task 相同 |
| 栈 | 8192 字节 | 4 个 DynamicJsonDocument（heap 分配） |
| Core | 1 | 和 data_task / weather_task / loop 同核 |
| 周期 | visible-only | 后台不主动跑，由 weather_task 唤醒 |

### EventGroup 依赖

| Bit | 生产者 | 消费者 | 用途 |
|-----|--------|--------|------|
| kSynoPageVisibleBit | page_manager | syno_task | 页面可见性，触发 force_fetch |

### 公共接口

`cpp
// synology_task.h
namespace SynologyTask {
    bool start(SystemDeps& deps);     // 启动任务（main.cpp 调用）
    void refresh_all();                // 全量刷新（weather_task 调用）
}
`

refresh_all() 的前置条件：
1. 已配置 synoHost 和 synoUser
2. WiFi 已连接
3. 调用方不会在 refresh_all() 执行期间同时发 HTTP

---

## 五、页面渲染 (page_synology.cpp)

### 渲染条件

| 数据块 | 显示条件 |
|--------|---------|
| Header（型号/uptime/状态） | nas.valid == true |
| CPU / 内存 / 温度 / 网络 | nas.valid == true |
| Storage Card | nas.valid && nas.diskCount > 0 |
| Docker Card | 始终显示 |

### 降级显示

| 状态 | 显示内容 |
|------|---------|
| API 未配置 | Header: "---" / 状态: "群晖离线" / 所有卡片 "--" |
| API 失败但有缓存 | 继续显示上次有效数据（nas.valid 保持 true） |
| 离线后重连 | syno_task 立即 force_fetch → 刷新 |

### 关键 Bug 修复记录

#### BUG #1：三个灰色 tofu 矩形

**现象**：未拿到 API 之前，头部卡片（服务器图标右侧）固定显示 3 个并排灰色矩形。

**根因**：s_lbl_model 字体是 lv_font_montserrat_12（纯英文字体），离线时设置了 "未连接" 三个中文字 → montserrat 字体找不到字形 → LVGL 渲染 3 个 tofu 方块。

**修复**：离线时改为显示 "---"（纯 ASCII）。

`cpp
// 修复前
lv_label_set_text(s_lbl_model, "未连接");  // 3 中文字 → 3 tofu

// 修复后  
lv_label_set_text(s_lbl_model, "---");       // 纯 ASCII → 正常
`

**教训**：LVGL tofu 方块（□□□）不一定是"隐藏的矩形对象"，也可能是 **字体缺字** 导致。排查方向：先看 label 设置的文字用的是什么字体。

#### BUG #2：版本号只显示 DS918+ DSM

**现象**：完整固件版本号被截断。

**根因**：原逻辑简单找 "-" 分隔符就停，但 DSM 7.2.1 Up14 格式是 "DSM 7.2.1-69057 Update 14"，需要额外提取 Up 后缀。

**修复**：增加 Up 后缀提取。

---

## 六、DataContext::Nas 数据结构

`cpp
static constexpr int kMaxNasDisks   = 4;
static constexpr int kMaxNasVols    = 4;
static constexpr int kMaxNasDockers = 48;

struct NasDisk {
    char  name[16];
    char  vendor[32];
    char  model_short[24];
    float sizeGB;
    int   temp;
    char  status[16];
    char  smart[16];
};

struct NasVol {
    char  id[16];
    char  path[32];
    char  status[16];
    float totalGB;
    float usedGB;
    float usedPct;
};

struct Nas {
    bool  valid;
    bool  dockerValid;
    char  model[32];
    char  firmware[128];
    uint32_t upTimeSec;
    int   sysTemp;
    float cpuUsage;
    float memUsage;
    float netRxBps;
    float netTxBps;
    int   diskCount;
    int   volCount;
    int   dockerTotal;
    int   dockerRunning;
    int   dockerStopped;
    int   dockerError;
    int   dockerCreated;
    uint32_t lastFetchMs;
    uint32_t consecutiveFailures;
    NasDisk disks[kMaxNasDisks];
    NasVol  volumes[kMaxNasVols];
};
`

### 线程安全

所有对 nas 字段的读写都通过 ctx->lock() / ctx->unlock() 保护。

---

## 七、配置字段 (DeviceConfig)

`cpp
char  synoHost[64];       // NAS IP 或域名
uint16_t synoPort;        // 默认 5000
bool    synoUseHTTPS;     // DSM 7 默认 HTTP
char    synoUser[32];     // 建议创建专用只读账号
char    synoPasswd[64];
uint16_t synoDockerPort;  // Docker API 端口映射，0 表示禁用
`

---

## 八、运行时日志示例

### 启动后首次后台拉取

`
[Task] weather_task created
[Task] Syno] task created OK
[Weather] force fetch
[Weather] Fetching...
[Weather] Done: valid=1 temp=1.0 icon=400 desc=小雪 city=南京
[Weather] Doing background Syno fetch...
[Syno] FORCE full fetch
[Syno] Api.Info query
[Syno] paths: auth=entry.cgi v7 sys=entry.cgi v3 util=entry.cgi v1 stor=entry.cgi v1
[Syno] login
[Syno] login OK sid_len=86
[Syno] System: model=DS918+ up=1655518s sysTemp=37C
[Syno] Util: cpu=4.0% mem=24.0% rx=376 tx=385 B/s
[Syno] Storage: disks=3 vols=3
[Syno] docker: total=25 run=21 stop=3 err=0
[Syno] FORCE OK
[Weather] Powering off WiFi
`

### 切换到群晖页面

`
[Loop] S1 clicked -> next page
[PageMgr] Switched to page 4 monitor=1
[Syno] Page became visible -> force full fetch
[Syno] FORCE full fetch
[Syno] System: model=DS918+ up=1655548s sysTemp=37C
[Syno] Util: cpu=6.0% mem=24.0% rx=1316 tx=9129 B/s
...
`

---

## 九、与 weather_task 的协作边界

| 维度 | weather_task | syno_task |
|------|-------------|-----------|
| **负责时段** | 所有时段（始终运行） | 仅群晖页面可见时 |
| **后台拉群晖** | OK refresh_all() | skip |
| **页面可见刷新** | skip（保持 WiFi） | OK force_fetch + 周期刷新 |
| **HTTP 冲突** | 不会同时发 | 不会同时发 |
| **WiFi 管理** | 负责唤醒 / 断开 | 只调 ensure_wifi() |
| **退出页面** | N/A | 停止刷新，等 weather_task 下次拉 |

---

*文档版本：v1.0 · 创建日期：2026-12-19*
