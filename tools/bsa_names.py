#!/usr/bin/env python3
"""在 Skyrim SE .bsa 里按名字搜索文件路径（只读名字块，不解压、不整文件读入）。

用法: bsa_names.py <file.bsa> [关键字 ...]
"""
from __future__ import annotations

import struct
import sys


def search(path: str, keywords: list[str]) -> int:
    with open(path, "rb") as fh:
        head = fh.read(4)
        if head != b"BSA\0":
            print("不是 BSA 文件")
            return 1
        (version, offset, flags, folder_count, file_count,
         total_folder_len, total_file_len, file_flags) = struct.unpack("<IIIIIIII", fh.read(32))

        print(f"version={version} flags={flags:#x} folders={folder_count} files={file_count} "
              f"fileFlags={file_flags:#x}")
        if not (file_flags & 0x100):
            print("这个 BSA 没有内嵌文件名，无法按名字搜索")
            return 1

        # 名字块在文件夹记录 + 文件记录之后
        names_offset = offset + folder_count * 16 + file_count * 16
        fh.seek(names_offset)
        blob = fh.read(total_folder_len + total_file_len)

        # 文件夹名
        p = 0
        folder_names = []
        for _ in range(folder_count):
            n = blob[p]
            p += 1
            folder_names.append(blob[p:p + n].decode("cp1252", "replace"))
            p += n

        # 每个文件夹的文件数（用来把文件名映射回文件夹）
        counts = []
        fh.seek(offset)
        recs = fh.read(folder_count * 16)
        for i in range(folder_count):
            _hash, count, _off = struct.unpack_from("<QII", recs, i * 16)
            counts.append(count)

        # 文件名块
        hits = 0
        fi = 0
        remaining = counts[0] if counts else 0
        for _ in range(file_count):
            n = blob[p]
            p += 1
            name = blob[p:p + n].decode("cp1252", "replace")
            p += n

            while remaining == 0 and fi + 1 < len(counts):
                fi += 1
                remaining = counts[fi]

            full = f"{folder_names[fi]}\\{name}"
            remaining -= 1

            lowered = full.lower()
            if not keywords or any(k in lowered for k in keywords):
                print("  " + full)
                hits += 1
        print(f"命中 {hits} 条")
    return 0


def main() -> int:
    if len(sys.argv) < 2:
        print("usage: bsa_names.py <file.bsa> [keyword ...]")
        return 2
    return search(sys.argv[1], [k.lower() for k in sys.argv[2:]])


if __name__ == "__main__":
    raise SystemExit(main())
