#!/usr/bin/env python3
"""合并 RLCD ESP32-S3 发布固件（项目专属脚本）。

功能：
    - 从 PlatformIO 构建 Artifact 目录中查找 bootloader.bin、partitions.bin、
      firmware.bin；
    - 读取并校验 OTA 初始化镜像 boot_app0.bin；
    - 校验 partitions.bin 中的 otadata 与 ota_0 分区地址；
    - 按本项目 ESP32-S3 的 Flash 布局调用 esptool 的 merge-bin 生成可烧录固件；
    - 校验输入文件、合并参数、esptool 版本和输出文件，并输出 SHA256。

用法：
    python3 -m pip install esptool==5.4.0
    python3 scripts/merge_firmware.py \
        --input-dir dist/artifact \
        --boot-app0 scripts/boot_app0.bin \
        --output dist/rlcd-firmware-<tag>.bin \
        --sha256-file dist/rlcd-firmware-<tag>.bin.sha256

    # 使用本地已有的 esptool 可执行文件
    python3 scripts/merge_firmware.py --input-dir ... --output ... \
        --esptool /path/to/esptool

参数：
    --input-dir   构建 Artifact 解压目录（递归查找三个必需 BIN 文件）
    --boot-app0   OTA 初始化镜像路径，默认使用脚本同目录的 boot_app0.bin
    --output      合并后的固件 BIN 输出路径
    --sha256-file 可选，SHA256 校验文件输出路径，内容为 "<hash>  <文件名>"
    --esptool     可选，esptool 可执行文件路径或命令名；默认使用当前 Python
                  的 `-m esptool`

本项目固定的 Flash 布局与镜像配置（来源于当前工程和真实构建产物）：
    - 芯片：esp32s3
    - Bootloader 烧录地址：0x0（ESP32-S3 ROM 引导偏移，PlatformIO 平台
      与 esptool targets/esp32s3.py 均定义为 0x0）
    - Partition Table 烧录地址：0x8000（PlatformIO 平台与 Espressif 文档，
      当前 partitions.bin 中的分区从 0x9000 开始）
    - OTA 初始化镜像：0xe000，大小 0x2000（当前 default_16MB.csv 的 otadata
      分区；PlatformIO Arduino 首次上传流程会将 framework-arduinoespressif32
      4.40000.0 的 tools/partitions/boot_app0.bin 烧录到该地址）
    - Application 烧录地址：0x10000（当前真实 partitions.bin 中 app0/ota_0
      偏移，与 ESP32-S3 默认布局一致）
    - Flash 配置：16MB / 80m / dio（platformio.ini 配置 qio，但 PlatformIO
      v9.0.0 会将 qio/qout 映射为镜像头 dio；当前真实 bootloader.bin 与
      firmware.bin 镜像头均为 DIO、80m、16MB）
    - esptool 版本：5.4.0（与当前公共构建工作流安装的 tool-esptool 5.4.0
      及构建日志中的 `esptool v5.4.0` 一致）

boot_app0.bin 校验值：
    - SHA256: f94c5d786a7a8fab06ac5d10e33bf37711a6697636dc037559ea19cc410a17f0
    - 来源：framework-arduinoespressif32@4.40000.0
      tools/partitions/boot_app0.bin（与官方 arduino-esp32 3.3.0 一致）
"""

from __future__ import annotations

import argparse
import hashlib
import re
import shutil
import struct
import subprocess
import sys
from pathlib import Path

CHIP = "esp32s3"
BOOTLOADER_OFFSET = 0x0
PARTITION_TABLE_OFFSET = 0x8000
BOOT_APP0_OFFSET = 0xE000
BOOT_APP0_SIZE = 0x2000
APP_OFFSET = 0x10000
FLASH_MODE = "dio"
FLASH_FREQ = "80m"
FLASH_SIZE = "16MB"
REQUIRED_ESPTOOL_VERSION = "5.4.0"
BOOT_APP0_SHA256 = (
    "f94c5d786a7a8fab06ac5d10e33bf37711a6697636dc037559ea19cc410a17f0"
)
DEFAULT_BOOT_APP0_PATH = Path(__file__).resolve().with_name("boot_app0.bin")

