#!/usr/bin/env python3
"""查看群晖套件运行状态并测试 DownloadStation API 各版本方法。

功能：
    - 调用 SYNO.Core.Package.list 输出全部套件名称、显示名、状态、运行状态和版本；
    - 调用 SYNO.Core.Package.Server.list 查看套件服务列表；
    - 依次测试 DownloadStation.Task 的 list/tasks/get 方法在 version 1-3 下的可用性；
    - 打印常见 DSM API 错误码说明，便于排查权限或接口不存在问题。

用法：
    export SYNO_BASE_URL="http://192.168.1.10:5000"
    export SYNO_ACCOUNT="your_account"
    export SYNO_PASSWORD="your_password"
    python tools/check_package_status.py

    # 也可以使用命令行参数
    python tools/check_package_status.py --base-url http://192.168.1.10:5000 \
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
import sys

from http_client import HttpClientError, add_http_args
from syno_client import SynoError, add_syno_args, create_syno_client


def call_with_error(client, api: str, method: str, version: int, extra=None):
    """调用 API 并返回 (原始响应, error_code, error_details)。"""
    response = client.call(api, method, version, extra)
    error = response.get("error", {})
    return response, error.get("code", "?"), error.get("errors", {})


def main() -> int:
    parser = argparse.ArgumentParser(description="查看群晖套件运行状态并测试 DownloadStation API")
    add_syno_args(parser)
    add_http_args(parser)
    args = parser.parse_args()

    client = create_syno_client(parser, args)
    try:
        client.login(version=7, fmt="cookie")
        with client:
            print("=== 1. SYNO.Core.Package.list v2 全包 ===")
            response, code, _ = call_with_error(client, "SYNO.Core.Package", "list", 2)
            print(f"  err={code}  success={response.get('success')}")
            packages = response.get("data", {}).get("packages", [])
            print(f"  total pkgs: {len(packages)}")
            for package in packages:
                print(
                    f"    {package.get('name', ''):30s} display={package.get('display_name', ''):20s} "
                    f"status={package.get('status', ''):8s} running={str(package.get('running', '')):5s} "
                    f"enabled={str(package.get('enabled', '')):5s} ver={package.get('version', '')}"
                )

            print("\n=== 2. SYNO.Core.Package.Server list v2 ===")
            response, code, _ = call_with_error(client, "SYNO.Core.Package.Server", "list", 2)
            print(f"  err={code}  success={response.get('success')}")
            data = response.get("data", {})
            packages2 = data.get("packages", data) if isinstance(data, dict) else data
            print(f"  count: {len(packages2) if isinstance(packages2, list) else 'dict'}")
            if isinstance(packages2, list):
                for package in packages2:
                    name = package.get("name", package.get("id", ""))
                    print(f"    {name:30s}  status={package.get('status', '')}")

            print("\n=== 3. DownloadStation 各 version/method ===")
            for version in (1, 2, 3):
                for method in ("list", "tasks", "get"):
                    response, code, _ = call_with_error(
                        client, "SYNO.DownloadStation.Task", method, version, {"limit": 5, "offset": 0}
                    )
                    if response.get("success"):
                        data_keys = list(response.get("data", {}).keys())[:5]
                        print(f"  v={version} method={method}: SUCCESS!  data_keys={data_keys}")
                    else:
                        print(f"  v={version} method={method}: err={code}")

            print("\n=== 4. DSM 错误码参考 ===")
            print("  100 = Unknown error / 一般错误")
            print("  101 = Missing parameter / 缺少参数")
            print("  102 = Invalid parameter / 参数无效")
            print("  103 = Operation not supported / 操作不支持 (method 不存在)")
            print("  107 = Method not found / 方法未找到")
            print("  114 = Permission denied / 无权访问该 API 或应用未运行")
            print("  400 = No such account")
            print("  401 = Wrong password")
            print("  402 = Account disabled")
            print("  403 = Permission denied (need admin)")
            print("  407 = App not running / 应用未运行")
    except (SynoError, HttpClientError) as exc:
        print(f"错误: {exc}", file=sys.stderr)
        return 1
    print("\nDone.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
