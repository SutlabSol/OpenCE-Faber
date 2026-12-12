#!/usr/bin/env python3
"""Generate Option B holographic skull ON/OFF & 256x256 HD variants.

Keeps existing sleek holographic skulls in port/assets/menus/ce/port/skulls/icons__0..42.png
intact as the OFF base, and builds:
  - icons_on__0..39.png  (96x96  RGBA: energized holo aura + glowing lit eyes)
  - large__0..39.png     (256x256 RGBA: crisp HD OFF)
  - large_on__0..39.png  (256x256 RGBA: crisp HD ON with glowing lit eyes)
"""

from __future__ import annotations

from pathlib import Path
from PIL import Image, ImageDraw, ImageFilter

ROOT = Path(__file__).resolve().parent.parent
SKULLS_DIR = ROOT / "port/assets/menus/ce/port/skulls"

# Exact eye centers in 96x96 coordinates + glow color RGB
# None = no eye sockets (e.g. stitched Blind, Flood Outbreak)
EYE_CANON = ((30.7, 59.1), (64.6, 59.0))
COLOR_CYAN = (64, 210, 255)
COLOR_RED = (255, 64, 72)
COLOR_GREEN = (32, 255, 136)
COLOR_GOLD = (255, 210, 64)

SKULL_SPECIALS = {
    0: {"eyes": ((30.4, 58.3), (64.6, 58.3)), "eye_rgb": COLOR_RED, "aura_rgb": COLOR_CYAN, "recolor_existing": True},
    3: {"eyes": ((31.5, 51.0), (61.5, 51.0)), "eye_rgb": COLOR_CYAN, "aura_rgb": COLOR_CYAN},
    5: {"eyes": (), "eye_rgb": COLOR_CYAN, "aura_rgb": COLOR_CYAN},
    10: {"eyes": ((30.0, 57.9), (65.3, 58.0)), "eye_rgb": COLOR_GREEN, "aura_rgb": COLOR_CYAN, "recolor_existing": True},
    11: {"eyes": ((64.6, 59.0),), "eye_rgb": COLOR_CYAN, "aura_rgb": COLOR_CYAN},
    17: {"eyes": EYE_CANON, "eye_rgb": COLOR_RED, "aura_rgb": COLOR_RED},
    27: {"eyes": ((58.5, 39.5),), "eye_rgb": (110, 240, 255), "aura_rgb": COLOR_CYAN, "orb_r": 0.11},
    29: {"eyes": EYE_CANON, "eye_rgb": COLOR_GOLD, "aura_rgb": COLOR_GOLD},
}


def build_hd_off(src96: Image.Image, size: int) -> Image.Image:
    im = src96.convert("RGBA")
    if size != im.width:
        im = im.resize((size, size), Image.LANCZOS)
        # Subtle edge-crisp unsharp mask on upscale only
        im = im.filter(ImageFilter.UnsharpMask(radius=1.2, percent=110, threshold=3))
    return im


def build_on_variant(src96: Image.Image, size: int, idx: int) -> Image.Image:
    base = build_hd_off(src96, size)
    spec = SKULL_SPECIALS.get(idx, {})
    aura_rgb = spec.get("aura_rgb", COLOR_CYAN)
    eye_rgb = spec.get("eye_rgb", COLOR_CYAN)
    eyes = spec.get("eyes", EYE_CANON)
    scale = size / 96.0

    r, g, b, a = base.split()
    glow_mask = a.filter(ImageFilter.GaussianBlur(radius=max(1.5, size * 0.036)))
    aura = Image.new("RGBA", (size, size), (*aura_rgb, 0))
    aura.putalpha(glow_mask.point(lambda v: int(min(255, v * 0.90))))

    # Energize body brightness & holographic alpha solidity
    on_r = r.point(lambda v: int(min(255, v * 1.18 + 16)))
    on_g = g.point(lambda v: int(min(255, v * 1.18 + 20)))
    on_b = b.point(lambda v: int(min(255, v * 1.12 + 18)))
    on_a = a.point(lambda v: int(min(255, v * 1.45 if v > 8 else v)))
    body = Image.merge("RGBA", (on_r, on_g, on_b, on_a))

    out = Image.alpha_composite(aura, body)

    if eyes:
        bloom = Image.new("RGBA", (size, size), (0, 0, 0, 0))
        bd = ImageDraw.Draw(bloom)
        orb_scale = spec.get("orb_r", 0.088)
        for ex, ey in eyes:
            px, py = ex * scale, ey * scale
            ro = size * orb_scale
            ry = ro if "orb_r" in spec else ro * 0.82
            bd.ellipse([px - ro, py - ry, px + ro, py + ry], fill=(*eye_rgb, 210))
        bloom = bloom.filter(ImageFilter.GaussianBlur(radius=max(1.2, size * 0.030)))

        core = Image.new("RGBA", (size, size), (0, 0, 0, 0))
        cd = ImageDraw.Draw(core)
        for ex, ey in eyes:
            px, py = ex * scale, ey * scale
            rm = size * (orb_scale * 0.48)
            ri = size * (orb_scale * 0.24)
            ry_m = rm if "orb_r" in spec else rm * 0.78
            ry_i = ri if "orb_r" in spec else ri * 0.78
            mid_col = (
                min(255, (eye_rgb[0] + 255) // 2),
                min(255, (eye_rgb[1] + 255) // 2),
                min(255, (eye_rgb[2] + 255) // 2),
                240,
            )
            cd.ellipse([px - rm, py - ry_m, px + rm, py + ry_m], fill=mid_col)
            cd.ellipse([px - ri, py - ry_i, px + ri, py + ry_i], fill=(255, 255, 255, 255))
        core = core.filter(ImageFilter.GaussianBlur(radius=max(0.5, size * 0.008)))

        out = Image.alpha_composite(out, bloom)
        out = Image.alpha_composite(out, core)

    return out


def main() -> None:
    for idx in range(40):
        src_p = SKULLS_DIR / f"icons__{idx}.png"
        if not src_p.is_file():
            raise FileNotFoundError(f"Missing base skull bitmap: {src_p}")
        with Image.open(src_p) as src_im:
            icons_on = build_on_variant(src_im, 96, idx)
            large_off = build_hd_off(src_im, 256)
            large_on = build_on_variant(src_im, 256, idx)

            icons_on.save(SKULLS_DIR / f"icons_on__{idx}.png", optimize=True)
            large_off.save(SKULLS_DIR / f"large__{idx}.png", optimize=True)
            large_on.save(SKULLS_DIR / f"large_on__{idx}.png", optimize=True)

    print("Generated 40 icons_on (96x96), 40 large (256x256), and 40 large_on (256x256) skull bitmaps.")


if __name__ == "__main__":
    main()
