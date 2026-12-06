#!/usr/bin/env python3
"""
Bake FaberCE v2.19.0 Social Menu & Service Record UI assets into
port/linux/game/faber_social_ui_data.h as zlib-compressed D3DFMT_A8R8G8B8 textures.

Outputs:
  - g_social_panel_chrome_z (256x256 A8R8G8B8) : 9-slice titanium chamfered panel
  - g_social_banner_gold_z  (256x64  A8R8G8B8) : 3-slice brushed gold header strip
  - g_social_banner_cyan_z  (256x64  A8R8G8B8) : 3-slice titanium cyan header strip
  - g_social_icon_atlas_z   (512x128 A8R8G8B8) : 8x2 (64x64) 4x-supersampled icon atlas
"""

import os
import struct
import zlib
from collections import deque
from PIL import Image, ImageDraw

REPO_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
SRC_DIR = os.path.join(REPO_ROOT, "port", "assets", "social")
OUT_HEADER = os.path.join(REPO_ROOT, "port", "linux", "game", "faber_social_ui_data.h")


def rgba_image_to_argb_bytes(img: Image.Image) -> bytes:
    """Convert RGBA PIL image into little-endian uint32 D3DFMT_A8R8G8B8 buffer."""
    rgba = img.convert("RGBA")
    raw = rgba.tobytes()
    out = bytearray(len(raw))
    # RGBA -> BGRA little-endian bytes == 0xAARRGGBB uint32
    for i in range(0, len(raw), 4):
        r = raw[i]
        g = raw[i + 1]
        b = raw[i + 2]
        a = raw[i + 3]
        out[i] = b
        out[i + 1] = g
        out[i + 2] = r
        out[i + 3] = a
    return bytes(out)


def bake_panel_chrome() -> Image.Image:
    src_path = os.path.join(SRC_DIR, "social_panel_chrome_src.png")
    img = Image.open(src_path).convert("RGBA")
    w, h = img.size
    px = img.load()

    def lum(p):
        return (p[0] * 299 + p[1] * 587 + p[2] * 114) / 1000.0

    # Flood-fill exterior black triangles outside the 45-degree chamfered border
    visited = [[False] * w for _ in range(h)]
    q = deque()
    for sx, sy in [(0, 0), (w - 1, 0), (0, h - 1), (w - 1, h - 1)]:
        if lum(px[sx, sy]) < 16:
            visited[sy][sx] = True
            q.append((sx, sy))

    exterior = [[False] * w for _ in range(h)]
    while q:
        x, y = q.popleft()
        exterior[y][x] = True
        for dx, dy in ((-1, 0), (1, 0), (0, -1), (0, 1)):
            nx, ny = x + dx, y + dy
            if 0 <= nx < w and 0 <= ny < h and not visited[ny][nx]:
                visited[ny][nx] = True
                if lum(px[nx, ny]) < 16:
                    q.append((nx, ny))

    for y in range(h):
        for x in range(w):
            r, g, b, a = px[x, y]
            if exterior[y][x]:
                px[x, y] = (0, 0, 0, 0)
            else:
                adj_ext = any(
                    0 <= x + dx < w and 0 <= y + dy < h and exterior[y + dy][x + dx]
                    for dx, dy in ((-1, 0), (1, 0), (0, -1), (0, 1))
                )
                if adj_ext:
                    px[x, y] = (r, g, b, min(a, 128))
                else:
                    # Keep frame bevels opaque, interior dark navy crisp at ~92% alpha
                    if r < 34 and g < 44 and b < 68:
                        px[x, y] = (max(8, r), max(14, g), max(28, b), 236)
                    else:
                        px[x, y] = (r, g, b, 255)

    return img.resize((256, 256), Image.Resampling.LANCZOS)


