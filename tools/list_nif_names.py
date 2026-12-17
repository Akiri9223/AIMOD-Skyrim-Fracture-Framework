#!/usr/bin/env python3
"""列出 NIF 里所有节点的名字 / 父节点 / 类型（用于核对"导出后节点到底有没有名字"）。

NifSkope 有时会因为文件头里字符串表的小差异而显示空名字，但数据其实在文件里 ——
这个工具直接读 NIF，能区分"NIF 真没名字"还是"NifSkope 没显示出来"。

用法:
    python tools/list_nif_names.py <file.nif>
"""
from __future__ import annotations

import sys

ADDON = r"C:\Users\Chipachipy\AppData\Roaming\Blender Foundation\Blender\5.2\scripts\addons\io_scene_nifly"
sys.path.insert(0, ADDON)

from pyn import pynifly as pyn  # noqa: E402


def main(path: str) -> int:
    try:
        nif = pyn.NifFile(path)
    except Exception as exc:  # noqa: BLE001
        print("打不开 {}: {}".format(path, exc))
        return 1

    nodes = list(nif.nodes.items())
    empty = [name for name, _n in nodes if not (name or "").strip()]
    print("文件: {}".format(path))
    print("节点数: {}，空名字: {}".format(len(nodes), len(empty)))
    print("-" * 78)
    for name, node in nodes:
        parent = getattr(getattr(node, "parent", None), "name", None)
        print("{:<40} {:<16} parent={}".format(name or "<空>", type(node).__name__, parent or "<无>"))
    print("-" * 78)
    if empty:
        print("结论: NIF 里确实有 {} 个节点没有名字（导出前 Blender 对象名可能是空的）".format(len(empty)))
        return 2
    print("结论: 所有节点都有名字 —— NifSkope 显示为空是它自己的解析/显示问题，不是文件损坏")
    return 0


if __name__ == "__main__":
    if len(sys.argv) < 2:
        print("用法: python tools/list_nif_names.py <file.nif>")
        raise SystemExit(2)
    raise SystemExit(main(sys.argv[1]))
