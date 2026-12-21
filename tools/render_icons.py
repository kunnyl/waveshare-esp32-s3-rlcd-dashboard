#!/usr/bin/env python3
"""将 SVG 图标渲染为 1-bit 黑白 PNG。

功能：
    - 调用 resvg 把 SVG 栅格化到目标尺寸的指定倍数；
    - 使用 Pillow 合成白底、Lanczos 缩放并按阈值二值化；
    - 支持通过 --job 或 JSON 规格文件传入待转换文件、目标尺寸和输出名，
      脚本本身不绑定具体项目目录或文件名。

用法：
    python tools/render_icons.py \
        --svg-dir reference/assets/icons/synology/svg \
        --out-dir debug/icons/synology/png \
        --job 01-nas-server.svg=24:nas_server_24 \
        --job 02-nas-brand-synology.svg=24:nas_brand_24

    # 从 JSON 规格文件读取任务（可与 --job 同时使用）
    python tools/render_icons.py --svg-dir ... --out-dir ... --spec debug/icons-plan.json

    JSON 规格示例：
    [
      {"svg": "01-nas-server.svg", "size": 24, "name": "nas_server_24"},
      {"svg": "02-nas-brand-synology.svg", "size": 24}
    ]

参数：
    --svg-dir      SVG 源文件目录（必填）
    --out-dir      PNG 输出目录（必填）
    --job          单个任务，格式 文件名=目标尺寸[:输出名]；输出名省略时使用文件名去扩展名
    --spec         JSON 任务列表文件
    --resvg        resvg 可执行文件路径（默认从 PATH 查找）
    --scale        先放大渲染的倍数（默认 8）
    --threshold    二值化阈值 0-255，像素小于阈值记为黑色（默认 128）
    --keep-large   保留放大后的中间 PNG

依赖：
    - resvg（macOS 可执行 brew install resvg）
    - Pillow（python3 -m pip install pillow）
"""

from __future__ import annotations

import argparse
import json
import os
import shutil
import subprocess
import sys
from pathlib import Path


def parse_job(text: str) -> dict:
    """解析 文件名=目标尺寸[:输出名] 格式的任务。"""
    if "=" not in text:
        raise ValueError(f"任务格式应为 文件名=目标尺寸[:输出名]: {text}")
    svg_name, rest = text.split("=", 1)
    if ":" in rest:
        size_text, out_name = rest.split(":", 1)
    else:
        size_text, out_name = rest, Path(svg_name).stem
    if not svg_name or not out_name:
        raise ValueError(f"任务缺少文件名或输出名: {text}")
    try:
        size = int(size_text)
    except ValueError as exc:
        raise ValueError(f"目标尺寸不是整数: {text}") from exc
    if size <= 0:
        raise ValueError(f"目标尺寸必须大于 0: {text}")
    return {"svg": svg_name, "size": size, "name": out_name}


def load_jobs(args, parser) -> list:
    jobs = []
    if args.spec:
        spec_path = Path(args.spec)
        if not spec_path.is_file():
            parser.error(f"规格文件不存在: {spec_path}")
        try:
            raw_jobs = json.loads(spec_path.read_text(encoding="utf-8"))
        except json.JSONDecodeError as exc:
            parser.error(f"规格文件不是有效 JSON: {spec_path} ({exc})")
        if not isinstance(raw_jobs, list):
            parser.error("规格文件顶层必须是数组")
        for index, item in enumerate(raw_jobs):
            if not isinstance(item, dict) or "svg" not in item or "size" not in item:
                parser.error(f"规格文件第 {index + 1} 项必须包含 svg 和 size 字段")
            try:
                size = int(item["size"])
            except (TypeError, ValueError):
                parser.error(f"规格文件第 {index + 1} 项 size 不是整数")
            jobs.append(
                {
                    "svg": str(item["svg"]),
                    "size": size,
                    "name": str(item.get("name") or Path(str(item["svg"])).stem),
                }
            )
    for job_text in args.job or []:
        try:
            jobs.append(parse_job(job_text))
        except ValueError as exc:
            parser.error(str(exc))
    for job in jobs:
        if job["size"] <= 0:
            parser.error(f"目标尺寸必须大于 0: {job}")
    if not jobs:
        parser.error("没有渲染任务，请使用 --job 或 --spec 指定至少一个图标")
    return jobs


