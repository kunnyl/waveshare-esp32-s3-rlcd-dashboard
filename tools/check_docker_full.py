#!/usr/bin/env python3
"""通过 Docker Engine HTTP API 列出容器状态并读取版本信息。

功能：
    - 调用 /containers/json?all=1 获取全部容器并统计 running/stopped/error/created 数量；
    - 调用 /version 输出 Docker 版本与 API 版本；
    - 适用于本地 Docker daemon 或 docker-socket-proxy。

用法：
    python tools/check_docker_full.py
    python tools/check_docker_full.py --docker-url http://192.168.1.10:2375
    DOCKER_API_URL=http://192.168.1.10:2375 python tools/check_docker_full.py

参数：
    --docker-url  Docker Engine / docker-socket-proxy 地址（默认 http://127.0.0.1:2375，或环境变量 DOCKER_API_URL）
    --timeout     请求超时秒数（默认 10）
    --insecure    跳过 HTTPS 证书校验（仅用于自签名证书设备）
"""

from __future__ import annotations

import argparse
import json
import sys

from docker_api import add_docker_args, docker_url
from http_client import HttpClient, HttpClientError, add_http_args


def main() -> int:
    parser = argparse.ArgumentParser(description="通过 Docker Engine HTTP API 列出容器状态和版本")
    add_docker_args(parser)
    add_http_args(parser)
    args = parser.parse_args()

    client = HttpClient(timeout=args.timeout, insecure=args.insecure)
    try:
        print("=== docker-socket-proxy: /containers/json?all=1 ===")
        containers = client.get_json(docker_url(args.docker_url, "/containers/json"), params={"all": "1"})
        if not isinstance(containers, list):
            print(f"错误: /containers/json 返回格式不是列表: {type(containers).__name__}", file=sys.stderr)
            return 1
        print(f"total: {len(containers)}")

        counts = {"running": 0, "stopped": 0, "error": 0, "created": 0, "other": 0}
        tags = {
            "running": "✅",
            "stopped": "⏹",
            "error": "❌",
            "created": "🆕",
            "other": "❓",
        }
        for container in containers:
            container_id = container.get("Id", "?")[:12]
            names = (container.get("Names") or ["?"])[0].lstrip("/")
            state = container.get("State", "?")
            image = container.get("Image", "?")
            short_image = image.split(":")[0].split("/")[-1][:28]
            if state == "running":
                group = "running"
            elif state in ("exited", "stopped"):
                group = "stopped"
            elif state == "error":
                group = "error"
            elif state == "created":
                group = "created"
            else:
                group = "other"
            counts[group] += 1
            print(f"  {tags[group]} {state:12s}  {container_id}  {short_image:28s}  {names}")

        print(
            f"\n汇总: running={counts['running']}  stopped/exited={counts['stopped']}  "
            f"error={counts['error']}  created={counts['created']}  other={counts['other']}"
        )
        print(f"      总计={sum(counts.values())}")

        print("\n=== /version 完整 ===")
        try:
            version = client.get_json(docker_url(args.docker_url, "/version"))
            print(json.dumps(version, indent=2, ensure_ascii=False))
        except HttpClientError as exc:
            print(f"  获取 /version 失败: {exc}", file=sys.stderr)
    except HttpClientError as exc:
        print(f"错误: {exc}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