def bake_banners():
    src_path = os.path.join(SRC_DIR, "social_banner_gold_src.png")
    gold = Image.open(src_path).convert("RGBA").resize((256, 64), Image.Resampling.LANCZOS)
    cyan = gold.copy()
    w, h = cyan.size
    px = cyan.load()
    for y in range(h):
        for x in range(w):
            r, g, b, a = px[x, y]
            # Remap warm gold metallic bevels into UNSC cobalt/cyan bevels
            warmth = max(0, (r + g // 2) - b)
            if warmth > 35:
                lum_v = min(255, int(r * 0.45 + g * 0.55))
                nr = int(lum_v * 0.24)
                ng = min(255, int(lum_v * 0.78))
                nb = min(255, int(lum_v * 1.12))
                px[x, y] = (nr, ng, nb, a)
    return gold, cyan


def bake_icon_atlas() -> Image.Image:
    """Render 16 crisp vector icons at 4x resolution (256x256 per cell) then downsample to 64x64."""
    cell = 256
    cols, rows = 8, 2
    hi = Image.new("RGBA", (cols * cell, rows * cell), (0, 0, 0, 0))
    d = ImageDraw.Draw(hi)
    white = (255, 255, 255, 255)
    soft = (255, 255, 255, 210)

    def cell_origin(idx):
        return (idx % cols) * cell, (idx // cols) * cell

    # 0: Friends (twin Spartan busts)
    ox, oy = cell_origin(0)
    d.ellipse([ox + 64, oy + 52, ox + 128, oy + 116], fill=white)
    d.rounded_rectangle([ox + 42, oy + 124, ox + 150, oy + 206], radius=24, fill=white)
    d.ellipse([ox + 138, oy + 68, ox + 190, oy + 120], fill=soft)
    d.rounded_rectangle([ox + 132, oy + 128, ox + 214, oy + 200], radius=20, fill=soft)

    # 1: Chat bubble
    ox, oy = cell_origin(1)
    d.rounded_rectangle([ox + 38, oy + 50, ox + 218, oy + 178], radius=28, fill=white)
    d.polygon([(ox + 72, oy + 172), (ox + 54, oy + 214), (ox + 112, oy + 172)], fill=white)
    d.rounded_rectangle([ox + 66, oy + 88, ox + 190, oy + 106], radius=8, fill=(0, 0, 0, 0))
    d.rounded_rectangle([ox + 66, oy + 124, ox + 162, oy + 142], radius=8, fill=(0, 0, 0, 0))

    # 2: Invite envelope + chevron
    ox, oy = cell_origin(2)
    d.rounded_rectangle([ox + 34, oy + 62, ox + 222, oy + 194], radius=16, outline=white, width=18)
    d.line([(ox + 42, oy + 72), (ox + 128, oy + 140), (ox + 214, oy + 72)], fill=white, width=18)

    # 3: Online glowing orb
    ox, oy = cell_origin(3)
    d.ellipse([ox + 48, oy + 48, ox + 208, oy + 208], fill=soft)
    d.ellipse([ox + 68, oy + 68, ox + 188, oy + 188], fill=white)

    # 4: Offline ring
    ox, oy = cell_origin(4)
    d.ellipse([ox + 56, oy + 56, ox + 200, oy + 200], outline=white, width=22)

    # 5: Bell / Alert
    ox, oy = cell_origin(5)
    d.chord([ox + 64, oy + 48, ox + 192, oy + 192], 180, 360, fill=white)
    d.rectangle([ox + 64, oy + 112, ox + 192, oy + 172], fill=white)
    d.rounded_rectangle([ox + 42, oy + 164, ox + 214, oy + 188], radius=10, fill=white)
    d.ellipse([ox + 108, oy + 190, ox + 148, oy + 220], fill=white)

    # 6: Key / Ed25519
    ox, oy = cell_origin(6)
    d.ellipse([ox + 40, oy + 72, ox + 128, oy + 160], outline=white, width=20)
    d.rounded_rectangle([ox + 120, oy + 104, ox + 222, oy + 128], radius=8, fill=white)
    d.rectangle([ox + 176, oy + 126, ox + 196, oy + 164], fill=white)
    d.rectangle([ox + 202, oy + 126, ox + 220, oy + 154], fill=white)

    # 7: Shield / Verified
    ox, oy = cell_origin(7)
    d.polygon(
        [(ox + 128, oy + 36), (ox + 208, oy + 66), (ox + 196, oy + 156), (ox + 128, oy + 218), (ox + 60, oy + 156), (ox + 48, oy + 66)],
        fill=white,
    )
    d.line([(ox + 92, oy + 130), (ox + 118, oy + 158), (ox + 168, oy + 96)], fill=(0, 0, 0, 0), width=22)

    # 8: Crown / Host
    ox, oy = cell_origin(8)
    d.polygon(
        [(ox + 40, oy + 186), (ox + 48, oy + 76), (ox + 92, oy + 124), (ox + 128, oy + 58), (ox + 164, oy + 124), (ox + 208, oy + 76), (ox + 216, oy + 186)],
        fill=white,
    )

    # 9: Sword / Slayer
    ox, oy = cell_origin(9)
    d.line([(ox + 56, oy + 200), (ox + 198, oy + 58)], fill=white, width=22)
    d.line([(ox + 54, oy + 148), (ox + 108, oy + 202)], fill=white, width=20)
    d.line([(ox + 200, oy + 200), (ox + 58, oy + 58)], fill=white, width=22)
    d.line([(ox + 202, oy + 148), (ox + 148, oy + 202)], fill=white, width=20)

    # 10: Flag / CTF
    ox, oy = cell_origin(10)
    d.rounded_rectangle([ox + 54, oy + 42, ox + 76, oy + 216], radius=8, fill=white)
    d.polygon([(ox + 76, oy + 48), (ox + 206, oy + 78), (ox + 76, oy + 132)], fill=white)

    # 11: Skull / Oddball
    ox, oy = cell_origin(11)
    d.ellipse([ox + 54, oy + 44, ox + 202, oy + 178], fill=white)
    d.rounded_rectangle([ox + 82, oy + 156, ox + 174, oy + 208], radius=14, fill=white)
    d.ellipse([ox + 78, oy + 96, ox + 114, oy + 132], fill=(0, 0, 0, 0))
    d.ellipse([ox + 142, oy + 96, ox + 178, oy + 132], fill=(0, 0, 0, 0))

    # 12: Trophy / Ranked
    ox, oy = cell_origin(12)
    d.polygon([(ox + 64, oy + 48), (ox + 192, oy + 48), (ox + 170, oy + 138), (ox + 86, oy + 138)], fill=white)
    d.rectangle([ox + 114, oy + 138, ox + 142, oy + 186], fill=white)
    d.rounded_rectangle([ox + 78, oy + 184, ox + 178, oy + 210], radius=10, fill=white)

    # 13: Gear / Privacy
    ox, oy = cell_origin(13)
    d.ellipse([ox + 64, oy + 64, ox + 192, oy + 192], outline=white, width=26)
    for k in range(8):
        import math
        ang = k * math.pi / 4.0
        tx = int(128 + math.cos(ang) * 82)
        ty = int(128 + math.sin(ang) * 82)
        d.rounded_rectangle([ox + tx - 16, oy + ty - 16, ox + tx + 16, oy + ty + 16], radius=6, fill=white)

    # 14: Reset / Refresh
    ox, oy = cell_origin(14)
    d.arc([ox + 52, oy + 52, ox + 204, oy + 204], 35, 315, fill=white, width=24)
    d.polygon([(ox + 192, oy + 44), (ox + 216, oy + 104), (ox + 154, oy + 94)], fill=white)

    # 15: Close X
    ox, oy = cell_origin(15)
    d.line([(ox + 64, oy + 64), (ox + 192, oy + 192)], fill=white, width=26)
    d.line([(ox + 192, oy + 64), (ox + 64, oy + 192)], fill=white, width=26)

    return hi.resize((512, 128), Image.Resampling.LANCZOS)


def format_c_array(name: str, data: bytes) -> str:
    lines = [f"static const unsigned char {name}[{len(data)}] = {{"]
    for i in range(0, len(data), 16):
        chunk = ", ".join(f"0x{b:02X}" for b in data[i : i + 16])
        lines.append(f"\t{chunk},")
    lines.append("};")
    return "\n".join(lines)


def main():
    chrome = bake_panel_chrome()
    gold, cyan = bake_banners()
    icons = bake_icon_atlas()

    assets = [
        ("g_social_panel_chrome", chrome),
        ("g_social_banner_gold", gold),
        ("g_social_banner_cyan", cyan),
        ("g_social_icon_atlas", icons),
    ]

    parts = [
        "#ifndef FABER_SOCIAL_UI_DATA_H",
        "#define FABER_SOCIAL_UI_DATA_H",
        "",
        "/* Auto-generated by tools/bake_social_ui_assets.py — DO NOT EDIT BY HAND */",
        "#define SOCIAL_PANEL_CHROME_W 256",
        "#define SOCIAL_PANEL_CHROME_H 256",
        "#define SOCIAL_BANNER_W 256",
        "#define SOCIAL_BANNER_H 64",
        "#define SOCIAL_ICON_ATLAS_W 512",
        "#define SOCIAL_ICON_ATLAS_H 128",
        "#define SOCIAL_ICON_CELL_SIZE 64",
        "#define SOCIAL_ICON_COLS 8",
        "#define SOCIAL_ICON_ROWS 2",
        "",
    ]

    for name, img in assets:
        raw_argb = rgba_image_to_argb_bytes(img)
        comp = zlib.compress(raw_argb, level=9)
        parts.append(f"#define {name.upper()}_RAW_SIZE {len(raw_argb)}")
        parts.append(f"#define {name.upper()}_Z_SIZE {len(comp)}")
        parts.append(format_c_array(f"{name}_z", comp))
        parts.append("")
        print(f"{name}: {img.size[0]}x{img.size[1]} raw={len(raw_argb)} z={len(comp)}")

    parts.append("#endif /* FABER_SOCIAL_UI_DATA_H */")
    with open(OUT_HEADER, "w", encoding="utf-8") as f:
        f.write("\n".join(parts) + "\n")
    print(f"Wrote {OUT_HEADER}")


if __name__ == "__main__":
    main()
