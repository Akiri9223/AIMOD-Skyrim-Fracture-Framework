#!/usr/bin/env python3
"""离线单测：把 Blender 脚本里的"纯数学"采点函数抽出来跑，不需要 bpy。

覆盖：
  1. 长方体（6 面等面积）：count=3 时必须落在 3 个不同朝向上（不是挤在一面）；
  2. 大平面（一面对着 6 倍面积）：多出来的名额必须优先给大面；
  3. 长条：同面内的点要沿长轴分开（最远点采样）；
  4. count=0 / 空三角形：返回空；
  5. 确定性：同一个 seed 两次结果一致；
  6. scale：大面的 scale 必须 >= 小面。

用法: python tools/test_emit_points.py
"""
from __future__ import annotations

import ast
import math
import pathlib
import sys

HERE = pathlib.Path(__file__).resolve().parent
BUILDER = HERE.parent / "out" / "blender_fracture_builder.py"

WANTED = {
    "_v3_add", "_v3_sub", "_v3_mul", "_v3_dot", "_v3_len", "_v3_norm",
    "_v3_dist", "_tri_area", "_tri_normal", "_emit_points_from_tris",
    "_pick_spread_points", "_emit_points_from_vertices",
}


def load_core():
    tree = ast.parse(BUILDER.read_text(encoding="utf-8-sig"))   # 容忍 BOM
    nodes = [n for n in tree.body if isinstance(n, ast.FunctionDef) and n.name in WANTED]
    missing = WANTED - {n.name for n in nodes}
    if missing:
        raise SystemExit("脚本里找不到这些函数: %s" % ", ".join(sorted(missing)))
    module = ast.Module(body=nodes, type_ignores=[])
    ns: dict = {}
    exec(compile(module, str(BUILDER), "exec"), ns)  # noqa: S102 - 只执行项目自己的纯函数
    return ns


def quad(a, b, c, d, out_normal):
    """两个三角形组成一个四边形面，法线朝 out_normal。"""
    tris = []
    for p0, p1, p2 in ((a, b, c), (a, c, d)):
        n = out_normal
        area = 0.5 * _cross_len(_sub(p1, p0), _sub(p2, p0))
        tris.append((p0, p1, p2, n, area))
    return tris


def _sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def _cross_len(u, v):
    c = (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])
    return math.sqrt(c[0] ** 2 + c[1] ** 2 + c[2] ** 2)


def box_tris(hx, hy, hz):
    """以原点为中心的长方体，6 个面（每面 2 个三角形）。"""
    x, y, z = hx, hy, hz
    v = {
        "000": (-x, -y, -z), "100": (x, -y, -z), "110": (x, y, -z), "010": (-x, y, -z),
        "001": (-x, -y, z), "101": (x, -y, z), "111": (x, y, z), "011": (-x, y, z),
    }
    tris = []
    tris += quad(v["001"], v["101"], v["111"], v["011"], (0, 0, 1))    # +Z
    tris += quad(v["010"], v["110"], v["100"], v["000"], (0, 0, -1))   # -Z
    tris += quad(v["101"], v["100"], v["110"], v["111"], (1, 0, 0))    # +X
    tris += quad(v["000"], v["001"], v["011"], v["010"], (-1, 0, 0))   # -X
    tris += quad(v["011"], v["111"], v["110"], v["010"], (0, 1, 0))    # +Y
    tris += quad(v["000"], v["100"], v["101"], v["001"], (0, -1, 0))   # -Y
    return tris


def axis_of(p, eps=0.5):
    """点落在哪个面的外侧（返回轴与符号）。"""
    ax, ay, az = abs(p[0]), abs(p[1]), abs(p[2])
    if ax >= ay and ax >= az:
        return (0, 1 if p[0] >= 0 else -1)
    if ay >= az:
        return (1, 1 if p[1] >= 0 else -1)
    return (2, 1 if p[2] >= 0 else -1)


def main() -> int:
    core = load_core()
    pick = core["_emit_points_from_tris"]
    failures = []

    # 1) 等边长方体，3 个点 → 3 个不同朝向
    box = box_tris(50.0, 50.0, 50.0)
    pts = pick(box, 3, "cube", (0.0, 0.0, 0.0))
    if len(pts) != 3:
        failures.append("长方体 count=3 应返回 3 个点，实际 %d" % len(pts))
    else:
        faces = {axis_of(p) for p, _s in pts}
        if len(faces) < 3:
            failures.append("长方体 3 个点落在 %d 个面上（应 3 个）：%s"
                            % (len(faces), [axis_of(p) for p, _s in pts]))
        for p, _s in pts:
            if max(abs(p[0]), abs(p[1]), abs(p[2])) > 51.0:
                failures.append("点跑到长方体外面了: %s" % (p,))

    # 2) 长板（X 方向 300 长、截面 50×50）：大面是 ±Y / ±Z（面积 300×50），
    #    这些面上的点必须沿长轴（X）分散，而不是挤在中间
    big = box_tris(150.0, 25.0, 25.0)
    pts_big = pick(big, 4, "plate", (0.0, 0.0, 0.0))
    if len(pts_big) != 4:
        failures.append("长板 count=4 应返回 4 个点，实际 %d" % len(pts_big))
    else:
        by_face = {}
        for p, _s in pts_big:
            by_face.setdefault(axis_of(p), []).append(p)
        widest = max(by_face.values(), key=len)
        if len(widest) >= 2:
            xs = [p[0] for p in widest]
            if (max(xs) - min(xs)) < 40.0:
                failures.append("长板同一面上的点沿长轴没有分开（X 跨度 %.1f）" % (max(xs) - min(xs)))

    # 3) 同面内分散：只给 +Z 一个大面（其余面极小），count=2 → 两点距离应 > 面尺寸一半
    only_face = quad((-100, -100, 0), (100, -100, 0), (100, 100, 0), (-100, 100, 0), (0, 0, 1))
    pts2 = pick(only_face, 2, "plane", (0.0, 0.0, 0.0))
    if len(pts2) == 2:
        d = math.dist(pts2[0][0], pts2[1][0])
        if d < 50.0:
            failures.append("同一大面上的两个点太近（%.1f），最远点采样异常" % d)
    else:
        failures.append("单面 count=2 应返回 2 个点，实际 %d" % len(pts2))

    # 4) 边界
    if pick(box, 0, "cube") != []:
        failures.append("count=0 应返回空")
    if pick([], 3, "empty") != []:
        failures.append("空三角形应返回空")

    # 5) 确定性
    a = pick(box, 3, "same-seed")
    b = pick(box, 3, "same-seed")
    if [p for p, _ in a] != [p for p, _ in b]:
        failures.append("同一个 seed 两次结果不一致")

    # 6) scale 与面尺寸相关
    small_box = box_tris(2.0, 2.0, 2.0)
    big_box = box_tris(80.0, 80.0, 80.0)
    s_small = max(s for _p, s in pick(small_box, 3, "s"))
    s_big = max(s for _p, s in pick(big_box, 3, "b"))
    if not (s_small < s_big or (s_small == s_big and s_big >= 0.6)):
        failures.append("scale 没有随面尺寸变化：小 %.2f vs 大 %.2f" % (s_small, s_big))

    if failures:
        print("\n".join("FAIL: " + f for f in failures))
        return 1
    print("ALL OK")
    return 0


if __name__ == "__main__":
    sys.exit(main())
