"""把 data/<时间戳>/ 里的原始数据整理成能直接查看的文件。

处理两类文件：
  1. rgb_*.png   —— 旧版脚本留下的"假 PNG"（实际是 640x480 的 BGRA 原始像素），
                   这里转成真正的 PNG，输出到 view/ 子目录。
                   新版 collect_data.py 已经直接写 PNG，遇到真 PNG 会跳过。
  2. depth_*.npy —— float32 深度矩阵（单位：米），
                   归一化成灰度图 + 打印统计信息。

用法：
    .venv\\Scripts\\python.exe inspect_data.py
    .venv\\Scripts\\python.exe inspect_data.py data\\20261125_152534
"""

import os
import sys

import numpy as np
from PIL import Image

PNG_MAGIC = b"\x89PNG\r\n\x1a\n"
CLIP_MAX = 50.0  # 深度可视化的最大距离（米），超出按最远处理


def newest_data_dir(root="data"):
    dirs = [
        os.path.join(root, d)
        for d in os.listdir(root)
        if os.path.isdir(os.path.join(root, d))
    ]
    if not dirs:
        raise SystemExit("data/ 下没有可处理的目录")
    return max(dirs, key=os.path.getmtime)


def bgra_to_rgb(raw_bytes):
    """把一维 BGRA 字节流还原成 HxWx3 的 RGB 数组（按 4:3 推断尺寸）。"""
    n_px = raw_bytes.size // 4
    h = int(round((n_px * 3 / 4) ** 0.5))
    while h > 0 and n_px % h:
        h -= 1
    if h <= 0:
        raise ValueError(f"无法从 {raw_bytes.size} 字节推断图像尺寸")
    w = n_px // h
    rgba = raw_bytes.reshape(h, w, 4)
    return rgba[:, :, 2::-1]


def convert_rgb(path, out_dir, name):
    with open(path, "rb") as f:
        head = f.read(8)
    if head == PNG_MAGIC:
        return "already-png"
    raw = np.fromfile(path, dtype=np.uint8)
    rgb = bgra_to_rgb(raw)
    Image.fromarray(rgb, mode="RGB").save(os.path.join(out_dir, name), "PNG")
    return f"raw->{rgb.shape[1]}x{rgb.shape[0]}"


def convert_depth(path, out_dir, name):
    depth = np.load(path)
    valid = depth[depth > 0]
    if valid.size == 0:
        return "empty", None

    hi = float(np.percentile(valid[valid <= CLIP_MAX], 99)) if (valid <= CLIP_MAX).any() else CLIP_MAX
    hi = min(max(hi, 1.0), CLIP_MAX)
    viz = np.clip(depth / hi * 255.0, 0, 255).astype(np.uint8)
    viz[depth <= 0] = 0
    Image.fromarray(viz, mode="L").save(os.path.join(out_dir, name), "PNG")

    h, w = depth.shape
    center = float(depth[h // 2, w // 2])
    far_ratio = 1.0 - float((valid <= CLIP_MAX).sum()) / valid.size
    stats = (
        f"shape={h}x{w} min={valid.min():.2f}m max={valid.max():.2f}m "
        f"mean={valid.mean():.2f}m far={far_ratio:.0%} center={center:.2f}m"
    )
    return stats, center


def main():
    src = sys.argv[1] if len(sys.argv) > 1 else newest_data_dir()
    out_dir = os.path.join(src, "view")
    os.makedirs(out_dir, exist_ok=True)

    print(f"source : {os.path.abspath(src)}")
    print(f"output : {os.path.abspath(out_dir)}")
    print("-" * 60)

    rgb_n = depth_n = 0
    centers = []

    for name in sorted(os.listdir(src)):
        path = os.path.join(src, name)
        if not os.path.isfile(path):
            continue
        if name.startswith("rgb_") and name.endswith(".png"):
            result = convert_rgb(path, out_dir, name)
            print(f"[rgb]   {name:18s} {result}")
            rgb_n += 1
        elif name.startswith("depth_") and name.endswith(".npy"):
            stats, center = convert_depth(path, out_dir, name.replace(".npy", ".png"))
            print(f"[depth] {name:18s} {stats}")
            if center is not None:
                centers.append(center)
            depth_n += 1

    print("-" * 60)
    print(f"converted: {rgb_n} rgb, {depth_n} depth")
    if centers:
        print(
            f"front distance: min={min(centers):.2f}m "
            f"max={max(centers):.2f}m avg={sum(centers) / len(centers):.2f}m"
        )


if __name__ == "__main__":
    main()
