#!/usr/bin/env python3
"""检查群晖 DSM 的 Docker/Container 相关 API 与套件状态。

功能：
    - 测试 SYNO.Docker.Container 的 list/info/get 方法是否可用；
    - 查找 Container Manager / Docker 套件信息；
    - 查询 SYNO.API.Info 中所有 Docker/Container 接口路径和版本；
    - 调用 DownloadStation 接口作为已授权应用的对比。

用法：
    export SYNO_BASE_URL="http://192.168.1.10:5000"
    export SYNO_ACCOUNT="your_account"
    export SYNO_PASSWORD="your_password"
    python tools/check_docker_api.py

    # 也可以使用命令行参数
    python tools/check_docker_api.py --base-url http://192.168.1.10:5000 \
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


def main() -> int:
    parser = argparse.ArgumentParser(description="检查群晖 Docker/Container 相关 API 与套件状态")
    add_syno_args(parser)
    add_http_args(parser)
    args = parser.parse_args()

    client = create_syno_client(parser, args)
    try:
        client.login(version=7, fmt="cookie")
        with client:
            print("=== 1. Docker.Container 各种 method ===")
            for method in ("list", "info", "get"):
                response = client.call("SYNO.Docker.Container", method, 1)
                error_code = response.get("error", {}).get("code", "?")
                print(f"  Docker.Container.{method}: error_code={error_code}  success={response.get('success')}")

            print("\n=== 2. SYNO.Core.Package list (看 Container Manager) ===")
            response = client.call("SYNO.Core.Package", "list", 2)
            packages = response.get("data", {}).get("packages", [])
            for package in packages:
                name = package.get("name", "")
                display_name = package.get("display_name", "")
                shortname = package.get("shortname", "")
                status = package.get("status", "")
                keyword_text = f"{name}{display_name}{shortname}".lower()
                if any(word in keyword_text for word in ("docker", "container", "manager")):
                    print(
                        f"  name={name}  display_name={display_name}  "
                        f"shortname={shortname}  status={status}"
                    )

            print("\n=== 3. query.cgi 所有 Docker/Container API ===")
            apis = client.query_apis(use_sid=True)
            for name in sorted(apis):
                if "Docker" in name or "Container" in name:
                    meta = apis[name]
                    print(
                        f"  {name}: path={meta.get('path')}  "
                        f"v{meta.get('minVersion')}-{meta.get('maxVersion')}"
                    )

            print("\n=== 4. DownloadStation (已授权应用，对比) ===")
            response = client.call(
                "SYNO.DownloadStation.Task", "list", 3, {"limit": 5, "offset": 0}
            )
            error_code = response.get("error", {}).get("code", "?")
            print(f"  DownloadStation.Task.list: error_code={error_code}  success={response.get('success')}")
            if response.get("success"):
                tasks = response.get("data", {}).get("tasks", [])
                print(f"  tasks count: {len(tasks)}")
    except (SynoError, HttpClientError) as exc:
        print(f"错误: {exc}", file=sys.stderr)
        return 1
    finally:
        client.logout()
    print("\nDone.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
