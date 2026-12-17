#!/usr/bin/env python3
"""Inspector for Bethesda NIF files (v20.2.0.7 / Skyrim SE).

Prints the header, the block-type histogram and the scene-graph tree.
The node parsing is validated against the per-block sizes stored in the
file, so a wrong layout shows up immediately as a size mismatch.
"""
from __future__ import annotations

import struct
import sys


class Reader:
    def __init__(self, data: bytes):
        self.data = data
        self.pos = 0
        self.endian = "<"

    def u8(self) -> int:
        v = self.data[self.pos]
        self.pos += 1
        return v

    def u16(self) -> int:
        v = struct.unpack_from(self.endian + "H", self.data, self.pos)[0]
        self.pos += 2
        return v

    def u32(self) -> int:
        v = struct.unpack_from(self.endian + "I", self.data, self.pos)[0]
        self.pos += 4
        return v

    def i32(self) -> int:
        v = struct.unpack_from(self.endian + "i", self.data, self.pos)[0]
        self.pos += 4
        return v

    def f32(self) -> float:
        v = struct.unpack_from(self.endian + "f", self.data, self.pos)[0]
        self.pos += 4
        return v

    def s(self) -> str:
        n = self.u32()
        raw = self.data[self.pos:self.pos + n]
        self.pos += n
        return raw.decode("cp1252", "replace")

    def skip(self, n: int) -> None:
        self.pos += n


NODE_TYPES = {
    "NiNode", "BSFadeNode", "BSFaceGenNiNode", "NiBillboardNode",
    "BSMultiBoundNode", "BSLeafAnimNode", "BSOrderedNode", "NiSortAdjustNode",
    "BSDynamicTriShape", "BSBlastNode", "BSDamageStage", "BSDebrisNode",
    "BSValueNode", "NiSwitchNode", "BSMasterParticleSystem",
}


