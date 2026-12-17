#!/usr/bin/env python3
"""Summarise the physics probe lines from SkyrimNativeLab.log.

usage: python log_physics.py [log path]

The plugin writes, for every released piece:
    [释放前] 'Cube_f_01': motion=... quality=... inWorld=... body=(..) nodeDelta=.. vel=(..)
    [释放后] ...
    [复核 0.7s] ... / [复核 2.5s] ...
and one [物理汇总 ...] line per site when it enters the fractured state.
This script turns that into a per-piece table plus a short verdict.
"""
from __future__ import annotations

import re
import sys

DEFAULT_LOG = r"B:\My documents\My Games\Skyrim.INI\SKSE\SkyrimNativeLab.log"

LINE = re.compile(
    r"\[(?P<tag>释放前|释放后|复核 0\.7s|复核 2\.5s|二次修复后)\]\s+'(?P<name>[^']+)':\s+"
    r"motion=(?P<motion>[^(]+)\((?P<motion_id>-?\d+)\)\s+"
    r"quality=(?P<quality>[^)]*)\((?P<quality_id>-?\d+)\)\s+"
    r"layer=(?P<layer>-?\d+)/(?P<group>-?\d+)\s+"
    r"inWorld=(?P<inworld>\S+)\s+colFlags=(?P<colflags>\S+)\s+"
    r"body=\((?P<bx>[-\d.]+),(?P<by>[-\d.]+),(?P<bz>[-\d.]+)\)\s+"
    r"nodeDelta=(?P<delta>-?[\d.]+)\s+"
    r"vel=\((?P<vx>[-\d.]+),(?P<vy>[-\d.]+),(?P<vz>[-\d.]+)\)"
)
SUMMARY = re.compile(r"\[物理汇总 (?P<tag>[^\]]+)\] '(?P<site>[^']+)': (?P<text>.+)$")
WARN = re.compile(r"\[warning\].*(碎块|有 \d+/\d+ 块碎块|重注册|网格节点没跟上)")
LAUNCH = re.compile(
    r"弹射 '(?P<name>[^']+)': 方向来源=(?P<source>\S+) "
    r"速度=\((?P<vx>-?[\d.]+),(?P<vy>-?[\d.]+),(?P<vz>-?[\d.]+)\)"
)
LAUNCH_SUM = re.compile(
    r"弹射 (?P<count>\d+) 块：方向来源=(?P<source>[^，]+)，"
    r"方向=\((?P<x>-?[\d.]+),(?P<y>-?[\d.]+),(?P<z>-?[\d.]+)\)"
)


def main() -> int:
    path = sys.argv[1] if len(sys.argv) > 1 else DEFAULT_LOG
    with open(path, encoding="utf-8", errors="replace") as fh:
        lines = fh.readlines()

    rows: list[dict] = []
    summaries: list[str] = []
    warnings: list[str] = []
    launches: list[dict] = []
    launch_sums: list[str] = []
    for raw in lines:
        line = raw.rstrip("\n")
        m = LINE.search(line)
        if m:
            rows.append(m.groupdict())
            continue
        m = SUMMARY.search(line)
        if m:
            summaries.append(f"[{m['tag']}] {m['site']}: {m['text']}")
            continue
        m = LAUNCH.search(line)
        if m:
            launches.append(m.groupdict())
            continue
        m = LAUNCH_SUM.search(line)
        if m:
            launch_sums.append(
                f"{m['count']} 块，来源={m['source']}，方向=({m['x']},{m['y']},{m['z']})")
            continue
        if WARN.search(line):
            warnings.append(line.strip())

    print("=" * 100)
    print(f"log: {path}")
    print(f"物理探针行: {len(rows)}  汇总行: {len(summaries)}  弹射行: {len(launches)}  相关警告: {len(warnings)}")
    print("-" * 100)

    for s in summaries:
        print("汇总:", s)

    if launch_sums:
        print("-" * 100)
        print("弹射（每次命中一条）:")
        for s in launch_sums:
            print("  ", s)
    if launches:
        speeds = []
        for item in launches:
            vx, vy, vz = float(item["vx"]), float(item["vy"]), float(item["vz"])
            # 速度是 Havok 单位/秒，×70 换成游戏单位/秒
            speeds.append((vx * vx + vy * vy + vz * vz) ** 0.5 * 70.0)
        print(f"  逐块弹射: {len(launches)} 行，速度范围 {min(speeds):.0f} .. {max(speeds):.0f} 游戏单位/秒")

    # 每块碎块的最后一条状态
    last: dict[str, dict] = {}
    order: list[str] = []
    for row in rows:
        if row["name"] not in last:
            order.append(row["name"])
        last[row["name"]] = row

    print("-" * 100)
    header = f"{'piece':<16}{'quality(前)':<14}{'quality(后)':<14}{'inWorld':<8}{'nodeDelta':>10}{'vy':>9}  最后阶段"
    print(header)
    bad_quality = 0
    bad_world = 0
    bad_sync = 0
    for name in order:
        row = last[name]
        q_before = next((r["quality"] for r in rows if r["name"] == name and r["tag"] == "释放前"), "?")
        q_after = next((r["quality"] for r in rows if r["name"] == name and r["tag"] == "释放后"), "?")
        delta = float(row["delta"])
        if row["quality_id"] in ("0", "1"):
            bad_quality += 1
        if row["inworld"] != "是":
            bad_world += 1
        if delta > 8.0:
            bad_sync += 1
        print(f"{name:<16}{q_before:<14}{q_after:<14}{row['inworld']:<8}{delta:>10.1f}{float(row['vy']):>9.2f}  {row['tag']}")

    print("-" * 100)
    print(f"最后状态仍是静态档 quality 的块: {bad_quality}/{len(order)}")
    print(f"最后状态不在 Havok 世界里的块: {bad_world}/{len(order)}")
    print(f"网格节点与刚体偏差 > 8 单位的块: {bad_sync}/{len(order)}")

    if warnings:
        print("-" * 100)
        print("相关警告（去掉重复）:")
        seen: set[str] = set()
        for w in warnings:
            key = re.sub(r"'[^']*'", "'...'", w)
            key = re.sub(r"\d+\.\d+", "N", key)
            if key in seen:
                continue
            seen.add(key)
            print(" ", w)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
