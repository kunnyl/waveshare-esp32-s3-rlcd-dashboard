#!/usr/bin/env python3
"""探测群晖 DSM 中 Docker 替代信息源及磁盘/存储字段。

功能：
    - 通过 SYNO.Core.Package.list 查找 Container Manager / Docker 套件信息；
    - 读取 System.Info、BackgroundTask、Storage.load_info 并整理关键字段；
    - 用于确认群晖 API 是否能提供容器状态、硬盘与存储池数据。

用法：
    export SYNO_BASE_URL="http://192.168.1.10:5000"
    export SYNO_ACCOUNT="your_account"
    export SYNO_PASSWORD="your_password"
    python tools/check_docker_alt.py

    # 也可以使用命令行参数
    python tools/check_docker_alt.py --base-url http://192.168.1.10:5000 \
        --account your_account --password your_password

参数：
    --base-url   群晖地址（或环境变量 SYNO_BASE_URL）
    --account    登录账号（或环境变量 SYNO_ACCOUNT）
    --password   登录密码（或环境变量 SYNO_PASSWORD，推荐环境变量）
    --timeout    请求超时秒数（默认 10）
    --insecure   跳过 HTTPS 证书校验（仅用于自签名证书设备）
"""

from __future__ import annotations

import argparse
import json
import sys

from http_client import HttpClientError, add_http_args
from syno_client import SynoError, add_syno_args, create_syno_client


def _text(value) -> str:
    return "" if value is None else str(value)


def main() -> int:
    parser = argparse.ArgumentParser(description="探测群晖 Docker 替代信息源及磁盘/存储字段")
    add_syno_args(parser)
    add_http_args(parser)
    args = parser.parse_args()

    client = create_syno_client(parser, args)
    try:
        client.login(version=7, fmt="cookie")
        with client:
            print("=== 方案 A: SYNO.Core.Package.list (Container Manager 完整字段) ===")
            response = client.call("SYNO.Core.Package", "list", 2)
            packages = response.get("data", {}).get("packages", [])
            for package in packages:
                name = package.get("name", "")
                if "container" in name.lower() or "docker" in name.lower():
                    print(json.dumps(package, indent=2, ensure_ascii=False))

            print("\n=== 方案 B: System.Info 完整字段 ===")
            response = client.call("SYNO.Core.System", "info", 3)
            info = response.get("data", {})
            ignored = {
                "time", "up_time", "firmware_date", "serial", "sata_dev",
                "usb_dev", "external_pci_slot_info", "fan_list", "gpu",
            }
            interesting = {key: info[key] for key in sorted(info) if key not in ignored}
            print(json.dumps(interesting, indent=2, ensure_ascii=False))

            print("\n=== 方案 C: BackgroundTask ===")
            response = client.call("SYNO.Core.BackgroundTask", "list", 1)
            print(json.dumps(response, indent=2, ensure_ascii=False)[:2000])

            print("\n=== 方案 D: Storage.load_info (disk ↔ volume 关系) ===")
            response = client.call("SYNO.Storage.CGI.Storage", "load_info", 1)
            data = response.get("data", {})

            print("\n--- disks[] 关键字段 ---")
            for disk in data.get("disks", []):
                total = int(disk.get("size_total", 0) or 0)
                print(
                    f"  disk={disk.get('id')}  name={disk.get('name')}  "
                    f"model={_text(disk.get('model'))[:22]:22s}  temp={disk.get('temp')}C  "
                    f"status={_text(disk.get('status')):8s}  smart={_text(disk.get('smart_status')):8s}  "
                    f"allocation_role={disk.get('allocation_role')}  size_total={total / 1024 ** 3:.1f}GB"
                )

            print("\n--- volumes[] 关键字段 ---")
            for volume in data.get("volumes", []):
                size = volume.get("size", {})
                total_b = int(size.get("total", "0") or 0)
                used_b = int(size.get("used", "0") or 0)
                print(
                    f"  vol={_text(volume.get('id')):12s}  path={_text(volume.get('vol_path')):10s}  "
                    f"raidType={_text(volume.get('raidType')):10s}  status={_text(volume.get('status')):8s}  "
                    f"pool={_text(volume.get('pool_path')):10s}  used={used_b / 1024 ** 3:.1f}GB / "
                    f"total={total_b / 1024 ** 3:.1f}GB  ({used_b / max(total_b, 1) * 100:.0f}%)"
                )

            print("\n--- storagePools[] (磁盘池) ---")
            for pool in data.get("storagePools", []):
                print(
                    f"  pool={_text(pool.get('pool_name')):10s}  used_by={_text(pool.get('used_by')):16s}  "
                    f"raidType={_text(pool.get('raid_type')):10s}  disks={pool.get('disks', [])}"
                )
    except (SynoError, HttpClientError) as exc:
        print(f"错误: {exc}", file=sys.stderr)
        return 1
    finally:
        client.logout()
    print("\nDone.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
