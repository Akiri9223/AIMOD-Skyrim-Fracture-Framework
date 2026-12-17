#!/usr/bin/env python3
"""把 pyNifly 导出的碰撞物理参数修正成 Skyrim 能正常模拟的值。

核心问题（对比 NifSkope 生成的碰撞 NIF 得到）：
    pyNifly 导出 bhkRigidBody 时，把 mass properties 的 3 个对角值写进了
    惯性矩阵的"第一列"，得到
        (1,0,0) (1,0,0) (1,0,0)
    这是一个秩为 1 的退化惯性张量；NifSkope 生成的是单位矩阵
        (1,0,0) (0,1,0) (0,0,1)
    退化张量会让 Havok 的角速度解算失效 → 物体自己滑动、自己旋转、
    贴地穿模、悬空抖动。

    另外 pyNifly 的凸包半径默认是 0.01，而 Bethesda 的惯例是 0.05，
    半径太小会导致接触解算穿透、抖动。

用法:
    fix_nif_collision.py <in.nif> <out.nif>
        [--mass M] [--radius R] [--friction F] [--restitution E]
        [--rolling-friction V] [--contact-delay N]
"""
from __future__ import annotations

import argparse
import struct
import sys

ADDON = r"C:\Users\Chipachipy\AppData\Roaming\Blender Foundation\Blender\5.2\scripts\addons\io_scene_nifly"
sys.path.insert(0, ADDON)

# 3 行 × 4 列（hkMatrix3 在 NIF 里是 3 个 hkVector4）
IDENTITY = (1.0, 0.0, 0.0, 0.0,
            0.0, 1.0, 0.0, 0.0,
            0.0, 0.0, 1.0, 0.0)


def read_matrix(p) -> list[float]:
    return [float(p.inertiaMatrix[i]) for i in range(12)]


def is_identity(m: list[float], eps: float = 1e-3) -> bool:
    return all(abs(a - b) <= eps for a, b in zip(m, IDENTITY))


def patch_shape_radius_bytes(path: str, material: int, old_radius: float, new_radius: float) -> int:
    """bhkConvexVerticesShape 的开头是 material(u32) + radius(f32)。

    pyNifly 的 nifly.setBlock 对这类 block 是 NYI（未实现），改不了半径，
    所以直接按字节改写：material + 旧半径 的字节序列是唯一的锚点。
    """
    data = bytearray(open(path, "rb").read())
    needle = struct.pack("<I", material) + struct.pack("<f", old_radius)
    replacement = struct.pack("<f", new_radius)
    count = 0
    idx = data.find(needle)
    while idx >= 0:
        data[idx + 4:idx + 8] = replacement
        count += 1
        idx = data.find(needle, idx + 8)
    if count:
        open(path, "wb").write(data)
    return count


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("src")
    ap.add_argument("dst")
    ap.add_argument("--mass", type=float, default=None)
    ap.add_argument("--radius", type=float, default=0.05)
    ap.add_argument("--friction", type=float, default=None)
    ap.add_argument("--restitution", type=float, default=None)
    ap.add_argument("--rolling-friction", type=float, default=None)
    ap.add_argument("--contact-delay", type=int, default=None)
    args = ap.parse_args()

    from pyn import pynifly as pyn  # noqa: PLC0415

    nif = pyn.NifFile(args.src)
    fixed = 0
    radius_jobs: list[tuple[int, float]] = []

    for name, node in nif.nodes.items():
        col = node.collision_object
        if col is None or getattr(col, "body", None) is None:
            continue
        body = col.body
        p = body.properties

        before = read_matrix(p)
        if not is_identity(before):
            for i, v in enumerate(IDENTITY):
                p.inertiaMatrix[i] = v
            fixed += 1
            print(f"[修复] {name}: 惯性矩阵 {before} -> 单位矩阵")

        if args.mass is not None:
            print(f"[修复] {name}: mass {p.mass} -> {args.mass}")
            p.mass = args.mass
        if args.friction is not None:
            p.friction = args.friction
        if args.restitution is not None:
            p.restitution = args.restitution
        if args.rolling_friction is not None:
            p.rollingFrictionMult = args.rolling_friction
        if args.contact_delay is not None:
            p.processContactCallbackDelay = args.contact_delay

        for attr in ("linearVelocity", "angularVelocity", "center"):
            arr = getattr(p, attr, None)
            if arr is not None:
                for i in range(4):
                    arr[i] = 0.0

        body.write_properties()

        shape = getattr(body, "shape", None)
        if shape is not None and hasattr(shape.properties, "bhkRadius"):
            old_radius = float(shape.properties.bhkRadius)
            material = int(shape.properties.bhkMaterial)
            if abs(old_radius - args.radius) > 1e-4:
                radius_jobs.append((material, old_radius))
                print(f"[修复] {name}: 凸包半径 {old_radius} -> {args.radius}（保存后按字节改写）")

    nif.filepath = args.dst
    nif.save()

    if not __import__("os").path.exists(args.dst):
        print(f"[失败] 没有写出 {args.dst}（路径不可写？）")
        return 1

    for material, old_radius in radius_jobs:
        n = patch_shape_radius_bytes(args.dst, material, old_radius, args.radius)
        if n == 0:
            print("[警告] 没找到凸包半径的字节锚点，半径未修改")

    print(f"[完成] 已写入 {args.dst}（修复 {fixed} 个刚体）")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
