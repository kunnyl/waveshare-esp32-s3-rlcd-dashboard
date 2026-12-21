#!/usr/bin/env python3
"""检查 PNG 图标像素模式并打印字符网格预览。

功能：
    - 读取一个或多个 PNG 文件，输出图像模式、尺寸和像素值集合；
    - 以 # 表示黑色、. 表示浅色，按像素打印字符网格，便于核对 1-bit 图标。

用法：
    python tools/check_png.py debug/icons/synology/png/cpu_16.png
    python tools/check_png.py debug/icons/synology/png/*.png

参数：
    位置参数 IMAGES  一个或多个 PNG 文件路径

依赖：
    - Pillow（python3 -m pip install pillow）
"""

from __future__ import annotations

import argparse
import sys
from pathlib import Path


def _pixels(image):
    getter = getattr(image, "get_flattened_data", None)
    if getter is not None:
        return list(getter())
    return list(image.getdata())


def main() -> int:
    parser = argparse.ArgumentParser(description="检查 PNG 图标像素模式并打印字符网格")
    parser.add_argument("images", nargs="+", help="一个或多个 PNG 文件路径")
    args = parser.parse_args()

    try:
        from PIL import Image
    except ImportError:
        parser.error("缺少 Pillow，请先安装: python3 -m pip install pillow")

    for image_path in args.images:
        path = Path(image_path)
        if not path.is_file():
            print(f"错误: 文件不存在: {path}", file=sys.stderr)
            return 1
        image = Image.open(path)
        width, height = image.size
        print(f"=== {path.name}: mode={image.mode}, size={image.size} ===")
        values = sorted(set(_pixels(image)))
        print("Pixel values (mode 1: 0=black, 255=white):")
        print(f"  unique values: {values}")
        gray = image.convert("L")
        gray_pixels = _pixels(gray)
        for y in range(height):
            row = "".join(
                "#" if gray_pixels[y * width + x] < 128 else "." for x in range(width)
            )
            print(f"  {y:2d}: {row}")
        print()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
