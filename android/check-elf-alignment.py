#!/usr/bin/env python3
"""Verify the ELF load segments inside the release APK, in addition to zipalign."""

import struct
import sys
import zipfile

PAGE = 16 * 1024


def check(name, data):
    if data[:6] != b"\x7fELF\x02\x01":
        raise SystemExit(f"{name}: expected a little-endian ELF64 library")
    offset, = struct.unpack_from("<Q", data, 32)
    stride, count = struct.unpack_from("<HH", data, 54)
    loads = 0
    for index in range(count):
        kind, _, file_offset, address, _, _, _, align = struct.unpack_from("<II6Q", data, offset + index * stride)
        if kind != 1:  # PT_LOAD
            continue
        if align < PAGE or (file_offset - address) % PAGE:
            raise SystemExit(f"{name}: LOAD {index} is incompatible with 16 KB pages (alignment {align})")
        loads += 1
    if not loads:
        raise SystemExit(f"{name}: no LOAD segments")
    print(f"{name}: {loads} LOAD segments support 16 KB alignment")


if __name__ == "__main__":
    with zipfile.ZipFile(sys.argv[1]) as apk:
        libraries = [name for name in apk.namelist() if name.startswith("lib/") and name.endswith(".so")]
        if not libraries:
            raise SystemExit("APK contains no native libraries")
        for name in libraries:
            check(name, apk.read(name))
