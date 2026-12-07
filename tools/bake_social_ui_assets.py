#!/usr/bin/env python3
"""
Bake FaberCE Social & Chat UI assets directly from the official Halo CE / Forge Mode
menu PNG textures in port/assets/menus/ce/ into port/assets/social/ reference PNGs
and port/linux/game/faber_social_ui_data.h as zlib-compressed D3DFMT_A8R8G8B8 textures.

Outputs:
  - g_social_panel_header_z    (256x256 A8R8G8B8) : 9-slice Forge Objectives Box (with dark header + cyan divider)
  - g_social_panel_plain_z     (256x256 A8R8G8B8) : 9-slice Forge Pause/Objectives Box (headerless navy gradient)
  - g_social_drawer_right_z    (256x256 A8R8G8B8) : 9-slice flush-right Objectives Drawer (left rounded, flush right)
  - g_social_side_tab_normal_z (64x256  A8R8G8B8) : 3-slice vertical Forge side-tab frame 0 (left rounded, flush right)
  - g_social_side_tab_focus_z  (64x256  A8R8G8B8) : 3-slice vertical Forge side-tab frame 1 (left rounded, flush right)
  - g_social_pill_normal_z     (256x64  A8R8G8B8) : 3-slice option_bkds_sm frame 0 (normal pill/tab/input bar)
  - g_social_pill_active_z     (256x64  A8R8G8B8) : 3-slice option_bkds_sm frame 1 (active/focused pill/tab/input)
  - g_social_btn_normal_z      (256x64  A8R8G8B8) : 3-slice text_button_background frame 0 (normal button)
  - g_social_btn_focus_z       (256x64  A8R8G8B8) : 3-slice text_button_background frame 1 (focused button)
  - g_social_icon_atlas_z      (512x128 A8R8G8B8) : 8x2 (64x64) crisp vector social/service-record icon atlas
"""

import math
import os
import zlib
from PIL import Image, ImageDraw

REPO_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
CE_MENU_DIR = os.path.join(REPO_ROOT, "port", "assets", "menus", "ce")
SRC_DIR = os.path.join(REPO_ROOT, "port", "assets", "social")
OUT_HEADER = os.path.join(REPO_ROOT, "port", "linux", "game", "faber_social_ui_data.h")


def rgba_image_to_argb_bytes(img: Image.Image) -> bytes:
    """Convert RGBA PIL image into little-endian uint32 D3DFMT_A8R8G8B8 buffer."""
    rgba = img.convert("RGBA")
    raw = rgba.tobytes()
    out = bytearray(len(raw))
    for i in range(0, len(raw), 4):
        r, g, b, a = raw[i], raw[i + 1], raw[i + 2], raw[i + 3]
        out[i] = b
        out[i + 1] = g
        out[i + 2] = r
        out[i + 3] = a
    return bytes(out)


def _assemble_9slice_box(left_img: Image.Image, center_img: Image.Image, right_img: Image.Image,
                        top_src_h: int, top_dst_h: int, body_y0: int, body_y1: int,
                        bot_y0: int, bot_y1: int, bot_dst_h: int) -> Image.Image:
    """Assemble a 256x256 9-slice Forge panel from left (64px), tiled center (16px), right (64px)."""
    canvas = Image.new("RGBA", (256, 256), (0, 0, 0, 0))
    cap_dst_w = 32
    mid_dst_w = 192
    body_dst_h = 256 - top_dst_h - bot_dst_h

    def slice_strip(src_y0: int, src_y1: int, dst_y: int, dst_h: int):
        lc = left_img.crop((0, src_y0, left_img.width, src_y1)).resize((cap_dst_w, dst_h), Image.Resampling.LANCZOS)
        rc = right_img.crop((0, src_y0, right_img.width, src_y1)).resize((cap_dst_w, dst_h), Image.Resampling.LANCZOS)
        cc_tile = center_img.crop((0, src_y0, center_img.width, src_y1))
        # Tile center horizontally and resize to (mid_dst_w, dst_h)
        tiled = Image.new("RGBA", (mid_dst_w * 2, cc_tile.height))
        for x in range(0, tiled.width, cc_tile.width):
            tiled.paste(cc_tile, (x, 0))
        mc = tiled.resize((mid_dst_w, dst_h), Image.Resampling.LANCZOS)
        canvas.paste(lc, (0, dst_y))
        canvas.paste(mc, (cap_dst_w, dst_y))
        canvas.paste(rc, (cap_dst_w + mid_dst_w, dst_y))

    # Top slice (1:1 aspect-preserving scaled corners)
    slice_strip(0, top_src_h, 0, top_dst_h)
    # Seamless middle gradient body slice
    slice_strip(body_y0, body_y1, top_dst_h, body_dst_h)
    # Bottom rounded corners slice (from objectives bottom so no black footer line appears)
    slice_strip(bot_y0, bot_y1, top_dst_h + body_dst_h, bot_dst_h)
    return canvas


