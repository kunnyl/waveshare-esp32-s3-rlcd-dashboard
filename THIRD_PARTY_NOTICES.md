# 第三方组件声明

本文件仅记录本仓库再分发的第三方组件及其许可证信息，不代表本仓库整体采用该第三方许可证。

## 1. `boot_app0.bin`

- 本仓库路径：`scripts/boot_app0.bin`
- 文件大小：8192 字节（`0x2000`）
- SHA256：`f94c5d786a7a8fab06ac5d10e33bf37711a6697636dc037559ea19cc410a17f0`
- 许可证：`LGPL-2.1-or-later`（GNU Lesser General Public License, version 2.1 or later）
- 许可证全文：`LICENSES/LGPL-2.1-or-later.txt`（保留上游 `LICENSE.md` 原文，未作修改）
- 上游项目：`espressif/arduino-esp32` 3.3.0（版权归属以上游项目声明为准，Espressif Systems）
- 上游文件路径：`tools/partitions/boot_app0.bin`
- 上游地址：
  - 项目：https://github.com/espressif/arduino-esp32/tree/3.3.0
  - 文件：https://github.com/espressif/arduino-esp32/blob/3.3.0/tools/partitions/boot_app0.bin
  - 许可证：https://github.com/espressif/arduino-esp32/blob/3.3.0/LICENSE.md
- 获取该文件时对应的 PlatformIO 框架包：`framework-arduinoespressif32@4.40000.0`（`platformio/tool/framework-arduinoespressif32`），包内路径 `tools/partitions/boot_app0.bin`

本仓库中的 `scripts/boot_app0.bin` 与上述上游 3.3.0 及 `framework-arduinoespressif32@4.40000.0` 中的对应文件完全一致，未作修改。

### 第三方源码获取说明

本仓库仅再分发未修改的二进制文件，不包含 `espressif/arduino-esp32` 的完整源码。对应第三方源码可从上述上游仓库固定版本 `3.3.0` 获取；对应的 PlatformIO 框架包可从 PlatformIO Registry 获取：

- https://registry.platformio.org/tools/platformio/framework-arduinoespressif32

如需获取与本仓库所分发 `scripts/boot_app0.bin` 对应的上游源码或构建材料，请使用上述上游地址；如无法访问，可通过本仓库地址 https://github.com/kunnyl/waveshare-esp32-s3-rlcd-dashboard 联系维护者协助获取。

上游组件的版权及许可证声明以其上游仓库和 `LICENSES/LGPL-2.1-or-later.txt` 为准。该组件按原样提供，不附带任何明示或暗示的担保。
