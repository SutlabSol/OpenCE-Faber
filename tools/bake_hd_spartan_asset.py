#!/usr/bin/env python3
"""
Bake the high-resolution Halo: CE Mark V Spartan menu sprite into
port/linux/game/hd_spartan_data.h as a power-of-two (256x512 or 512x1024)
two-layer zlib asset:
  1. base_rgba  (4 B/px: R, G, B, A) - non-armor parts (gold visor, MA5B + ammo,
     charcoal undersuit, pouches, boots) in full color, with armor pixels stored
     as neutral dark-metal ambient luminance.
  2. armor_mask (2 B/px: armor_alpha, armor_luma) - runtime-tintable armor plate
     coverage and metallic specular/diffuse luminance.

Re-run whenever port/assets/profile/hd_spartan_mk5_source.jpg changes.
"""

import colorsys
import shutil
import zlib
from collections import deque
from pathlib import Path

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
SRC_PATH = ROOT / "port" / "assets" / "profile" / "hd_spartan_mk5_source.jpg"
OUT_HEADER = ROOT / "port" / "linux" / "game" / "hd_spartan_data.h"

TARGET_W = 512
TARGET_H = 1024


def flood_fill_black_bg(rgb: np.ndarray, threshold: int = 7) -> np.ndarray:
    h, w, _ = rgb.shape
    lum = rgb.max(axis=2)
    bg = np.zeros((h, w), dtype=bool)
    q = deque()

    for x in range(w):
        if lum[0, x] < threshold:
            bg[0, x] = True
            q.append((0, x))
        if lum[h - 1, x] < threshold:
            bg[h - 1, x] = True
            q.append((h - 1, x))
    for y in range(h):
        if lum[y, 0] < threshold:
            bg[y, 0] = True
            q.append((y, 0))
        if lum[y, w - 1] < threshold:
            bg[y, w - 1] = True
            q.append((y, w - 1))

    while q:
        y, x = q.popleft()
        for ny, nx in ((y - 1, x), (y + 1, x), (y, x - 1), (y, x + 1)):
            if 0 <= ny < h and 0 <= nx < w and not bg[ny, nx] and lum[ny, nx] < threshold:
                bg[ny, nx] = True
                q.append((ny, nx))

    fg = ~bg
    # Seal dark leather waist belt and tactical ammo pouches (lum 8..17) so no see-through holes occur
    y_top, y_bot = int(h * 0.34), int(h * 0.56)
    cx0_lim, cx1_lim = int(w * 0.34), int(w * 0.66)
    for y in range(y_top, y_bot):
        xs = np.where(fg[y])[0]
        if len(xs) >= 2:
            cx0 = max(int(xs[0]), cx0_lim)
            cx1 = min(int(xs[-1]), cx1_lim)
            if cx1 > cx0:
                fg[y, cx0 : cx1 + 1] = True

    # Two iterations of 3x3 morphological close across waist band to seal micro-cracks
    band_y0, band_y1 = int(h * 0.30), int(h * 0.60)
    for _ in range(2):
        dil = fg | np.roll(fg, 1, 0) | np.roll(fg, -1, 0) | np.roll(fg, 1, 1) | np.roll(fg, -1, 1)
        ero = dil & np.roll(dil, 1, 0) & np.roll(dil, -1, 0) & np.roll(dil, 1, 1) & np.roll(dil, -1, 1)
        fg[band_y0:band_y1, :] = ero[band_y0:band_y1, :]

    bg = ~fg
    alpha = np.where(bg, 0, 255).astype(np.uint8)
    edge = fg & (
        np.roll(bg, 1, 0) | np.roll(bg, -1, 0) | np.roll(bg, 1, 1) | np.roll(bg, -1, 1)
    )
    alpha = np.where(
        edge & (lum < 24),
        np.clip((lum.astype(np.int32) - 5) * 12, 60, 255).astype(np.uint8),
        alpha,
    )
    return alpha