REQUIRED_FILES = ("bootloader.bin", "partitions.bin", "firmware.bin")


class MergeError(RuntimeError):
    """合并过程中的可预期错误。"""


def sha256_of_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as handle:
        for chunk in iter(lambda: handle.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def find_input_file(input_dir: Path, filename: str) -> Path:
    matches = sorted(path for path in input_dir.rglob(filename) if path.is_file())
    if not matches:
        raise MergeError(f"输入目录中缺少必需文件: {filename}（目录: {input_dir}）")
    if len(matches) > 1:
        joined = ", ".join(str(path) for path in matches)
        raise MergeError(f"输入目录中找到多个 {filename}，无法确定使用哪一个: {joined}")
    return matches[0]


def load_inputs(input_dir: Path) -> dict[str, Path]:
    if not input_dir.is_dir():
        raise MergeError(f"输入目录不存在或不是目录: {input_dir}")

    files: dict[str, Path] = {}
    for name in REQUIRED_FILES:
        path = find_input_file(input_dir, name)
        if path.stat().st_size == 0:
            raise MergeError(f"输入文件为空: {path}")
        files[name] = path
    return files


def load_boot_app0(boot_app0_path: Path) -> Path:
    if not boot_app0_path.is_file():
        raise MergeError(f"OTA 初始化镜像不存在: {boot_app0_path}")
    size = boot_app0_path.stat().st_size
    if size != BOOT_APP0_SIZE:
        raise MergeError(
            f"boot_app0.bin 大小不符：需要 {BOOT_APP0_SIZE} 字节，"
            f"当前为 {size} 字节 ({boot_app0_path})"
        )
    digest = sha256_of_file(boot_app0_path)
    if digest != BOOT_APP0_SHA256:
        raise MergeError(
            f"boot_app0.bin SHA256 不匹配：需要 {BOOT_APP0_SHA256}，"
            f"当前为 {digest} ({boot_app0_path})"
        )
    return boot_app0_path


def parse_partitions(path: Path) -> list[dict[str, object]]:
    data = path.read_bytes()
    entries: list[dict[str, object]] = []
    for entry_offset in range(0, len(data) - 31, 32):
        entry = data[entry_offset : entry_offset + 32]
        magic, part_type, subtype, offset, size, label, flags = struct.unpack(
            "<HBBII16sI", entry
        )
        if magic == 0xEBEB:
            break
        if magic != 0x50AA:
            raise MergeError(
                f"partitions.bin 格式无效：偏移 0x{entry_offset:x} 的魔数为 "
                f"0x{magic:04x}"
            )
        entries.append(
            {
                "label": label.split(b"\x00", 1)[0].decode("ascii", errors="replace"),
                "type": part_type,
                "subtype": subtype,
                "offset": offset,
                "size": size,
            }
        )
    if not entries:
        raise MergeError(f"partitions.bin 中没有有效分区条目: {path}")
    return entries


def validate_partition_layout(files: dict[str, Path]) -> None:
    entries = parse_partitions(files["partitions.bin"])

    otadata = [
        entry
        for entry in entries
        if entry["type"] == 0x01 and entry["subtype"] == 0x00
    ]
    if len(otadata) != 1:
        raise MergeError(
            f"partitions.bin 中应有且仅有一个 otadata 分区，当前数量: {len(otadata)}"
        )
    if (
        otadata[0]["offset"] != BOOT_APP0_OFFSET
        or otadata[0]["size"] != BOOT_APP0_SIZE
    ):
        raise MergeError(
            "otadata 分区布局与合并脚本不一致："
            f"当前 offset=0x{otadata[0]['offset']:x}, size=0x{otadata[0]['size']:x}；"
            f"需要 offset=0x{BOOT_APP0_OFFSET:x}, size=0x{BOOT_APP0_SIZE:x}"
        )

    ota_apps = [
        entry
        for entry in entries
        if entry["type"] == 0x00 and entry["subtype"] == 0x10
    ]
    if len(ota_apps) != 1:
        raise MergeError(
            f"partitions.bin 中应有且仅有一个 ota_0 应用分区，当前数量: {len(ota_apps)}"
        )
    if ota_apps[0]["offset"] != APP_OFFSET:
        raise MergeError(
            "ota_0 应用分区偏移与合并脚本不一致："
            f"当前 offset=0x{ota_apps[0]['offset']:x}，需要 0x{APP_OFFSET:x}"
        )
    firmware_size = files["firmware.bin"].stat().st_size
    app_partition_size = int(ota_apps[0]["size"])
    if firmware_size > app_partition_size:
        raise MergeError(
            f"firmware.bin 大小 {firmware_size} 超过 ota_0 分区大小 "
            f"{app_partition_size}"
        )


def build_images(
    files: dict[str, Path], boot_app0_path: Path
) -> list[tuple[str, int, Path]]:
    return [
        ("bootloader.bin", BOOTLOADER_OFFSET, files["bootloader.bin"]),
        ("partitions.bin", PARTITION_TABLE_OFFSET, files["partitions.bin"]),
        ("boot_app0.bin", BOOT_APP0_OFFSET, boot_app0_path),
        ("firmware.bin", APP_OFFSET, files["firmware.bin"]),
    ]


def validate_merge_layout(images: list[tuple[str, int, Path]]) -> None:
    if not CHIP or not FLASH_MODE or not FLASH_FREQ or not FLASH_SIZE:
        raise MergeError("合并参数不完整：芯片或 Flash 配置为空")

    previous_end = 0
    for index, (name, offset, path) in enumerate(images):
        size = path.stat().st_size
        if offset < 0 or size <= 0:
            raise MergeError(f"镜像地址或大小无效: {name} offset=0x{offset:x} size={size}")
        if offset < previous_end:
            raise MergeError(
                f"镜像地址重叠: {name} offset=0x{offset:x}，"
                f"前一镜像结束于 0x{previous_end:x}"
            )
        if index + 1 < len(images):
            next_name, next_offset, _ = images[index + 1]
            if next_offset <= offset:
                raise MergeError(
                    f"镜像地址顺序无效: {name} offset=0x{offset:x}，"
                    f"{next_name} offset=0x{next_offset:x}"
                )
            if offset + size > next_offset:
                raise MergeError(
                    f"{name} 大小 {size} 超过下一镜像 {next_name} 地址前的可用空间 "
                    f"0x{next_offset:x} - 0x{offset:x}"
                )
        previous_end = offset + size


def resolve_esptool(esptool_arg: str | None) -> list[str]:
    if esptool_arg:
        candidate = Path(esptool_arg).expanduser()
        if candidate.exists():
            resolved = candidate.resolve()
            if resolved.suffix == ".py":
                command = [sys.executable, str(resolved)]
            else:
                command = [str(resolved)]
        else:
            found = shutil.which(esptool_arg)
            if not found:
                raise MergeError(f"找不到 esptool 可执行文件: {esptool_arg}")
            if found.endswith(".py"):
                command = [sys.executable, found]
            else:
                command = [found]
    else:
        command = [sys.executable, "-m", "esptool"]

    try:
        result = subprocess.run(
            [*command, "version"],
            capture_output=True,
            text=True,
            check=False,
        )
    except OSError as exc:
        raise MergeError(f"无法运行 esptool: {exc}") from exc

    combined = f"{result.stdout}\n{result.stderr}"
    if result.returncode != 0:
        if "No module named esptool" in combined:
            raise MergeError(
                "当前 Python 未安装 esptool，请先执行: "
                f"python3 -m pip install esptool=={REQUIRED_ESPTOOL_VERSION}"
            )
        detail = (result.stderr or result.stdout).strip()
        raise MergeError(f"运行 esptool version 失败: {detail}")

    match = re.search(r"esptool\s+v?(\d+\.\d+\.\d+)", combined, re.IGNORECASE)
    if not match:
        match = re.search(r"\b(\d+\.\d+\.\d+)\b", combined)
    actual_version = match.group(1) if match else "未知"
    if actual_version != REQUIRED_ESPTOOL_VERSION:
        raise MergeError(
            f"esptool 版本不匹配：需要 {REQUIRED_ESPTOOL_VERSION}，"
            f"当前为 {actual_version}。请安装 esptool=={REQUIRED_ESPTOOL_VERSION}"
        )
    return command


def build_merge_command(
    esptool_command: list[str],
    images: list[tuple[str, int, Path]],
    output: Path,
) -> list[str]:
    command = [
        *esptool_command,
        "--chip",
        CHIP,
        "merge-bin",
        "--flash-mode",
        FLASH_MODE,
        "--flash-freq",
        FLASH_FREQ,
        "--flash-size",
        FLASH_SIZE,
        "--output",
        str(output),
    ]
    for _, offset, path in images:
        command.extend([f"0x{offset:x}", str(path)])
    return command


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description="按本项目 ESP32-S3 Flash 布局合并 RLCD 发布固件"
    )
    parser.add_argument(
        "--input-dir",
        type=Path,
        required=True,
        help="PlatformIO Artifact 解压目录（递归查找 bootloader/partitions/firmware）",
    )
    parser.add_argument(
        "--boot-app0",
        type=Path,
        default=DEFAULT_BOOT_APP0_PATH,
        help="OTA 初始化镜像 boot_app0.bin 路径（默认使用脚本同目录的 boot_app0.bin）",
    )
    parser.add_argument(
        "--output",
        type=Path,
        required=True,
        help="合并后的固件 BIN 输出路径",
    )
    parser.add_argument(
        "--sha256-file",
        type=Path,
        help="可选，SHA256 校验文件输出路径",
    )
    parser.add_argument(
        "--esptool",
        help="可选，esptool 可执行文件路径或命令名（默认使用当前 Python 的 -m esptool）",
    )
    return parser.parse_args()


