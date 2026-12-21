#!/usr/bin/env python3
"""通用 HTTP 请求辅助模块（仅依赖 Python 标准库）。

功能：
    - 提供带 Cookie 会话的 HTTP/HTTPS 请求封装，支持查询参数、超时和自定义请求头；
    - 提供 JSON 响应解析，并在网络错误或 HTTP 状态异常时抛出统一异常；
    - 供 tools/ 下其他脚本复用，不绑定具体主机、账号或业务接口。

用法：
    作为模块导入，不直接运行：
        from http_client import HttpClient, add_http_args
        parser = argparse.ArgumentParser()
        add_http_args(parser)
        client = HttpClient(timeout=10, insecure=False)
        data = client.get_json("http://127.0.0.1:5000/api", params={"key": "value"})

参数说明：
    HttpClient(timeout=10, insecure=False)
        timeout  请求超时秒数
        insecure 是否跳过 HTTPS 证书校验（仅用于自签名证书设备）
"""

from __future__ import annotations

import http.cookiejar
import json
import socket
import ssl
import urllib.error
import urllib.parse
import urllib.request
from typing import Any, Dict, Mapping, Optional, Tuple


class HttpClientError(RuntimeError):
    """HTTP 请求或响应解析失败时抛出的异常。"""


class HttpClient:
    """带 Cookie 会话的轻量 HTTP 客户端。"""

    def __init__(self, timeout: float = 10.0, insecure: bool = False, user_agent: str = "rlcd-tools/1.0"):
        self.timeout = timeout
        self.user_agent = user_agent
        handlers = [urllib.request.HTTPCookieProcessor(http.cookiejar.CookieJar())]
        if insecure:
            handlers.append(urllib.request.HTTPSHandler(context=ssl._create_unverified_context()))
        self._opener = urllib.request.build_opener(*handlers)

    @staticmethod
    def _build_url(url: str, params: Optional[Mapping[str, Any]] = None) -> str:
        if not params:
            return url
        query = urllib.parse.urlencode({key: value for key, value in params.items() if value is not None}, doseq=True)
        separator = "&" if urllib.parse.urlsplit(url).query else "?"
        return f"{url}{separator}{query}"

    def request(
        self,
        url: str,
        params: Optional[Mapping[str, Any]] = None,
        headers: Optional[Mapping[str, str]] = None,
        method: str = "GET",
    ) -> Tuple[int, Dict[str, str], str]:
        """发送请求并返回 (HTTP 状态码, 响应头, 响应文本)。

        网络层错误会抛出 HttpClientError；HTTP 4xx/5xx 作为正常响应返回，便于探测脚本判断。
        """
        full_url = self._build_url(url, params)
        merged_headers = {"User-Agent": self.user_agent}
        if headers:
            merged_headers.update(headers)
        request = urllib.request.Request(full_url, headers=merged_headers, method=method)
        try:
            with self._opener.open(request, timeout=self.timeout) as response:
                raw = response.read()
                return response.status, dict(response.headers.items()), raw.decode("utf-8", errors="replace")
        except urllib.error.HTTPError as exc:
            raw = exc.read().decode("utf-8", errors="replace")
            return exc.code, dict(exc.headers.items()), raw
        except urllib.error.URLError as exc:
            raise HttpClientError(f"网络请求失败: {full_url} ({exc.reason})") from exc
        except (TimeoutError, socket.timeout) as exc:
            raise HttpClientError(f"请求超时: {full_url}") from exc

    def get_json(
        self,
        url: str,
        params: Optional[Mapping[str, Any]] = None,
        headers: Optional[Mapping[str, str]] = None,
    ) -> Any:
        """发送 GET 请求并解析 JSON；HTTP 状态非 2xx 或 JSON 无效时抛出 HttpClientError。"""
        status, _, text = self.request(url, params=params, headers=headers)
        if not 200 <= status < 300:
            preview = text[:300].replace("\n", " ")
            raise HttpClientError(f"HTTP {status}: {url} -> {preview}")
        try:
            return json.loads(text)
        except json.JSONDecodeError as exc:
            preview = text[:300].replace("\n", " ")
            raise HttpClientError(f"响应不是有效 JSON: {url} -> {preview}") from exc


def add_http_args(parser) -> None:
    """为 argparse.ArgumentParser 添加通用 HTTP 参数。"""
    parser.add_argument("--timeout", type=float, default=10.0, help="请求超时秒数（默认 10）")
    parser.add_argument("--insecure", action="store_true", help="跳过 HTTPS 证书校验（仅用于自签名证书设备）")
