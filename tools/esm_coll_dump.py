#!/usr/bin/env python3
"""Read Skyrim.esm's COLL (collision layer) records and print the layer matrix.

Each COLL record carries:
  EDID  editor id (L_STATIC, L_TERRAIN, ...)
  BNAM  layer index (0..63)  -- this is what lands in bhkCollisionFilter / NIF
  CNAM  array of COLL FormIDs this layer collides with
so the whole 'collides with' matrix is data, not engine-hardcoded.

usage: esm_coll_dump.py [Skyrim.esm] [--all]
"""
from __future__ import annotations

import struct
import sys


def u32(b, o):
    return struct.unpack_from("<I", b, o)[0]


def read_colls(path: str) -> list[dict]:
    with open(path, "rb") as fh:
        data = fh.read()
    assert data[:4] == b"TES4"
    pos = 24 + u32(data, 4)
    out: list[dict] = []

    def walk(start: int, end: int) -> None:
        p = start
        while p + 24 <= end:
            tag = data[p:p + 4]
            n = u32(data, p + 4)
            if tag == b"GRUP":
                label = data[p + 8:p + 12]
                if label == b"COLL":
                    walk(p + 24, p + n)
                p += n
                continue
            if tag == b"COLL":
                rsize = u32(data, p + 4)
                rfid = u32(data, p + 12)
                q = p + 24
                rend = q + rsize
                rec = {"formid": rfid, "edid": None, "bnam": None, "gnam": None, "cnam": []}
                while q + 6 <= rend:
                    stag = data[q:q + 4]
                    ssize = struct.unpack_from("<H", data, q + 4)[0]
                    val = data[q + 6:q + 6 + ssize]
                    if stag == b"EDID":
                        rec["edid"] = val.split(b"\0")[0].decode("utf8", "ignore")
                    elif stag == b"BNAM":
                        rec["bnam"] = u32(val, 0)
                    elif stag == b"GNAM":
                        rec["gnam"] = u32(val, 0)
                    elif stag == b"CNAM":
                        rec["cnam"] = [u32(val, i) for i in range(0, ssize - 3, 4)]
                    q += 6 + ssize
                out.append(rec)
            p += 24 + n

    while pos + 24 <= len(data):
        tag = data[pos:pos + 4]
        n = u32(data, pos + 4)
        if tag == b"GRUP":
            if data[pos + 8:pos + 12] == b"COLL":
                walk(pos + 24, pos + n)
            pos += n
            continue
        pos += 24 + n
    return out


def main() -> None:
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    show_all = "--all" in sys.argv
    path = args[0] if args else r"A:\Skyrim Special Edition Creation Kit\Data\Skyrim.esm"
    colls = read_colls(path)
    by_id = {c["formid"]: c for c in colls}
    by_layer = {}
    for c in colls:
        if c["bnam"] is not None:
            by_layer.setdefault(c["bnam"], c)

    print(f"COLL records: {len(colls)}")
    for c in sorted(colls, key=lambda x: (x["bnam"] if x["bnam"] is not None else 999)):
        print(f"  layer {c['bnam']:>3}  {c['edid']:<32} gnam={c['gnam']} collides_with={len(c['cnam'])}")

    def row(layer: int, label: str) -> None:
        c = by_layer.get(layer)
        if not c:
            print(f"\nlayer {layer} ({label}): MISSING")
            return
        names = []
        for fid in c["cnam"]:
            t = by_id.get(fid)
            names.append(f"{t['bnam']}:{t['edid']}" if t else f"0x{fid:08X}?")
        print(f"\nlayer {layer} ({label}) = {c['edid']}: collides with {len(names)} layers")
        print("  " + ", ".join(sorted(names)))

    if show_all:
        for layer in sorted(by_layer):
            row(layer, by_layer[layer]["edid"])
    else:
        for layer, label in [(1, "STATIC"), (2, "ANIMSTATIC"), (4, "CLUTTER"), (8, "BIPED"),
                             (13, "TERRAIN"), (17, "GROUND"), (19, "DEBRIS_SMALL"),
                             (20, "DEBRIS_LARGE"), (29, "CLUTTER_LARGE")]:
            row(layer, label)


if __name__ == "__main__":
    main()