def main() -> int:
    args = parse_args()
    output = args.output
    sha256_path = args.sha256_file

    try:
        files = load_inputs(args.input_dir)
        boot_app0_path = load_boot_app0(args.boot_app0)
        validate_partition_layout(files)
        images = build_images(files, boot_app0_path)
        validate_merge_layout(images)

        resolved_output = output.resolve()
        for _, _, path in images:
            if path.resolve() == resolved_output:
                raise MergeError(f"输出文件不能覆盖输入文件: {path}")

        esptool_command = resolve_esptool(args.esptool)

        output.parent.mkdir(parents=True, exist_ok=True)
        output.unlink(missing_ok=True)
        if sha256_path is not None:
            sha256_path.parent.mkdir(parents=True, exist_ok=True)
            sha256_path.unlink(missing_ok=True)

        print("合并参数:")
        print(f"  芯片: {CHIP}")
        print(f"  Flash: {FLASH_SIZE} / {FLASH_FREQ} / {FLASH_MODE}")
        print(f"  esptool: {REQUIRED_ESPTOOL_VERSION}")
        for name, offset, path in images:
            print(f"  0x{offset:x} <- {path} ({path.stat().st_size} bytes)")

        command = build_merge_command(esptool_command, images, output)
        print("执行命令: " + " ".join(command), flush=True)
        result = subprocess.run(command, check=False)
        if result.returncode != 0:
            output.unlink(missing_ok=True)
            raise MergeError(f"esptool merge-bin 失败，退出码: {result.returncode}")

        if not output.is_file():
            raise MergeError(f"合并输出文件不存在: {output}")
        output_size = output.stat().st_size
        if output_size == 0:
            output.unlink(missing_ok=True)
            raise MergeError(f"合并输出文件为空: {output}")

        digest = sha256_of_file(output)
        if sha256_path is not None:
            sha256_path.write_text(f"{digest}  {output.name}\n", encoding="utf-8")

        print("合并完成:")
        print(f"  输出文件: {output}")
        print(f"  输出大小: {output_size} bytes")
        print(f"  SHA256: {digest}")
        if sha256_path is not None:
            print(f"  校验文件: {sha256_path}")
        return 0
    except MergeError as exc:
        print(f"错误: {exc}", file=sys.stderr)
        return 1
    except OSError as exc:
        print(f"错误: 文件操作失败: {exc}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
