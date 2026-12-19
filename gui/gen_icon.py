#!/usr/bin/env python3
"""Generate a crisp nearest-neighbor PNG icon from oneko's XBM sprite & mask."""

from __future__ import annotations

import re
import struct
import sys
import zlib
from pathlib import Path

_HEX_RE = re.compile(r"0[xX][0-9a-fA-F]+")


def parse_xbm(path: Path) -> bytes:
    text = path.read_text(encoding="ascii", errors="ignore")
    body = text[text.find("{") :] if "{" in text else text
    return bytes(int(tok, 16) & 0xFF for tok in _HEX_RE.findall(body))


def png_chunk(tag: bytes, data: bytes) -> bytes:
    return (
        struct.pack(">I", len(data))
        + tag
        + data
        + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)
    )


def write_rgba_png(path: Path, width: int, height: int, rows: list[bytes]) -> None:
    raw = b"".join(b"\x00" + row for row in rows)
    ihdr = struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)
    png = (
        b"\x89PNG\r\n\x1a\n"
        + png_chunk(b"IHDR", ihdr)
        + png_chunk(b"IDAT", zlib.compress(raw, level=9))
        + png_chunk(b"IEND", b"")
    )
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(png)


def main() -> int:
    if len(sys.argv) != 4:
        print(f"Usage: {sys.argv[0]} <bitmap.xbm> <mask.xbm> <out.png>", file=sys.stderr)
        return 2

    bmp = parse_xbm(Path(sys.argv[1]))
    msk = parse_xbm(Path(sys.argv[2]))
    out = Path(sys.argv[3])

    src_w, src_h = 32, 32
    scale = 4
    fg = bytes([0x18, 0x18, 0x1B, 0xFF])
    bg = bytes([0xFF, 0xFF, 0xFF, 0xFF])
    trans = bytes([0x00, 0x00, 0x00, 0x00])

    rows: list[bytes] = []
    for sy in range(src_h):
        row_pixels = bytearray()
        for sx in range(src_w):
            idx = sy * 4 + (sx >> 3)
            bit = 1 << (sx & 7)
            if not (msk[idx] & bit):
                px = trans
            elif bmp[idx] & bit:
                px = fg
            else:
                px = bg
            row_pixels.extend(px * scale)
        row_bytes = bytes(row_pixels)
        for _ in range(scale):
            rows.append(row_bytes)

    write_rgba_png(out, src_w * scale, src_h * scale, rows)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