def bake_forge_panels():
    """Build both headered Objectives Box and headerless Pause/Objectives Box from CE Forge PNGs."""
    obj_l = Image.open(os.path.join(CE_MENU_DIR, "port", "pause", "objectives_left__1.png")).convert("RGBA")
    obj_c = Image.open(os.path.join(CE_MENU_DIR, "port", "pause", "objectives_center__1.png")).convert("RGBA")
    obj_r = Image.open(os.path.join(CE_MENU_DIR, "port", "pause", "objectives_right__1.png")).convert("RGBA")
    pau_l = Image.open(os.path.join(CE_MENU_DIR, "port", "pause", "pausebox_left__1.png")).convert("RGBA")
    pau_c = Image.open(os.path.join(CE_MENU_DIR, "port", "pause", "pausebox_center__1.png")).convert("RGBA")
    pau_r = Image.open(os.path.join(CE_MENU_DIR, "port", "pause", "pausebox_right__1.png")).convert("RGBA")

    # Headered panel: top header 0..120 -> 60px, body 128..840 -> 168px, bottom 844..900 -> 28px
    panel_header = _assemble_9slice_box(
        obj_l, obj_c, obj_r,
        top_src_h=120, top_dst_h=60,
        body_y0=128, body_y1=840,
        bot_y0=844, bot_y1=900, bot_dst_h=28,
    )

    # Headerless panel: pausebox rounded top 0..56 -> 28px + objectives clean gradient body + objectives bottom
    panel_plain = _assemble_9slice_box(
        obj_l, obj_c, obj_r,
        top_src_h=56, top_dst_h=28,
        body_y0=128, body_y1=840,
        bot_y0=844, bot_y1=900, bot_dst_h=28,
    )
    # Replace top 28px strip with pausebox rounded blue cap (headerless top corners)
    top_plain = _assemble_9slice_box(
        pau_l, pau_c, pau_r,
        top_src_h=56, top_dst_h=28,
        body_y0=56, body_y1=800,
        bot_y0=844, bot_y1=900, bot_dst_h=28,
    )
    panel_plain.paste(top_plain.crop((0, 0, 256, 28)), (0, 0))
    return panel_header, panel_plain


def bake_forge_drawer_right() -> Image.Image:
    """Build 256x256 flush-right 9-slice Objectives Drawer (left rounded, no right border)."""
    obj_l = Image.open(os.path.join(CE_MENU_DIR, "port", "pause", "objectives_left__1.png")).convert("RGBA")
    obj_c = Image.open(os.path.join(CE_MENU_DIR, "port", "pause", "objectives_center__1.png")).convert("RGBA")
    canvas = Image.new("RGBA", (256, 256), (0, 0, 0, 0))
    cap_dst_w = 32
    mid_dst_w = 256 - cap_dst_w

    def slice_strip(src_y0: int, src_y1: int, dst_y: int, dst_h: int):
        lc = obj_l.crop((0, src_y0, obj_l.width, src_y1)).resize((cap_dst_w, dst_h), Image.Resampling.LANCZOS)
        cc_tile = obj_c.crop((0, src_y0, obj_c.width, src_y1))
        tiled = Image.new("RGBA", (mid_dst_w * 2, cc_tile.height))
        for x in range(0, tiled.width, cc_tile.width):
            tiled.paste(cc_tile, (x, 0))
        mc = tiled.resize((mid_dst_w, dst_h), Image.Resampling.LANCZOS)
        canvas.paste(lc, (0, dst_y))
        canvas.paste(mc, (cap_dst_w, dst_y))

    slice_strip(0, 120, 0, 60)
    slice_strip(128, 840, 60, 168)
    slice_strip(844, 900, 228, 28)
    return canvas


def bake_forge_side_tabs():
    """Build 64x256 vertical 3-slice side-tabs (left rounded, flush right) from text_button_background."""
    def make_tab(rel_path: str) -> Image.Image:
        src = Image.open(os.path.join(CE_MENU_DIR, rel_path)).convert("RGBA")
        cropped = src.crop((0, 0, src.width, 89))
        rot = cropped.transpose(Image.Transpose.ROTATE_90)  # (89, 512)
        out = Image.new("RGBA", (rot.width, rot.height), (0, 0, 0, 0))
        split_x = 45
        out.paste(rot.crop((0, 0, split_x, rot.height)), (0, 0))
        flat_strip = rot.crop((44, 0, 47, rot.height)).resize((rot.width - split_x, rot.height), Image.Resampling.LANCZOS)
        out.paste(flat_strip, (split_x, 0))
        return out.resize((64, 256), Image.Resampling.LANCZOS)

    side_tab_normal = make_tab(os.path.join("shell", "bitmaps", "text_button_background__0.png"))
    side_tab_focus = make_tab(os.path.join("shell", "bitmaps", "text_button_background__1.png"))
    return side_tab_normal, side_tab_focus


