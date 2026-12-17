#!/usr/bin/env python3
"""Dump a Skyrim NIF's scene graph plus its collision setup via pyNifly.

pyNifly ships a ctypes wrapper (pyn/) and NiflyDLL.dll, so this works from
plain CPython - Blender is not needed.  Usage: nifly_dump.py <file.nif>
"""
from __future__ import annotations

import os
import sys

ADDON = r"C:\Users\Chipachipy\AppData\Roaming\Blender Foundation\Blender\5.2\scripts\addons\io_scene_nifly"
sys.path.insert(0, ADDON)


def bt(obj) -> str:
    return "/".join(getattr(obj, "block_types", []) or ["?"])


def main() -> int:
    if len(sys.argv) < 2:
        print("usage: nifly_dump.py <file.nif>")
        return 2
    from pyn import pynifly as pyn  # noqa: PLC0415

    nif = pyn.NifFile(sys.argv[1])
    print(f"file: {sys.argv[1]}")
    print(f"game: {nif.game}")

    def describe_collision(node) -> str:
        try:
            col = node.collision_object
        except Exception as exc:  # noqa: BLE001
            return f"<collision error: {exc}>"
        if not col:
            return "-"
        text = bt(col)
        body = getattr(col, "body", None)
        if body is not None:
            text += f" body={bt(body)}"
            shape = getattr(body, "shape", None)
            if shape is not None:
                text += f" shape={bt(shape)}"
            try:
                text += f" motion={body.motion_system}"
            except Exception:  # noqa: BLE001
                pass
        return text

    def walk(node, depth=0) -> None:
        flags = getattr(node, "flags", 0)
        extra = ""
        log = getattr(node, "extra_data", None)
        print(f"{'  ' * depth}- {node.name or '<unnamed>'}  [{bt(node)}] "
              f"flags={flags:#06x} shape={getattr(node, 'shape', None) is not None} "
              f"collision={describe_collision(node)}")
        if hasattr(node, "shape") and node.shape is not None:
            log = node.shape
        for child in node.children:
            walk(child, depth + 1)

    print("\nscene graph:")
    walk(nif.rootNode)

    print("\nall nodes:")
    for name, node in nif.nodes.items():
        print(f"  {name!r:<28} {node.block_type:<24} shape={getattr(node, 'shape', None) is not None}")

    shapes = nif.shapes
    print(f"\nshapes: {len(shapes)}")
    for s in shapes:
        print(f"  {getattr(s, 'name', '?')!r:<28} {bt(s)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())


