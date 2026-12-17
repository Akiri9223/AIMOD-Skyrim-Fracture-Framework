#!/usr/bin/env python3
"""Locate a NIF block table structurally (no assumptions about the header).

The block-size table has a strong self-check: the sum of the stored block
sizes must exactly fill the rest of the file.  Scanning for that sum pinpoints
the table even when the header layout is unusual.
"""
from __future__ import annotations

import struct
import sys


def scan(path: str) -> None:
    data = open(path, "rb").read()
    nl = data.index(b"\n")
    print(f"header line: {data[:nl].decode('ascii', 'replace')!r}")
    hits = []
    for n in range(1, 256):
        for off in range(nl + 1, min(len(data), 0x800)):
            if off + 4 * n > len(data):
                continue
            sizes = struct.unpack_from("<%dI" % n, data, off)
            total = sum(sizes)
            if 0 < total and off + 4 * n + total == len(data):
                types_start = off - 2 * n
                if types_start < nl:
                    continue
                tidx = struct.unpack_from("<%dH" % n, data, types_start)
                if any(t > 63 for t in tidx):
                    continue
                hits.append((off, n, types_start, max(tidx) + 1))
    print(f"candidates: {len(hits)}")
    for off, n, types_start, maxtype in hits[:10]:
        print(f"  sizes@{off:#06x} blocks={n} typeidx@{types_start:#06x} maxtype={maxtype}")
    if not hits:
        return
    off, n, types_start, maxtype = hits[0]

    # block type names: u32 len + chars, table begins with a u16 count
    pos = nl + 1
    # walk forward from the end of the header line and try to find the type table
    tp = types_start
    while tp > nl:
        cnt = struct.unpack_from("<H", data, tp - 2)[0]
        if cnt == maxtype:
            try:
                p = tp
                names = []
                for _ in range(cnt):
                    ln = struct.unpack_from("<I", data, p)[0]
                    p += 4
                    names.append(data[p:p + ln].decode("ascii", "replace"))
                    p += ln
                    if p > types_start:
                        raise ValueError
                if p == types_start:
                    print(f"\ntype table@{tp - 2:#06x} ({cnt} types): {names}")
                    break
            except Exception:  # noqa: BLE001
                pass
        tp -= 1
    else:
        names = []

    sizes = struct.unpack_from("<%dI" % n, data, off)
    tidx = struct.unpack_from("<%dH" % n, data, types_start)
    start = off + 4 * n
    print(f"\nblocks start @{start:#06x}\n")
    for i in range(n):
        bstart = start + sum(sizes[:i])
        raw = data[bstart:bstart + sizes[i]]
        printable = "".join(chr(b) if 32 <= b < 127 else "." for b in raw[:64])
        tname = names[tidx[i]] if names and tidx[i] < len(names) else f"?{tidx[i]}"
        print(f"{i:>3} {tname:<28} size={sizes[i]:<6} {printable}")


if __name__ == "__main__":
    scan(sys.argv[1])