def bake_forge_pills_and_buttons():
    """Extract crisp 256x64 3-slice pill bars & action buttons directly from CE menu bitmaps."""
    def crop_bar(rel_path: str, crop_h: int) -> Image.Image:
        src = Image.open(os.path.join(CE_MENU_DIR, rel_path)).convert("RGBA")
        # Crop strictly to active vertical region and resize to 256x64 keeping aligned cap geometry
        cropped = src.crop((0, 0, src.width, crop_h))
        # Preserve sharp left/right 28-32px caps and smooth center stretch into 256x64
        return cropped.resize((256, 64), Image.Resampling.LANCZOS)

    pill_normal = crop_bar(os.path.join("shell", "bitmaps", "option_bkds_sm__0.png"), 112)
    pill_active = crop_bar(os.path.join("shell", "bitmaps", "option_bkds_sm__1.png"), 112)
    btn_normal = crop_bar(os.path.join("shell", "bitmaps", "text_button_background__0.png"), 89)
    btn_focus = crop_bar(os.path.join("shell", "bitmaps", "text_button_background__1.png"), 89)
    return pill_normal, pill_active, btn_normal, btn_focus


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
        ang = k * math.pi / 4.0
        tx = int(128 + math.cos(ang) * 82)
        ty = int(128 + math.sin(ang) * 82)
        d.rounded_rectangle([ox + tx - 16, oy + ty - 16, ox + tx + 16, oy + ty + 16], radius=6, fill=white)

    # 14: Reset / Refresh
    ox, oy = cell_origin(14)
    d.arc([ox + 52, oy + 52, ox + 204, oy + 204], 35, 315, fill=white, width=24)
    d.polygon([(ox + 192, oy + 44), (ox + 216, oy + 104), (ox + 154, oy + 94)], fill=white)

    # 15: Close X (matches Halo CE arrow/close crisp vector)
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
    os.makedirs(SRC_DIR, exist_ok=True)
    panel_header, panel_plain = bake_forge_panels()
    drawer_right = bake_forge_drawer_right()
    side_tab_normal, side_tab_focus = bake_forge_side_tabs()
    pill_normal, pill_active, btn_normal, btn_focus = bake_forge_pills_and_buttons()
    icons = bake_icon_atlas()

    assets = [
        ("g_social_panel_header", "social_forge_panel_header.png", panel_header),
        ("g_social_panel_plain", "social_forge_panel_plain.png", panel_plain),
        ("g_social_drawer_right", "social_forge_drawer_right.png", drawer_right),
        ("g_social_side_tab_normal", "social_forge_side_tab_normal.png", side_tab_normal),
        ("g_social_side_tab_focus", "social_forge_side_tab_focus.png", side_tab_focus),
        ("g_social_pill_normal", "social_forge_pill_normal.png", pill_normal),
        ("g_social_pill_active", "social_forge_pill_active.png", pill_active),
        ("g_social_btn_normal", "social_forge_btn_normal.png", btn_normal),
        ("g_social_btn_focus", "social_forge_btn_focus.png", btn_focus),
        ("g_social_icon_atlas", None, icons),
    ]

    for _, png_name, img in assets:
        if png_name:
            out_png = os.path.join(SRC_DIR, png_name)
            img.save(out_png)
            print(f"Saved {out_png} ({img.size[0]}x{img.size[1]})")

    parts = [
        "#ifndef FABER_SOCIAL_UI_DATA_H",
        "#define FABER_SOCIAL_UI_DATA_H",
        "",
        "/* Auto-generated by tools/bake_social_ui_assets.py from CE Forge menu PNGs — DO NOT EDIT BY HAND */",
        "#define SOCIAL_PANEL_W 256",
        "#define SOCIAL_PANEL_H 256",
        "#define SOCIAL_SIDE_TAB_W 64",
        "#define SOCIAL_SIDE_TAB_H 256",
        "#define SOCIAL_BAR_W 256",
        "#define SOCIAL_BAR_H 64",
        "#define SOCIAL_ICON_ATLAS_W 512",
        "#define SOCIAL_ICON_ATLAS_H 128",
        "#define SOCIAL_ICON_CELL_SIZE 64",
        "#define SOCIAL_ICON_COLS 8",
        "#define SOCIAL_ICON_ROWS 2",
        "",
    ]

    for name, _, img in assets:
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