def _pixels(image):
    getter = getattr(image, "get_flattened_data", None)
    if getter is not None:
        return list(getter())
    return list(image.getdata())


def main() -> int:
    parser = argparse.ArgumentParser(description="将 SVG 图标渲染为 1-bit 黑白 PNG")
    parser.add_argument("--svg-dir", type=Path, required=True, help="SVG 源文件目录")
    parser.add_argument("--out-dir", type=Path, required=True, help="PNG 输出目录")
    parser.add_argument("--job", action="append", help="任务: 文件名=目标尺寸[:输出名]，可重复使用")
    parser.add_argument("--spec", help="JSON 任务列表文件")
    parser.add_argument("--resvg", help="resvg 可执行文件路径（默认从 PATH 查找）")
    parser.add_argument("--scale", type=int, default=8, help="先放大渲染的倍数（默认 8）")
    parser.add_argument(
        "--threshold",
        type=int,
        default=128,
        help="二值化阈值 0-255，像素小于阈值记为黑色（默认 128）",
    )
    parser.add_argument("--keep-large", action="store_true", help="保留放大后的中间 PNG")
    args = parser.parse_args()

    if args.scale < 1:
        parser.error("--scale 必须大于等于 1")
    if not 0 <= args.threshold <= 255:
        parser.error("--threshold 必须在 0-255 之间")

    try:
        from PIL import Image
    except ImportError:
        parser.error("缺少 Pillow，请先安装: python3 -m pip install pillow")

    resvg_arg = args.resvg or "resvg"
    resvg_path = shutil.which(resvg_arg)
    if not resvg_path and os.path.isfile(resvg_arg):
        resvg_path = resvg_arg
    if not resvg_path:
        parser.error("未找到 resvg，请先安装（如 brew install resvg）或通过 --resvg 指定路径")
    if not args.svg_dir.is_dir():
        parser.error(f"SVG 目录不存在: {args.svg_dir}")

    jobs = load_jobs(args, parser)
    args.out_dir.mkdir(parents=True, exist_ok=True)
    resample = getattr(Image, "Resampling", Image).LANCZOS

    for job in jobs:
        svg_path = args.svg_dir / job["svg"]
        if not svg_path.is_file():
            print(f"错误: SVG 文件不存在: {svg_path}", file=sys.stderr)
            return 1
        target_size = job["size"]
        big_size = target_size * args.scale
        big_path = args.out_dir / f"{job['name']}_big.png"
        final_path = args.out_dir / f"{job['name']}.png"

        subprocess.run(
            [
                resvg_path,
                "-w",
                str(big_size),
                "-h",
                str(big_size),
                str(svg_path),
                str(big_path),
            ],
            check=True,
        )

        image = Image.open(big_path).convert("RGBA")
        background = Image.new("RGBA", image.size, (255, 255, 255, 255))
        background.paste(image, mask=image.split()[3])
        image = background.convert("L")
        image = image.resize((target_size, target_size), resample)
        image = image.point(lambda value: 0 if value < args.threshold else 255, "1")
        image.save(final_path)

        values = _pixels(image)
        black_pct = values.count(0) / (target_size * target_size) * 100
        print(
            f"{final_path}  {target_size}x{target_size}  "
            f"black={black_pct:.1f}%  vals={sorted(set(values))}"
        )
        if not args.keep_large:
            big_path.unlink(missing_ok=True)

    print(f"完成: 共输出 {len(jobs)} 个 PNG 到 {args.out_dir}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
