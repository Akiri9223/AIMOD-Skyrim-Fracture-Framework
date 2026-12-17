#!/usr/bin/env python3
"""List the DLLs one PE file imports — handy for checking an SKSE plugin's runtime deps.

usage: pe_imports.py <file.dll>
"""
from __future__ import annotations

import struct
import sys


def main(path: str) -> int:
    data = open(path, "rb").read()
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    if data[pe:pe + 4] != b"PE\0\0":
        print("not a PE file")
        return 1

    nsec = struct.unpack_from("<H", data, pe + 6)[0]
    opt = pe + 24
    magic = struct.unpack_from("<H", data, opt)[0]
    if magic not in (0x10B, 0x20B):
        print(f"unexpected optional header magic {magic:#x}")
        return 1

    sections = []
    table = opt + struct.unpack_from("<H", data, pe + 20)[0]
    for i in range(nsec):
        base = table + i * 40
        name = data[base:base + 8].rstrip(b"\0").decode("ascii", "replace")
        vsize, vaddr, rawsize, rawptr = struct.unpack_from("<IIII", data, base + 8)
        sections.append((name, vaddr, vsize, rawptr, rawsize))

    def rva_to_offset(rva: int) -> int | None:
        for _name, vaddr, vsize, rawptr, rawsize in sections:
            if vaddr <= rva < vaddr + max(vsize, rawsize):
                return rawptr + (rva - vaddr)
        return None

    directories = opt + (112 if magic == 0x20B else 96)
    import_rva, _import_size = struct.unpack_from("<II", data, directories + 8)
    offset = rva_to_offset(import_rva)
    if offset is None:
        print("no import directory")
        return 0

    print(f"imports of {path}:")
    while True:
        _ilt, _ts, _fc, name_rva, _iat = struct.unpack_from("<IIIII", data, offset)
        if name_rva == 0:
            break
        name_offset = rva_to_offset(name_rva)
        if name_offset is None:
            break
        end = data.index(b"\0", name_offset)
        print("  " + data[name_offset:end].decode("ascii", "replace"))
        offset += 20
    return 0


if __name__ == "__main__":
    if len(sys.argv) < 2:
        print("usage: pe_imports.py <file.dll>")
        raise SystemExit(2)
    raise SystemExit(main(sys.argv[1]))
