#!/usr/bin/env python3
"""Dump per-node rigid-body / collision data from a NIF using PyNifly's pyn layer.

Works with plain Python (no Blender): pyn/niflydll.py loads NiflyDLL.dll via ctypes.

usage: python dump_bodies.py <file.nif> [<file.nif> ...]

Reports, for every node that owns a collision object:
  node name, parent, collision object type + flags, body type, motionSystem,
  qualityType, mass, friction, restitution, deactivator/solver, collision filter
  (layer/group/flags for both the primary and the copy), shape type + key params.

The point is to diff a "working" NIF against a broken one field by field.
"""
from __future__ import annotations

import os
import sys

ADDON = os.environ.get(
    "PYNIFLY_ADDON",
    r"C:\Users\Chipachipy\AppData\Roaming\Blender Foundation\Blender\5.2\scripts\addons\io_scene_nifly",
)
sys.path.insert(0, ADDON)

MOTION = {
    0: "INVALID", 1: "DYNAMIC", 2: "SPHERE_INERTIA", 3: "BOX_INERTIA",
    4: "KEYFRAMED", 5: "FIXED", 6: "THIN_BOX_INERTIA", 7: "CHARACTER",
}
QUALITY = {
    0: "INVALID", 1: "FIXED", 2: "KEYFRAMED", 3: "DEBRIS", 4: "MOVING",
    5: "CRITICAL", 6: "BULLET",
}
DEACTIVATOR = {0: "INVALID", 1: "NEVER", 2: "SPATIAL"}
SOLVER = {0: "INVALID", 1: "OFF", 2: "LOW", 3: "MEDIUM", 4: "HIGH", 5: "MAX"}
LAYER = {
    1: "STATIC", 2: "ANIMSTATIC", 3: "TRANSPARENT", 4: "CLUTTER", 5: "WEAPON",
    6: "PROJECTILE", 7: "SPELL", 8: "BIPED", 9: "TREES", 10: "PROPS",
    11: "WATER", 12: "TRIGGER", 13: "TERRAIN", 14: "TRAP", 15: "NONCOLLIDABLE",
    16: "CLOUDTRAP", 17: "GROUND", 18: "PORTAL", 19: "DEBRIS_SMALL",
    20: "DEBRIS_LARGE", 21: "ACOUSTIC", 22: "ACTORZONE", 23: "PROJECTILEZONE",
}


def fmt_layer(v) -> str:
    try:
        n = int(v)
    except Exception:
        return str(v)
    name = LAYER.get(n & 0x7F, "?")
    return f"{n} ({name})"


def num(v, digits=4) -> str:
    try:
        return f"{float(v):.{digits}g}"
    except Exception:
        return str(v)


def get(props, *names, default=None):
    for n in names:
        try:
            return getattr(props, n)
        except Exception:
            continue
    return default


def shape_info(body) -> str:
    try:
        shape = body.shape
    except Exception as exc:  # noqa: BLE001
        return f"<shape error {exc}>"
    if shape is None:
        return "<no shape>"
    sp = shape.properties
    bits = [type(shape).__name__]
    for f in ("radius", "radius1", "radius2", "length", "numVertices",
              "numVertices2", "childCount", "vertexCount", "dimensions"):
        v = get(sp, f)
        if v is None:
            continue
        try:
            bits.append(f"{f}={[round(float(x), 4) for x in v]}")
        except Exception:
            bits.append(f"{f}={num(v)}")
    return " ".join(bits)


def dump(path: str) -> None:
    # Import the package shim (not pyn.blocks.niffile directly): it calls
    # NiObject.register_subclasses(), without which every SE block type is unknown.
    from pyn.pynifly import NifFile  # noqa: PLC0415

    nif = NifFile(path)
    root = nif.rootNode
    try:
        bsx = root.get_extra_data("BSXFlags")
        bsx_text = f"BSXFlags={bsx.flags} (0x{int(bsx.flags):X})" if bsx else "BSXFlags=<none>"
    except Exception as exc:  # noqa: BLE001
        bsx_text = f"BSXFlags=<{exc}>"
    print("=" * 120)
    print(f"FILE {path}  (size {os.path.getsize(path)})")
    print(f"root: {root.name} [{type(root).__name__}] flags={root.flags} {bsx_text}")
    print(f"nodes: {len(nif.nodes)}  shapes: {len(nif.shapes)}")
    print("-" * 120)
    print(f"{'node':<24}{'parent':<20}{'body':<14}{'motion':<16}{'quality':<11}"
          f"{'mass':>8}{'fric':>7}{'rest':>7}{'grav':>7}  filter(layer/group/flags)  colflags")
    by_parent: dict[str | None, list] = {}
    for name, node in nif.nodes.items():
        parent = node.parent
        pname = parent.name if parent else None
        col = node.collision_object
        if col is None:
            continue
        body = getattr(col, "body", None)
        col_flags = get(col.properties, "flags")
        if body is None:
            print(f"{name:<24}{str(pname):<20}{'<no body>':<14} colflags={col_flags}")
            continue
        props = body.properties
        motion = int(get(props, "motionSystem", default=-1))
        quality = int(get(props, "qualityType", default=-1))
        mass = get(props, "mass", default=0.0)
        fric = get(props, "friction", default=0.0)
        rest = get(props, "restitution", default=0.0)
        grav = get(props, "gravityFactor", default=0.0)
        layer = get(props, "collisionFilter_layer", default=-1)
        group = get(props, "collisionFilter_group", default=-1)
        cflags = get(props, "collisionFilter_flags", default=-1)
        clayer = get(props, "collisionFilterCopy_layer", default=-1)
        cgroup = get(props, "collisionFilterCopy_group", default=-1)
        ccflags = get(props, "collisionFilterCopy_flags", default=-1)
        print(f"{name:<24}{str(pname):<20}{type(body).__name__:<14}"
              f"{MOTION.get(motion, str(motion)):<16}{QUALITY.get(quality, str(quality)):<11}"
              f"{num(mass):>8}{num(fric):>7}{num(rest):>7}{num(grav):>7}  "
              f"{fmt_layer(layer)}/{group}/{cflags}"
              f" copy:{fmt_layer(clayer)}/{cgroup}/{ccflags}  colflags={col_flags}")
        print(f"    shape: {shape_info(body)}")
        try:
            t = props.translation
            c = props.center
            print(f"    bodyT=({num(t[0])},{num(t[1])},{num(t[2])}) "
                  f"center=({num(c[0])},{num(c[1])},{num(c[2])}) "
                  f"deact={DEACTIVATOR.get(int(get(props, 'deactivatorType', default=-1)), '?')} "
                  f"solver={SOLVER.get(int(get(props, 'solverDeactivation', default=-1)), '?')}")
        except Exception:
            pass
    print()


if __name__ == "__main__":
    if len(sys.argv) < 2:
        print(__doc__)
        raise SystemExit(2)
    for p in sys.argv[1:]:
        try:
            dump(p)
        except Exception as exc:  # noqa: BLE001
            print(f"!! failed on {p}: {exc!r}")
