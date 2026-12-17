#!/usr/bin/env python3
"""Dump every collision-related field of a NIF, for comparing two files.

usage: nif_collision_dump.py <file.nif> [<file.nif> ...]
"""
from __future__ import annotations

import sys

ADDON = r"C:\Users\Chipachipy\AppData\Roaming\Blender Foundation\Blender\5.2\scripts\addons\io_scene_nifly"
sys.path.insert(0, ADDON)

BODY_FIELDS = (
    "shapeID", "motionSystem", "mass", "linearDamping", "angularDamping", "timeFactor",
    "gravityFactor", "friction", "rollingFrictionMult", "restitution",
    "maxLinearVelocity", "maxAngularVelocity", "penetrationDepth",
    "deactivatorType", "solverDeactivation", "qualityType", "autoRemoveLevel",
    "responseModifierFlag", "numShapeKeysInContactPointProps", "forceCollideOntoPpu",
    "collisionFilter_layer", "collisionFilter_flags", "collisionFilter_group",
    "collisionFilterCopy_layer", "collisionFilterCopy_flags", "collisionFilterCopy_group",
    "collisionResponse", "collisionResponse2", "bodyFlags", "bodyFlagsInt",
    "childCount", "constraintCount", "broadPhaseType", "worldObjData", "worldObjSize",
    "unknownInt1", "unknownInt2", "unused3",
)


def hexs(v):
    return f"{v} (0x{v:X})" if isinstance(v, int) else str(v)


def vec(v):
    try:
        return "[" + ", ".join(f"{float(x):.4f}" for x in v) + "]"
    except Exception:
        return str(v)


def dump(path: str) -> dict:
    from pyn import pynifly as pyn  # noqa: PLC0415

    nif = pyn.NifFile(path)
    out: dict = {"file": path, "nodes": [], "shapes": []}

    root = nif.rootNode
    out["root"] = {"name": root.name, "type": type(root).__name__, "flags": hexs(root.flags)}
    try:
        bsx = root.get_extra_data("BSXFlags")
        out["bsx"] = hexs(bsx.flags) if bsx else "none"
    except Exception as exc:  # noqa: BLE001
        out["bsx"] = f"<{exc}>"

    for name, node in nif.nodes.items():
        entry = {
            "name": name,
            "type": type(node).__name__,
            "flags": hexs(node.flags),
            "transform": {
                "t": vec(node.transform.translation),
                "r": vec(node.transform.rotation),
                "s": f"{node.transform.scale:.4f}",
            },
            "shape": getattr(node, "shape", None) is not None,
        }
        parent = node.parent
        entry["parent"] = parent.name if parent else None

        col = node.collision_object
        if col is not None:
            c = {
                "collisionType": type(col).__name__,
                "flags": hexs(getattr(col.properties, "flags", None)),
                "targetID": getattr(col.properties, "targetID", None),
                "bodyID": getattr(col.properties, "bodyID", None),
            }
            body = getattr(col, "body", None)
            if body is not None:
                props = body.properties
                b = {"bodyType": type(body).__name__}
                for f in BODY_FIELDS:
                    try:
                        v = getattr(props, f)
                        if f in ("collisionFilter_layer", "qualityType", "motionSystem",
                                 "deactivatorType", "solverDeactivation", "broadPhaseType"):
                            b[f] = hexs(v) if f == "motionSystem" else v
                        else:
                            b[f] = v
                    except Exception:
                        pass
                b["translation"] = vec(props.translation)
                b["rotation"] = vec(props.rotation)
                b["center"] = vec(props.center)
                b["inertiaMatrix"] = vec(props.inertiaMatrix)

                shape = getattr(body, "shape", None)
                if shape is not None:
                    s = {"shapeType": type(shape).__name__}
                    sp = shape.properties
                    for f in ("radius", "radius2", "length", "dimensions", "numVertices",
                              "numVertices2", "material", "childCount", "shapeID", "vertexCount"):
                        try:
                            v = getattr(sp, f)
                            s[f] = vec(v) if hasattr(v, "__len__") and not isinstance(v, str) else v
                        except Exception:
                            pass
                    b["shape"] = s
                c["body"] = b
            entry["collision"] = c
        out["nodes"].append(entry)

    for s in nif.shapes:
        out["shapes"].append({
            "name": getattr(s, "name", "?"),
            "type": type(s).__name__,
            "numVertices": getattr(s, "num_verts", None),
            "numTriangles": getattr(s, "num_tris", None),
        })
    return out


def show(d: dict) -> None:
    print("=" * 78)
    print(f"FILE      : {d['file']}")
    print(f"root      : {d['root']['name']} [{d['root']['type']}] flags={d['root']['flags']}")
    print(f"BSXFlags  : {d['bsx']}")
    print("-" * 78)
    for n in d["nodes"]:
        print(f"NODE {n['name']!r} [{n['type']}] flags={n['flags']} parent={n['parent']!r} "
              f"shape={n['shape']}")
        print(f"     xform t={n['transform']['t']} s={n['transform']['s']}")
        c = n.get("collision")
        if not c:
            continue
        print(f"     collision: {c['collisionType']} flags={c['flags']} "
              f"target={c['targetID']} body={c['bodyID']}")
        b = c.get("body")
        if not b:
            continue
        print(f"       body: {b['bodyType']}")
        for k, v in b.items():
            if k in ("bodyType", "shape"):
                continue
            print(f"         {k:<28} = {v}")
        if "shape" in b:
            print(f"         shape: {b['shape']}")
    print("-" * 78)
    print("shapes:", d["shapes"])


if __name__ == "__main__":
    for p in sys.argv[1:]:
        show(dump(p))
