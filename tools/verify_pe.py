#!/usr/bin/env python3
"""Verify that Windows binaries are x86-64 PE files.

Usage: python verify_pe.py <file> [<file> ...]
Exits non-zero if any file is missing, not a PE, or not machine
type 0x8664 (IMAGE_FILE_MACHINE_AMD64). Used by the Windows job in
.github/workflows/release.yml; stdlib only, no dumpbin dependency.
"""
import struct
import sys
from pathlib import Path

MACHINE_AMD64 = 0x8664


def check(path: Path) -> str:
    data = path.read_bytes()
    if len(data) < 0x40 or data[:2] != b"MZ":
        return f"FAIL {path}: not a PE file (no MZ header)"
    pe_offset = struct.unpack_from("<I", data, 0x3C)[0]
    if data[pe_offset:pe_offset + 4] != b"PE\0\0":
        return f"FAIL {path}: no PE signature at offset {pe_offset}"
    machine = struct.unpack_from("<H", data, pe_offset + 4)[0]
    if machine != MACHINE_AMD64:
        return f"FAIL {path}: machine type 0x{machine:04x}, expected 0x8664 (x86-64)"
    return f"OK {path}: PE x86-64"


def main(argv: list[str]) -> int:
    if len(argv) < 2:
        print(__doc__)
        return 2
    failed = False
    for name in argv[1:]:
        path = Path(name)
        if not path.is_file():
            print(f"FAIL {path}: not found")
            failed = True
            continue
        result = check(path)
        print(result)
        if result.startswith("FAIL"):
            failed = True
    return 1 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))
