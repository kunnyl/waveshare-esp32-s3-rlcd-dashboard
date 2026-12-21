#!/usr/bin/env python3
"""按规范流程检查群晖 DSM API 与 Docker socket proxy。

功能：
    - Step 1: 先查询 SYNO.API.Info，获取核心 API 的真实 path 和版本；
    - Step 2: 按查到的 path/version 登录，并启用 SynoToken；
    - Step 3: 读取硬盘、存储和磁盘 IO 利用率字段；
    - Step 4: 探测 Docker socket proxy 的 ping、version 和 containers 接口。

用法：
    export SYNO_BASE_URL="http://192.168.1.10:5000"
    export SYNO_ACCOUNT="your_account"
    export SYNO_PASSWORD="your_password"
    export DOCKER_API_URL="http://192.168.1.10:2375"
    python tools/check_syno_api_flow.py

    # 也可以使用命令行参数
    python tools/check_syno_api_flow.py --base-url http://192.168.1.10:5000 \
        --account your_account --password your_password \
        --docker-url http://192.168.1.10:2375

参数：
    --base-url            群晖地址（或环境变量 SYNO_BASE_URL）
    --account             登录账号（或环境变量 SYNO_ACCOUNT）
    --password            登录密码（或环境变量 SYNO_PASSWORD，推荐环境变量）
    --docker-url          Docker Engine / docker-socket-proxy 地址（或环境变量 DOCKER_API_URL）
    --docker-api-version  Docker API 版本前缀（默认 v1.45，或环境变量 DOCKER_API_VERSION）
    --timeout             请求超时秒数（默认 10）
    --insecure            跳过 HTTPS 证书校验（仅用于自签名证书设备）
"""

from __future__ import annotations

import argparse
import json
import os
import sys

from docker_api import add_docker_args, docker_url
from http_client import HttpClientError, add_http_args
from syno_client import SynoError, add_syno_args, create_syno_client


def _mask(value: str) -> str:
    if not value:
        return "(none)"
    return f"{value[:6]}... (len={len(value)})"


def main() -> int:
    parser = argparse.ArgumentParser(description="按规范流程检查群晖 DSM API 与 Docker socket proxy")
    add_syno_args(parser)
    add_docker_args(parser)
    parser.add_argument(
        "--docker-api-version",
        default=os.environ.get("DOCKER_API_VERSION", "v1.45"),
        help="Docker API 版本前缀（默认 v1.45，或环境变量 DOCKER_API_VERSION）",
    )
    add_http_args(parser)
    args = parser.parse_args()

    client = create_syno_client(parser, args)
    try:
        print("=== Step 1: SYNO.API.Info query=all (拿核心 API 的真实 path/version) ===")
        apis = client.query_apis()
        targets = [
            "SYNO.API.Auth",
            "SYNO.Core.System",
            "SYNO.Core.System.Utilization",
            "SYNO.Storage.CGI.Storage",
            "SYNO.Docker.Container",
        ]
        for target in targets:
            meta = apis.get(target, {})
            print(f"  {target}")
            print(
                f"    path={meta.get('path', '?')}  "
                f"min={meta.get('minVersion', '?')}  max={meta.get('maxVersion', '?')}"
            )

        print("\n=== Step 2: 规范登录 ===")
        auth_meta = apis.get("SYNO.API.Auth")
        if not auth_meta:
            raise SynoError("API.Info 中未找到 SYNO.API.Auth")
        auth_path = auth_meta.get("path", "entry.cgi")
        auth_version = auth_meta.get("maxVersion", 7)
        print(f"  path={auth_path} version={auth_version}")
        client.login(version=auth_version, path=auth_path, fmt="sid", enable_token=True)
        print(f"  登录成功: sid={_mask(client.sid or '')}  syno_token={_mask(client.token or '')}")

        with client:
            print("\n=== Step 3: Storage.load_info (硬盘维度字段) ===")
            storage_response = client.call("SYNO.Storage.CGI.Storage", "load_info", use_token=True)
            disks = storage_response.get("data", {}).get("disks", [])
            for disk in disks:
                size_total = int(disk.get("size_total", "0") or 0)
                print(f"  disk={disk.get('id')}")
                print(
                    f"    name={disk.get('name')}  model={disk.get('model')}  "
                    f"vendor={str(disk.get('vendor', '')).strip()}"
                )
                print(f"    size_total={size_total / 1024 ** 3:.1f}GB  temp={disk.get('temp')}C")
                print(
                    f"    status={disk.get('status')}  smart={disk.get('smart_status')}  "
                    f"allocation_role={disk.get('allocation_role')}"
                )
                print(f"    used_by={disk.get('used_by')}\n")

            util_response = client.call("SYNO.Core.System.Utilization", "get", use_token=True)
            util_disks = util_response.get("data", {}).get("disk", {}).get("disk", [])
            print("  Utilization 每块盘 IO 利用率:")
            for disk in util_disks:
                print(
                    f"    {disk.get('display_name')} ({disk.get('device')}): "
                    f"util={disk.get('utilization')}%  read={disk.get('read_byte')}  "
                    f"write={disk.get('write_byte')}"
                )

            print(f"\n=== Step 4: docker-socket-proxy @ {args.docker_url} ===")
            print("  4a: ping")
            try:
                status, _, text = client.http.request(docker_url(args.docker_url, "/_ping"))
                print(f"    GET /_ping => {status} body={text}")
            except HttpClientError as exc:
                print(f"    GET /_ping => FAILED: {exc}")

            version_path = f"/{args.docker_api_version}/version"
            print("  4b: version")
            try:
                status, _, text = client.http.request(docker_url(args.docker_url, version_path))
                print(f"    GET {version_path} => {status}")
                if status == 200:
                    version_info = json.loads(text)
                    print(
                        f"    DockerVersion={version_info.get('Version')}  "
                        f"ApiVersion={version_info.get('ApiVersion')}  OS={version_info.get('Os')}"
                    )
            except (HttpClientError, ValueError) as exc:
                print(f"    GET {version_path} => FAILED: {exc}")

            containers_path = f"/{args.docker_api_version}/containers/json"
            print("  4c: containers/json (all)")
            try:
                status, _, text = client.http.request(
                    docker_url(args.docker_url, containers_path), params={"all": "1"}
                )
                print(f"    GET {containers_path}?all=1 => {status}")
                if status == 200:
                    containers = json.loads(text)
                    print(f"    total containers: {len(containers)}")
                    counts = {"running": 0, "stopped": 0, "error": 0, "other": 0}
                    for container in containers:
                        state = container.get("State", "unknown")
                        names = (container.get("Names") or ["?"])[0]
                        short_image = container.get("Image", "?").split(":")[0][:24]
                        print(f"      {state:12s}  {short_image:24s}  {names}")
                        if state == "running":
                            counts["running"] += 1
                        elif state in ("exited", "created", "stopped"):
                            counts["stopped"] += 1
                        elif state in ("restarting", "error", "unhealthy"):
                            counts["error"] += 1
                        else:
                            counts["other"] += 1
                    print(
                        f"    => running={counts['running']}  stopped/exit={counts['stopped']}  "
                        f"error={counts['error']}  other={counts['other']}"
                    )
            except (HttpClientError, ValueError) as exc:
                print(f"    GET {containers_path}?all=1 => FAILED: {exc}")
    except (SynoError, HttpClientError) as exc:
        print(f"错误: {exc}", file=sys.stderr)
        return 1
    print("\nDone.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
