#!/usr/bin/env python3
"""给碎块 JSON 写入"初始弹射"参数（每块碎块从静态变动态时受到的力）。

用法：
    python set_launch_values.py <json> --default 350
    python set_launch_values.py <json> --base 380 --by-size --up 0.25 --spread 8 --spin 40
    python set_launch_values.py <json> --show

* --default N : 写 site 级 "launch_default"（没单独写 launch 的碎块用这个力度）
* --base N    : 给每块碎块写显式的 "launch": { ... }（会覆盖 site 默认值）
* --by-size   : 配合 --base，按碎块体积的立方根缩放力度（大块飞得慢，小块飞得快）
* --show      : 只打印当前 JSON 里已有的弹射设置

力度单位是"游戏单位/秒"（70 单位 ≈ 1 米/秒）。方向不写在 JSON 里：
它由游戏里这一击的挥动/命中方向决定，JSON 只决定"多大力度、往上抬多少、
锥形散开多少、自旋多少"。
"""
from __future__ import annotations

import argparse
import json
import statistics
import sys


def fragment_volume(frag: dict) -> float:
    bx, by, bz = frag.get("bounds") or (0.0, 0.0, 0.0)
    return max(float(bx) * float(by) * float(bz), 1.0)


def main() -> int:
    parser = argparse.ArgumentParser(description="Write per-fragment launch (impulse) values into a fracture JSON.")
    parser.add_argument("path")
    parser.add_argument("--default", type=float, default=None, help="site-level launch_default")
    parser.add_argument("--base", type=float, default=None, help="per-fragment launch speed")
    parser.add_argument("--up", type=float, default=0.25, help="extra upward ratio (0..1)")
    parser.add_argument("--spread", type=float, default=8.0, help="random cone in degrees")
    parser.add_argument("--spin", type=float, default=40.0, help="random spin in deg/s")
    parser.add_argument("--by-size", action="store_true", help="scale per-fragment speed by size")
    parser.add_argument("--show", action="store_true", help="only print the current settings")
    args = parser.parse_args()

    with open(args.path, encoding="utf-8") as fh:
        data = json.load(fh)

    sites = data.get("sites") or []
    if not sites:
        print("no sites in", args.path)
        return 2

    if args.show:
        for site in sites:
            frags = site.get("fragments") or []
            explicit = [f for f in frags if "launch" in f]
            print(f"site {site.get('site')}: launch_default={site.get('launch_default')} "
                  f"fragments={len(frags)} explicit_launch={len(explicit)}")
            for frag in explicit[:5]:
                print("   ", frag["id"], frag["launch"])
            if len(explicit) > 5:
                print(f"    ... {len(explicit) - 5} more")
        return 0

    for site in sites:
        frags = site.get("fragments") or []
        if args.default is not None:
            site["launch_default"] = round(float(args.default), 3)

        if args.base is None:
            continue

        volumes = [fragment_volume(f) for f in frags]
        median = statistics.median(volumes) if volumes else 1.0
        for frag, volume in zip(frags, volumes):
            scale = 1.0
            if args.by_size:
                # 大块 → 慢，小块 → 快；限制在 0.55x ~ 1.6x
                scale = (median / volume) ** (1.0 / 3.0)
                scale = min(max(scale, 0.55), 1.6)
            speed = round(float(args.base) * scale, 1)
            frag["launch"] = {
                "speed": speed,
                "up": round(float(args.up), 3),
                "spread": round(float(args.spread), 3),
                "spin": round(float(args.spin), 3),
            }

    with open(args.path, "w", encoding="utf-8") as fh:
        json.dump(data, fh, ensure_ascii=False, indent=2)
        fh.write("\n")

    total = sum(len(s.get("fragments") or []) for s in sites)
    speeds = [f["launch"]["speed"] for s in sites for f in s.get("fragments") or [] if "launch" in f]
    print(f"written {args.path}")
    for site in sites:
        print(f"  site {site.get('site')}: launch_default={site.get('launch_default')}, "
              f"{len(site.get('fragments') or [])} fragments")
    if speeds:
        print(f"  显式力度: {len(speeds)} 块, 范围 {min(speeds)} .. {max(speeds)} 单位/秒")
    print(f"  合计 {total} 块碎块")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
