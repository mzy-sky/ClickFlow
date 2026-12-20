"""Generate resources/app.ico (multi-size PNG-in-ICO) using only the Python stdlib.

Run from the repository root:
    python tools/make_icon.py
"""

import math
import os
import struct
import zlib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT_ICO = os.path.join(ROOT, "resources", "app.ico")
OUT_PREVIEW = os.path.join(ROOT, "docs", "icon_preview.png")

SIZES = [16, 24, 32, 48, 64, 128, 256]
SS = 4  # supersampling factor per axis

# White mouse cursor (normalized coordinates inside the icon square)
CURSOR = [
    (0.295, 0.205),
    (0.295, 0.715),
    (0.405, 0.610),
    (0.500, 0.825),
    (0.592, 0.783),
    (0.497, 0.570),
    (0.655, 0.548),
]


def point_in_poly(px, py, poly):
    inside = False
    n = len(poly)
    j = n - 1
    for i in range(n):
        xi, yi = poly[i]
        xj, yj = poly[j]
        if (yi > py) != (yj > py):
            x_cross = (xj - xi) * (py - yi) / (yj - yi) + xi
            if px < x_cross:
                inside = not inside
        j = i
    return inside


def rounded_rect_contains(px, py, x0, y0, x1, y1, r):
    cx = min(max(px, x0 + r), x1 - r)
    cy = min(max(py, y0 + r), y1 - r)
    dx = px - cx
    dy = py - cy
    return dx * dx + dy * dy <= r * r or (x0 <= px <= x1 and y0 + r <= py <= y1 - r) or (
        y0 <= py <= y1 and x0 + r <= px <= x1 - r
    )


def render(size):
    """Render RGBA bytes for one icon size."""
    rows = []
    for y in range(size):
        row = bytearray()
        for x in range(size):
            acc_a = 0.0
            acc_r = 0.0
            acc_g = 0.0
            acc_b = 0.0
            for sy in range(SS):
                for sx in range(SS):
                    px = (x + (sx + 0.5) / SS) / size
                    py = (y + (sy + 0.5) / SS) / size
                    if not rounded_rect_contains(px, py, 0.035, 0.035, 0.965, 0.965, 0.225):
                        continue
                    # Diagonal blue gradient (#3B82F6 -> #1D4ED8)
                    t = min(1.0, max(0.0, (px + py - 0.10) / 1.80))
                    r = 0x3B + (0x1D - 0x3B) * t
                    g = 0x82 + (0x4E - 0x82) * t
                    b = 0xF6 + (0xD8 - 0xF6) * t
                    # Subtle sheen near the top-left corner
                    sheen = max(0.0, 1.0 - math.hypot(px - 0.18, py - 0.12) / 0.48) * 0.16
                    r = r + (255 - r) * sheen
                    g = g + (255 - g) * sheen
                    b = b + (255 - b) * sheen
                    if point_in_poly(px, py, CURSOR):
                        r, g, b = 255.0, 255.0, 255.0
                    acc_a += 1.0
                    acc_r += r
                    acc_g += g
                    acc_b += b
            if acc_a == 0:
                row += b"\x00\x00\x00\x00"
            else:
                n = SS * SS
                row += bytes(
                    (
                        int(round(acc_r / acc_a)),
                        int(round(acc_g / acc_a)),
                        int(round(acc_b / acc_a)),
                        max(0, min(255, int(round(255.0 * acc_a / n)))),
                    )
                )
        rows.append(bytes(row))
    return rows


def png_bytes(size, rows):
    def chunk(tag, data):
        return (
            struct.pack(">I", len(data))
            + tag
            + data
            + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)
        )

    raw = b"".join(b"\x00" + row for row in rows)
    ihdr = struct.pack(">IIBBBBB", size, size, 8, 6, 0, 0, 0)
    return (
        b"\x89PNG\r\n\x1a\n"
        + chunk(b"IHDR", ihdr)
        + chunk(b"IDAT", zlib.compress(raw, 9))
        + chunk(b"IEND", b"")
    )


def build_ico(images):
    count = len(images)
    header = struct.pack("<HHH", 0, 1, count)
    offset = 6 + 16 * count
    entries = b""
    data = b""
    for size, blob in images:
        entries += struct.pack(
            "<BBBBHHII",
            0 if size >= 256 else size,
            0 if size >= 256 else size,
            0,
            0,
            1,
            32,
            len(blob),
            offset,
        )
        data += blob
        offset += len(blob)
    return header + entries + data


def main():
    os.makedirs(os.path.dirname(OUT_ICO), exist_ok=True)
    os.makedirs(os.path.dirname(OUT_PREVIEW), exist_ok=True)
    images = []
    preview = None
    for size in SIZES:
        rows = render(size)
        blob = png_bytes(size, rows)
        images.append((size, blob))
        if size == 256:
            preview = blob
    with open(OUT_ICO, "wb") as f:
        f.write(build_ico(images))
    with open(OUT_PREVIEW, "wb") as f:
        f.write(preview)
    print(f"Wrote {OUT_ICO} ({os.path.getsize(OUT_ICO)} bytes, sizes={SIZES})")


if __name__ == "__main__":
    main()