def parse(path: str) -> int:
    with open(path, "rb") as fh:
        data = fh.read()
    r = Reader(data)

    magic = data[:22].decode("ascii", "replace")
    r.skip(23)  # b"Gamebryo File Format, Version " + "20.2.0.7\n"? -> parsed below
    # Re-parse rigorously: the line ends with \n and is followed by 4 uint32s.
    nl = data.index(b"\n")
    version_line = data[:nl].decode("ascii", "replace")
    r.pos = nl + 1
    packed = r.u32()
    ver = ((packed >> 24) & 0xFF, (packed >> 16) & 0xFF, (packed >> 8) & 0xFF, packed & 0xFF)
    version = "%d.%d.%d.%d" % ver
    endian = r.u8()
    r.endian = "<" if endian == 0 else ">"
    user_version = r.u32()
    num_blocks = r.u32()
    bs_version = r.u32()
    author = r.s()
    process_script = r.s()
    export_script = r.s()
    if bs_version >= 130:
        _max_filepath = r.s()
    num_strings = r.u32()
    max_string_len = r.u32()
    strings = [r.s() for _ in range(num_strings)]
    num_groups = r.u32()
    num_block_types = r.u16()
    block_types = [r.s() for _ in range(num_block_types)]
    block_type_index = [r.u16() for _ in range(num_blocks)]
    block_sizes = [r.u32() for _ in range(num_blocks)]
    if ver >= (20, 1, 0, 1):
        num_string_refs = r.u32()
        _max_ref_len = r.u32()
        for _ in range(num_string_refs):
            r.s()

    print(f"file        : {path}")
    print(f"version     : {version_line} -> {version}  endian={endian}  user={user_version}")
    print(f"bs_version  : {bs_version}  author={author!r}")
    print(f"blocks      : {num_blocks}   block types: {num_block_types}   strings: {num_strings}")
    print(f"data offset : {r.pos:#x}   file size: {len(data):#x}")

    hist: dict[str, int] = {}
    for ti in block_type_index:
        hist[block_types[ti]] = hist.get(block_types[ti], 0) + 1
    print("\nblock types (occurrences):")
    for name, count in sorted(hist.items(), key=lambda kv: (-kv[1], kv[0])):
        print(f"  {name:<32} {count}")

    # ---------------------------------------------------------------- blocks
    root_pos = r.pos
    blocks: list[dict] = []
    for i in range(num_blocks):
        start = r.pos
        size = block_sizes[i]
        btype = block_types[block_type_index[i]]
        info: dict = {"index": i, "type": btype, "start": start, "size": size}
        if btype in NODE_TYPES:
            try:
                info["name"] = strings[r.u32()]
                n_extra = r.u32()
                info["extras"] = [r.u32() for _ in range(n_extra)]
                info["controller"] = r.u32()
                info["collision"] = r.u32()
                info["flags"] = r.u16()
                info["translation"] = [r.f32() for _ in range(3)]
                info["rotation"] = [r.f32() for _ in range(9)]
                info["scale"] = r.f32()
                n_children = r.u32()
                info["children"] = [r.u32() for _ in range(n_children)]
                info["parsed_len"] = r.pos - start
            except Exception as exc:  # noqa: BLE001
                info["error"] = repr(exc)
                r.pos = start + size
        elif btype in ("bhkCollisionObject", "bhkSPCollisionObject", "bhkPCollisionObject"):
            try:
                info["target"] = r.u32()
                info["col_flags"] = r.u16()
                info["body"] = r.u32()
                info["parsed_len"] = r.pos - start
            except Exception as exc:  # noqa: BLE001
                info["error"] = repr(exc)
                r.pos = start + size
        blocks.append(info)
        r.pos = start + size

    if r.pos != len(data):
        print(f"\n!! block table ends at {r.pos:#x}, file is {len(data):#x} ({len(data) - r.pos:+#x})")

    # ----------------------------------------------------------------- tree
    by_index = {b["index"]: b for b in blocks}
    roots = [b for b in blocks if b["type"] in NODE_TYPES]
    # A node is a root if nothing references it as a child.
    referenced: set[int] = set()
    for b in blocks:
        for c in b.get("children", []) or []:
            referenced.add(c)

    def describe(index: int, depth: int) -> None:
        b = by_index.get(index)
        if b is None:
            return
        pad = "  " * depth
        extra = ""
        if b["type"] in NODE_TYPES:
            extra = f" [flags={b.get('flags'):#06x}"
            extra += f" col={b.get('collision')}"
            extra += f" t=({b['translation'][0]:.3f},{b['translation'][1]:.3f},{b['translation'][2]:.3f})"
            extra += f" s={b.get('scale'):.3f}]"
        print(f"{pad}{index:>3} {b['type']:<24} {b.get('name', ''):<24}{extra}")
        if b["type"] in NODE_TYPES:
            for c in b.get("children", []) or []:
                describe(c, depth + 1)

    print("\nscene graph:")
    for b in roots:
        if b["index"] not in referenced:
            describe(b["index"], 0)

    print("\ncollision objects:")
    for b in blocks:
        if b["type"].endswith("CollisionObject"):
            body = by_index.get(b.get("body", -1))
            owner = next((n for n in blocks if b["index"] in (n.get("collision"),)), None)
            print(f"  block {b['index']} {b['type']} target={b.get('target')} "
                  f"body={b.get('body')} ({body['type'] if body else '?'}) "
                  f"owner={owner.get('name') if owner else '?'}")

    print("\nblock size validation:")
    bad = [b for b in blocks if b.get("parsed_len") is not None and b["parsed_len"] != b["size"]]
    if not bad:
        print("  all parsed node/collision blocks match their stored size")
    for b in bad:
        print(f"  MISMATCH block {b['index']} {b['type']}: parsed {b['parsed_len']} stored {b['size']}")
    return 0


if __name__ == "__main__":
    if len(sys.argv) < 2:
        print("usage: nif_inspect.py <file.nif>")
        raise SystemExit(2)
    raise SystemExit(parse(sys.argv[1]))
