#!/usr/bin/env python3
"""Dump each fragment's convex-hull extent (collision, Havok units) next to its
node translation, so we can tell how far a piece's hull reaches below its own
origin (the number the ground probe/lift logic ignores).

usage: piece_hull_dump.py <file.nif>
"""
from __future__ import annotations

import sys

ADDON = r"C:\Users\Chipachipy\AppData\Roaming\Blender Foundation\Blender\5.2\scripts\addons\io_scene_nifly"
sys.path.insert(0, ADDON)

from pyn import pynifly as pyn  # noqa: E402

SCALE = 70.0  # game units per Havok unit (bhkWorld::GetWorldScaleInverse())


def main(path: str) -> None:
    nif = pyn.NifFile(path)
    print(f"{'node':<20} {'verts':>5}  {'hull AABB half-size (game units)':<34} {'node T (game units)':<32}")
    print("-" * 100)
    for name, node in sorted(nif.nodes.items()):
        col = node.collision_object
        body = getattr(col, "body", None) if col is not None else None
        shape = getattr(body, "shape", None) if body is not None else None
        if shape is None or type(shape).__name__ != "bhkConvexVerticesShape":
            continue
        verts = shape.vertices
        if not verts:
            continue
        xs = [v[0] * SCALE for v in verts]
        ys = [v[1] * SCALE for v in verts]
        zs = [v[2] * SCALE for v in verts]
        cx = (min(xs) + max(xs)) / 2.0
        cy = (min(ys) + max(ys)) / 2.0
        cz = (min(zs) + max(zs)) / 2.0
        hx = (max(xs) - min(xs)) / 2.0
        hy = (max(ys) - min(ys)) / 2.0
        hz = (max(zs) - min(zs)) / 2.0
        t = node.transform.translation
        print(f"{name:<20} {len(verts):>5}  "
              f"half=({hx:7.1f},{hy:7.1f},{hz:7.1f}) ctr=({cx:7.1f},{cy:7.1f},{cz:7.1f})  "
              f"nodeT=({t[0]:8.1f},{t[1]:8.1f},{t[2]:8.1f})")


if __name__ == "__main__":
    if len(sys.argv) < 2:
        print(__doc__)
        raise SystemExit(2)
    main(sys.argv[1])
