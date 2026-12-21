#!/usr/bin/env python3
"""探测 Docker Engine / docker-socket-proxy 可用端点与 API 版本。

功能：
    - 依次请求 /_ping、/version、各 API 版本的 version/containers/info/images 端点；
    - 输出每个请求的 HTTP 状态码和响应片段，便于判断代理开放了哪些接口；
    - 额外输出指定版本的 containers/json 响应头和正文片段。

用法：
    python tools/check_docker_proxy.py
    python tools/check_docker_proxy.py --docker-url http://192.168.1.10:2375
    python tools/check_docker_proxy.py --docker-url http://192.168.1.10:2375 \
        --api-versions v1.45,v1.44,v1.43

参数：
    --docker-url    Docker Engine / docker-socket-proxy 地址（默认 http://127.0.0.1:2375，或环境变量 DOCKER_API_URL）
    --api-versions  要测试的 API 版本列表，逗号分隔（默认 v1.45,v1.43,v1.41）
    --timeout       请求超时秒数（默认 10）
    --insecure      跳过 HTTPS 证书校验（仅用于自签名证书设备）
"""

from __future__ import annotations

import argparse
import sys

from docker_api import add_docker_args, docker_url
from http_client import HttpClient, HttpClientError, add_http_args


def main() -> int:
    parser = argparse.ArgumentParser(description="探测 Docker Engine / docker-socket-proxy 可用端点")
    add_docker_args(parser)
    parser.add_argument(
        "--api-versions",
        default="v1.45,v1.43,v1.41",
        help="要测试的 Docker API 版本，逗号分隔（默认 v1.45,v1.43,v1.41）",
    )
    add_http_args(parser)
    args = parser.parse_args()

    versions = [item.strip() for item in args.api_versions.split(",") if item.strip()]
    if not versions:
        parser.error("--api-versions 至少需要一个版本号")

    tests = [
        ("GET", "/_ping", None),
        ("GET", "/version", None),
    ]
    for version in versions:
        tests.extend(
            [
                ("GET", f"/{version}/version", None),
                ("GET", f"/{version}/containers/json", {"all": "1"}),
                ("GET", f"/{version}/containers/json", {"all": "1", "limit": "100"}),
                ("GET", f"/{version}/info", None),
                ("GET", f"/{version}/images/json", None),
            ]
        )
    tests.extend(
        [
            ("GET", "/containers/json", {"all": "1"}),
            ("GET", "/info", None),
        ]
    )

    client = HttpClient(timeout=args.timeout, insecure=args.insecure)
    print(f"=== docker-socket-proxy 探测: {args.docker_url} ===")
    for method, path, params in tests:
        try:
            status, _, text = client.request(docker_url(args.docker_url, path), params=params, method=method)
            body = text[:120] if text else ""
            suffix = f" {params}" if params else ""
            print(f"  {method} {path}{suffix}  =>  {status}  {body}")
        except HttpClientError as exc:
            print(f"  {method} {path}  =>  FAILED: {exc}")

    detail_version = versions[0]
    detail_path = f"/{detail_version}/containers/json"
    print(f"\n=== 试试 {detail_path}?all=1 详细头 ===")
    try:
        status, headers, text = client.request(
            docker_url(args.docker_url, detail_path), params={"all": "1"}
        )
        print(f"  status={status}")
        print(f"  headers={headers}")
        print(f"  body={text[:500]}")
    except HttpClientError as exc:
        print(f"  FAILED: {exc}", file=sys.stderr)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
