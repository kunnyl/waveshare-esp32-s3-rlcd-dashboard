# 串口抓 Log 不重启 ESP32 设备

## 问题描述

ESP32 开发板通过 USB-UART 桥接芯片（CP2102/CH340）连接 PC。用 Python pyserial 打开串口时，设备会立即重启，导致无法在不中断设备运行的情况下抓取实时 log。

## 根因

USB-UART 桥接芯片监测到 **DTR / RTS 控制线** 状态变化时，会输出对应脉冲到 ESP32 的 **GPIO0 / RST** 引脚，触发复位或进入下载模式。

pyserial 默认构造函数 `serial.Serial('COM5', 115200)` 会自动拉高 DTR 和 RTS，这个跳变就是设备重启的直接原因。

## 错误写法对比

| 写法 | 设备是否重启 | 原因 |
|------|:----------:|------|
| `serial.Serial('COM5', 115200)` | ✗ 重启 | 构造函数默认拉高 DTR/RTS |
| `serial.Serial('COM5', 115200, dsrdtr=None)` | ✗ 不稳定重启 | `dsrdtr=None` 在某些 pyserial 版本/USB-UART 桥上不生效 |
| `ser.dtr=False; ser.rts=False; ser.open()` | ✓ 不重启 | 属性先设为 False，open() 时控制线状态稳定无跳变 |

## 正确脚本模板

```python
import serial

ser = serial.Serial()
ser.port = 'COM5'
ser.baudrate = 115200
ser.timeout = 0.5
ser.dtr = False     # 先锁死控制脚状态
ser.rts = False
ser.open()          # 再打开 — 这时不会触发 RST/GPIO0
```

## 完整 Boot Log 抓取脚本

设备按 RST 时 USB-UART 桥接会短暂断开（COM 口消失再重枚举），脚本需要处理这个过程：

```python
import serial, time
from serial.tools import list_ports

def wait_for_com(port='COM5', timeout=30):
    """等待 COM 口重新出现（设备重启后会重枚举）"""
    start = time.time()
    while time.time() - start < timeout:
        ports = [p.device for p in list_ports.comports()]
        if port in ports:
            return True
        time.sleep(0.3)
    return False

# 设备已经在运行时打开串口（不重启）
if wait_for_com():
    ser = serial.Serial()
    ser.port = 'COM5'
    ser.baudrate = 115200
    ser.timeout = 0.2
    ser.dtr = False
    ser.rts = False
    ser.open()
    print('=== Connected, capturing ===')

    buf = b''
    start = time.time()
    while time.time() - start < 20:
        try:
            chunk = ser.read(4096)
            if chunk:
                buf += chunk
        except serial.SerialException:
            # 设备重启时 COM 口断开，会抛异常
            pass

    ser.close()
    print(buf.decode('utf-8', 'replace'))
```

## PlatformIO Monitor 方案（替代脚本）

VSCode PlatformIO 扩展的 Serial Monitor 默认也会触发重启。修复方法：

```ini
; platformio.ini
monitor_filters = colorize, esp32_exception_decoder
monitor_rts = 0
monitor_dtr = 0
```

或在 VSCode Serial Monitor 面板手动设置 RTS=0, DTR=0。

## 原理

ESP32 启动模式由 GPIO0 和 GPIO2 的电平决定：

| GPIO0 | GPIO2 | 模式 |
|:----:|:-----:|------|
| LOW   | ANY   | 下载模式（UART 烧录） |
| HIGH  | HIGH  | Flash 启动（正常运行） |

USB-UART 桥接芯片的控制脚映射：

| USB 控制线 | CP2102 映射 | CH340 映射 |
|-----------|------------|------------|
| DTR       | GPIO0      | GPIO0      |
| RTS       | RST        | RST        |

所以 DTR=LOW + RTS=LOW 时 ESP32 正常运行，任何一个跳变到 HIGH 都会触发问题。

## 应用到当前项目

后续所有串口调试脚本统一使用 `dtr=False, rts=False` 模板。PlatformIO `pio run -t upload` 的 hard reset 行为不受影响 — 它通过 `esp32tool.py` 直接操作 USB，不经过 pyserial 构造函数。

## 相关文件

- USB-UART 桥接：CP2102 datasheet "Reset and Boot Mode Selection"
- ESP32-S3 TRM Section 11.2: Boot Mode Selection
- pyserial source: `serialwin32.py` line 270-290 (DTR/RTS handling)