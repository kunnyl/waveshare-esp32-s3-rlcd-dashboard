#!/usr/bin/env python3
"""群晖 DSM Web API 通用客户端与命令行参数辅助模块。

功能：
    - 统一封装 DSM 登录、sid/Token 保持、API.Info 查询、API 调用与登出；
    - 从命令行参数或环境变量读取连接信息，不在脚本中保存主机、账号或密码；
    - 供 tools/ 下群晖诊断脚本复用。

用法：
    作为模块导入，不直接运行：
        import argparse
        from http_client import add_http_args
        from syno_client import SynoClient, add_syno_args, create_syno_client

        parser = argparse.ArgumentParser(description="示例")
        add_syno_args(parser)
        add_http_args(parser)
        args = parser.parse_args()
        client = create_syno_client(parser, args)
        client.login(version=7, fmt="cookie")
        with client:
            data = client.call("SYNO.Core.System", "info", version=3)

环境变量：
    SYNO_BASE_URL  群晖 DSM 地址，例如 http://192.168.1.10:5000
    SYNO_ACCOUNT   登录账号
    SYNO_PASSWORD  登录密码（推荐使用环境变量，避免出现在命令历史中）

说明：
    --password 也可以直接传入，但会出现在 shell 历史和进程列表中，仅建议临时测试使用。
"""

from __future__ import annotations

import os
from typing import Any, Dict, Optional

from http_client import HttpClient, HttpClientError


class SynoError(RuntimeError):
    """群晖 API 调用或登录失败时抛出的异常。"""


def add_syno_args(parser) -> None:
    """为 argparse.ArgumentParser 添加群晖连接与认证参数。"""
    parser.add_argument(
        "--base-url",
        default=os.environ.get("SYNO_BASE_URL"),
        help="群晖地址，例如 http://192.168.1.10:5000（或设置 SYNO_BASE_URL）",
    )
    parser.add_argument(
        "--account",
        default=os.environ.get("SYNO_ACCOUNT"),
        help="登录账号（或设置 SYNO_ACCOUNT）",
    )
    parser.add_argument(
        "--password",
        default=os.environ.get("SYNO_PASSWORD"),
        help="登录密码（或设置 SYNO_PASSWORD，推荐用环境变量）",
    )


def require_syno_args(parser, args) -> None:
    """检查群晖连接参数，缺失时调用 parser.error 输出明确提示。"""
    missing = []
    if not args.base_url:
        missing.append("--base-url / SYNO_BASE_URL")
    if not args.account:
        missing.append("--account / SYNO_ACCOUNT")
    if not args.password:
        missing.append("--password / SYNO_PASSWORD")
    if missing:
        parser.error("缺少群晖连接参数: " + ", ".join(missing))


def create_syno_client(parser, args) -> "SynoClient":
    """根据命令行参数创建 SynoClient，并校验必填连接参数。"""
    require_syno_args(parser, args)
    return SynoClient(
        base_url=args.base_url,
        account=args.account,
        password=args.password,
        timeout=args.timeout,
        insecure=args.insecure,
    )


class SynoClient:
    """群晖 DSM Web API 客户端。"""

    def __init__(
        self,
        base_url: str,
        account: Optional[str] = None,
        password: Optional[str] = None,
        timeout: float = 10.0,
        insecure: bool = False,
    ):
        self.base_url = base_url.rstrip("/")
        self.account = account
        self.password = password
        self.http = HttpClient(timeout=timeout, insecure=insecure)
        self.sid: Optional[str] = None
        self.token: Optional[str] = None
        self.apis: Optional[Dict[str, Any]] = None

    def _url(self, path: str) -> str:
        return f"{self.base_url}/webapi/{path.lstrip('/')}"

    def query_apis(self, use_sid: bool = False) -> Dict[str, Any]:
        """查询 SYNO.API.Info，缓存并返回 API 元数据字典。"""
        params: Dict[str, Any] = {
            "api": "SYNO.API.Info",
            "method": "query",
            "version": 1,
            "query": "all",
        }
        if use_sid and self.sid:
            params["_sid"] = self.sid
        response = self.http.get_json(self._url("query.cgi"), params=params)
        if not response.get("success"):
            error = response.get("error", {})
            raise SynoError(f"查询 SYNO.API.Info 失败: error_code={error.get('code', '?')}")
        self.apis = response.get("data", {})
        return self.apis

    def login(
        self,
        version: int = 7,
        path: str = "entry.cgi",
        fmt: str = "cookie",
        enable_token: bool = False,
    ) -> Dict[str, Any]:
        """登录 DSM，保存 sid 和可选 SynoToken。"""
        if not self.account or self.password is None:
            raise SynoError("登录需要账号和密码")
        params: Dict[str, Any] = {
            "api": "SYNO.API.Auth",
            "method": "login",
            "version": version,
            "account": self.account,
            "passwd": self.password,
            "session": "DSM",
            "format": fmt,
        }
        if enable_token:
            params["enable_syno_token"] = "yes"
        response = self.http.get_json(self._url(path), params=params)
        if not response.get("success"):
            error = response.get("error", {})
            raise SynoError(f"登录失败: error_code={error.get('code', '?')} ({error.get('errors') or error})")
        data = response.get("data", {})
        sid = data.get("sid")
        if not sid:
            raise SynoError("登录响应中缺少 sid")
        self.sid = sid
        self.token = data.get("synotoken") or data.get("SynoToken")
        return response

    def call(
        self,
        api: str,
        method: str,
        version: Optional[int] = None,
        extra: Optional[Dict[str, Any]] = None,
        use_token: bool = False,
        path: Optional[str] = None,
    ) -> Dict[str, Any]:
        """调用 DSM API。

        version 指定时使用显式版本并默认走 entry.cgi；
        version 为 None 时从已查询的 API.Info 中取 path 和 maxVersion。
        """
        if version is None:
            if self.apis is None:
                self.query_apis()
            meta = (self.apis or {}).get(api)
            if not meta:
                raise SynoError(f"API.Info 中未找到接口: {api}")
            path = path or meta.get("path", "entry.cgi")
            version = meta.get("maxVersion", 1)
        else:
            path = path or "entry.cgi"
        params: Dict[str, Any] = {
            "api": api,
            "method": method,
            "version": version,
            "_sid": self.sid,
        }
        if extra:
            params.update(extra)
        headers: Dict[str, str] = {}
        if use_token and self.token:
            params["SynoToken"] = self.token
            headers["X-SYNO-TOKEN"] = self.token
        return self.http.get_json(self._url(path), params=params, headers=headers)

    def logout(self) -> None:
        """尽力登出；网络或接口异常时忽略，避免覆盖主流程错误。"""
        if not self.sid:
            return
        try:
            self.http.get_json(
                self._url("entry.cgi"),
                params={
                    "api": "SYNO.API.Auth",
                    "method": "logout",
                    "version": 3,
                    "session": "DSM",
                    "_sid": self.sid,
                },
            )
        except (SynoError, HttpClientError):
            pass
        finally:
            self.sid = None
            self.token = None

    def __enter__(self) -> "SynoClient":
        return self

    def __exit__(self, exc_type, exc, tb) -> None:
        self.logout()
