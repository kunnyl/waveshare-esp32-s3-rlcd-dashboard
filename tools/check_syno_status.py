#!/usr/bin/env python3
"""读取群晖系统信息、资源利用率、存储与 Docker 容器概况。

功能：
    - 获取 System.Info 并输出基础字段；
    - 获取 CPU、内存、网络利用率及存储磁盘/卷信息；
    - 获取 SYNO.Docker.Container.list 输出容器总数和状态汇总；
    - 用于快速确认群晖 API 返回字段和当前设备状态。

用法：
    export SYNO_BASE_URL="http://192.168.1.10:5000"
    export SYNO_ACCOUNT="your_account"
    export SYNO_PASSWORD="your_password"
    python tools/check_syno_status.py

    # 也可以使用命令行参数
    python tools/check_syno_status.py --base-url http://192.168.1.10:5000 \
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


def main() -> int:
    parser = argparse.ArgumentParser(description="读取群晖系统信息、资源利用率、存储与 Docker 概况")
    add_syno_args(parser)
    add_http_args(parser)
    args = parser.parse_args()

    client = create_syno_client(parser, args)
    try:
        client.login(version=7, fmt="cookie")
        with client:
            print("=== 3. System Info ===")
            response = client.call("SYNO.Core.System", "info", 3)
            data = response.get("data", {})
            for key in sorted(data):
                value = data[key]
                if isinstance(value, (str, int, float, bool, type(None))):
                    print(f"  {key} = {value}")
                elif isinstance(value, list):
                    print(f"  {key} = list({len(value)} items) = {value[:3]}")
                else:
                    print(f"  {key} = {str(value)[:200]}")

            print("\n=== 4. Utilization ===")
            response = client.call("SYNO.Core.System.Utilization", "get", 1)
            data = response.get("data", {})
            cpu = data.get("cpu", {})
            total = cpu.get("user_load", 0) + cpu.get("system_load", 0) + cpu.get("other_load", 0)
            print(
                f"  cpu total = {total}%  (user={cpu.get('user_load')} "
                f"sys={cpu.get('system_load')} other={cpu.get('other_load')})"
            )
            print("  cpu FULL = " + json.dumps(cpu))
            print("  memory FULL = " + json.dumps(data.get("memory", {})))
            for network in data.get("network", []):
                rx = network.get("rx", 0) / 1024 / 1024
                tx = network.get("tx", 0) / 1024 / 1024
                print(f"  network.{network.get('device')}: rx={rx:.2f}MB/s tx={tx:.2f}MB/s")
            print("  KEYS = " + str(sorted(data.keys())))

            print("\n=== 5. Storage ===")
            response = client.call("SYNO.Storage.CGI.Storage", "load_info", 1)
            data = response.get("data", {})
            print("  TOP KEYS = " + str(sorted(data.keys())))
            disks = data.get("disks", [])
            for disk in disks:
                try:
                    disk_size = float(disk.get("size", 0) or 0)
                except (TypeError, ValueError):
                    disk_size = 0.0
                print(
                    "  disk[%s] name=%s temp=%sC status=%s smart=%s size=%.1fGB"
                    % (
                        disk.get("id"),
                        disk.get("name"),
                        disk.get("temp"),
                        disk.get("status"),
                        disk.get("smart_status"),
                        disk_size / 1024 ** 3,
                    )
                )
            if disks:
                print("  disk[0] ALL FIELDS = " + str(sorted(disks[0].keys())))
            volumes = data.get("volumes", [])
            for volume in volumes:
                try:
                    used = float(volume.get("size", {}).get("used", 0) or 0)
                except (TypeError, ValueError):
                    used = 0.0
                try:
                    total = float(volume.get("size", {}).get("total", 0) or 0)
                except (TypeError, ValueError):
                    total = 0.0
                percent = used / total * 100 if total else 0
                print(
                    "  vol[%s] status=%s %.1f/%.1fGB (%.1f%%) fs=%s"
                    % (
                        volume.get("id"),
                        volume.get("status"),
                        used / 1024 ** 3,
                        total / 1024 ** 3,
                        percent,
                        volume.get("fs_type"),
                    )
                )
            if volumes:
                print("  vol[0] ALL FIELDS = " + str(sorted(volumes[0].keys())))
            others = {key: value for key, value in data.items() if key not in ("disks", "volumes")}
            if others:
                print("  OTHER STORAGE KEYS = " + str(list(others.keys())))

            print("\n=== 6. Docker ===")
            response = client.call("SYNO.Docker.Container", "list", 1)
            if response.get("success"):
                container_data = response.get("data", {})
                if isinstance(container_data, dict):
                    containers = container_data.get("containers", [])
                elif isinstance(container_data, list):
                    containers = container_data
                else:
                    containers = []
                run = sum(1 for c in containers if str(c.get("state", "")).lower() == "running")
                stop = sum(
                    1 for c in containers if str(c.get("state", "")).lower() in ("stopped", "exited")
                )
                error = sum(
                    1
                    for c in containers
                    if str(c.get("state", "")).lower() in ("error", "unhealthy")
                )
                print(f"  total={len(containers)} running={run} stopped={stop} err={error}")
                if containers:
                    print("  c[0] ALL FIELDS = " + str(sorted(containers[0].keys())))
                    for container in containers[:5]:
                        print(
                            "    %s: state=%s health=%s"
                            % (
                                container.get("name", "?"),
                                container.get("state"),
                                container.get("health", "-"),
                            )
                        )
            else:
                print("  FAIL: " + str(response))
    except (SynoError, HttpClientError) as exc:
        print(f"错误: {exc}", file=sys.stderr)
        return 1
    print("\nDone.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
