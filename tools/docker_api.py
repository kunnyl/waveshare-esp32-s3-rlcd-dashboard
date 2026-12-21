#!/usr/bin/env python3
"""Docker Engine HTTP API 通用访问辅助模块。

功能：
    - 为 Docker API / docker-socket-proxy 探测脚本提供统一的地址参数；
    - 拼接 Docker API 请求地址，不绑定具体主机或端口。

用法：
    作为模块导入，不直接运行：
        import argparse
        from http_client import add_http_args, HttpClient
        from docker_api import add_docker_args, docker_url

        parser = argparse.ArgumentParser(description="示例")
        add_docker_args(parser)
        add_http_args(parser)
        args = parser.parse_args()
        client = HttpClient(timeout=args.timeout, insecure=args.insecure)
        data = client.get_json(docker_url(args.docker_url, "/containers/json"), params={"all": "1"})

环境变量：
    DOCKER_API_URL  Docker Engine 或 docker-socket-proxy 地址，默认 http://127.0.0.1:2375
"""

from __future__ import annotations

import os

DEFAULT_DOCKER_URL = "http://127.0.0.1:2375"


def add_docker_args(parser) -> None:
    """为 argparse.ArgumentParser 添加 Docker API 地址参数。"""
    parser.add_argument(
        "--docker-url",
        default=os.environ.get("DOCKER_API_URL", DEFAULT_DOCKER_URL),
        help=f"Docker Engine / docker-socket-proxy 地址（默认 {DEFAULT_DOCKER_URL}，或设置 DOCKER_API_URL）",
    )


def docker_url(base_url: str, path: str) -> str:
    """拼接 Docker API 完整地址。"""
    return f"{base_url.rstrip('/')}/{path.lstrip('/')}"