def build_asset(target_w: int = TARGET_W, target_h: int = TARGET_H):
    im = Image.open(SRC_PATH).convert("RGB")
    src = np.array(im)
    alpha_full = flood_fill_black_bg(src)
    # Gently lift crushed near-black belt leather detail inside solid foreground
    src_lum = src.max(axis=2)
    lift_mask = (alpha_full == 255) & (src_lum < 20)
    if np.any(lift_mask):
        src = src.copy()
        for ch in range(3):
            src[:, :, ch] = np.where(
                lift_mask,
                np.clip(src[:, :, ch].astype(np.int32) + 10, 0, 255).astype(np.uint8),
                src[:, :, ch],
            )
    ys, xs = np.where(alpha_full > 12)
    y0, y1 = int(ys.min()), int(ys.max()) + 1
    x0, x1 = int(xs.min()), int(xs.max()) + 1

    rgba_full = np.dstack([src, alpha_full])
    crop = Image.fromarray(rgba_full[y0:y1, x0:x1], "RGBA")

    # Fit centered inside target_w x target_h with small safe margin
    pad_w = int(target_w * 0.94)
    pad_h = int(target_h * 0.96)
    scale = min(pad_w / crop.width, pad_h / crop.height)
    new_w = max(1, int(round(crop.width * scale)))
    new_h = max(1, int(round(crop.height * scale)))
    resized = crop.resize((new_w, new_h), Image.LANCZOS)

    canvas = Image.new("RGBA", (target_w, target_h), (0, 0, 0, 0))
    canvas.paste(resized, ((target_w - new_w) // 2, (target_h - new_h) // 2))

    arr = np.array(canvas, dtype=np.uint8)
    rgb_f = arr[:, :, :3].astype(np.float32) / 255.0
    a = arr[:, :, 3]

    r = rgb_f[:, :, 0]
    g = rgb_f[:, :, 1]
    b = rgb_f[:, :, 2]

    mx = np.maximum(np.maximum(r, g), b)
    mn = np.minimum(np.minimum(r, g), b)
    df = mx - mn
    sat = np.where(mx > 1e-4, df / mx, 0.0)

    # Vectorized hue in degrees [0..360)
    hue = np.zeros_like(mx)
    nz = df > 1e-5
    mr = nz & (mx == r)
    mg = nz & (mx == g)
    mb = nz & (mx == b)
    hue[mr] = (60.0 * ((g[mr] - b[mr]) / df[mr])) % 360.0
    hue[mg] = (60.0 * ((b[mg] - r[mg]) / df[mg] + 2.0)) % 360.0
    hue[mb] = (60.0 * ((r[mb] - g[mb]) / df[mb] + 4.0)) % 360.0

    # Painted armor is magenta-pink: hue around 285..360 or 0..18, excluding gold visor (~25..75) and cyan ammo (~150..235)
    # Soft hue weight around [275..360] U [0..22]
    in_hue = np.zeros_like(hue)
    in_hue = np.where((hue >= 285.0) | (hue <= 14.0), 1.0, in_hue)
    in_hue = np.where((hue > 268.0) & (hue < 285.0), (hue - 268.0) / 17.0, in_hue)
    in_hue = np.where((hue > 14.0) & (hue < 24.0), (24.0 - hue) / 10.0, in_hue)

    # Saturation weight: armor plates have sat >= 0.16; charcoal techsuit/rifle has low sat
    sat_w = np.clip((sat - 0.12) / 0.14, 0.0, 1.0)
    val_w = np.clip((mx - 0.08) / 0.10, 0.0, 1.0)
    armor_w = np.clip(in_hue * sat_w * val_w, 0.0, 1.0)
    armor_w = np.where(a > 10, armor_w, 0.0)

    # Perceived luminance of painted pink armor normalized cleanly into 0..255
    # On studio pink (#FF56B9), mx tracks lit intensity best (R ~0.82 at brightest, G ~0.35),
    # weighted mix keeps battle wear & bright specular ridges intact.
    raw_luma = np.clip(0.55 * mx + 0.45 * (0.299 * r + 0.587 * g + 0.114 * b), 0.0, 1.0)
    # Stretch slightly so mid-bright armor reaches ~0.78 and highlights reach 1.0
    armor_luma = np.clip(raw_luma / 0.78, 0.0, 1.0)

    # Base layer: keep non-armor pixels intact; for armor pixels store neutral dark ambient grey scaled cleanly
    ambient = np.clip(raw_luma * 48.0, 0.0, 64.0)
    base_rgba = arr.copy().astype(np.float32)
    for c in range(3):
        base_rgba[:, :, c] = base_rgba[:, :, c] * (1.0 - armor_w) + ambient * armor_w
    base_rgba = np.clip(np.round(base_rgba), 0, 255).astype(np.uint8)

    armor_mask = np.zeros((target_h, target_w, 2), dtype=np.uint8)
    armor_mask[:, :, 0] = np.clip(np.round(armor_w * 255.0), 0, 255).astype(np.uint8)
    armor_mask[:, :, 1] = np.clip(np.round(armor_luma * 255.0), 0, 255).astype(np.uint8)

    return base_rgba, armor_mask


def format_u8_array(name: str, data: bytes) -> str:
    lines = [f"static unsigned char const {name}[{len(data)}] = {{"]
    for i in range(0, len(data), 16):
        chunk = data[i : i + 16]
        lines.append("    " + ", ".join(f"0x{b:02X}u" for b in chunk) + ",")
    lines.append("};")
    return "\n".join(lines)


def main():
    tw, th = TARGET_W, TARGET_H
    base_rgba, armor_mask = build_asset(tw, th)
    raw_base = base_rgba.tobytes()
    raw_armor = armor_mask.tobytes()
    comp_base = zlib.compress(raw_base, level=9)
    comp_armor = zlib.compress(raw_armor, level=9)
    total_comp = len(comp_base) + len(comp_armor)
    print(f"{tw}x{th}: base comp={len(comp_base)} B (raw {len(raw_base)} B), armor comp={len(comp_armor)} B (raw {len(raw_armor)} B), total={total_comp} B")

    if total_comp > 800000:
        tw, th = 256, 512
        base_rgba, armor_mask = build_asset(tw, th)
        raw_base = base_rgba.tobytes()
        raw_armor = armor_mask.tobytes()
        comp_base = zlib.compress(raw_base, level=9)
        comp_armor = zlib.compress(raw_armor, level=9)
        print(f"Fallback {tw}x{th}: total={len(comp_base)+len(comp_armor)} B")

    header = [
        "/* Auto-generated High-Resolution Mark V Spartan Menu Asset */",
        "/* Generated by tools/bake_hd_spartan_asset.py - DO NOT EDIT BY HAND */",
        "#ifndef HD_SPARTAN_DATA_H",
        "#define HD_SPARTAN_DATA_H",
        "",
        '#include "mcc_emblem_nameplate_data.h"',
        "",
        f"#define HD_SPARTAN_W {tw}",
        f"#define HD_SPARTAN_H {th}",
        "",
        format_u8_array("s_hd_spartan_base_blob_data", comp_base),
        "",
        format_u8_array("s_hd_spartan_armor_blob_data", comp_armor),
        "",
        f"static struct mcc_compressed_blob const hd_spartan_base_blob = {{ s_hd_spartan_base_blob_data, {len(comp_base)}u, {len(raw_base)}u }};",
        f"static struct mcc_compressed_blob const hd_spartan_armor_blob = {{ s_hd_spartan_armor_blob_data, {len(comp_armor)}u, {len(raw_armor)}u }};",
        "",
        "#endif /* HD_SPARTAN_DATA_H */",
        "",
    ]
    OUT_HEADER.write_text("\n".join(header), encoding="utf-8")
    print(f"Wrote {OUT_HEADER}")


if __name__ == "__main__":
    main()
