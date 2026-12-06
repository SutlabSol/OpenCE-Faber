#!/usr/bin/env python3
"""Generate crisp Halo CE Forge radial wheel and category icon PNG assets."""

from __future__ import annotations

import math
from pathlib import Path
from PIL import Image, ImageDraw, ImageFilter, ImageFont

ROOT = Path(__file__).resolve().parent.parent
OUT_DIR = ROOT / "port" / "forge" / "assets" / "ui" / "radial"
FONT_BOLD = ROOT / "port" / "assets" / "fonts" / "Overpass-750.ttf"
FONT_HEAVY = ROOT / "port" / "assets" / "fonts" / "Overpass-900.ttf"

CATEGORIES_11 = [
    ("weapons", "WEAPONS"),
    ("equipment", "EQUIPMENT"),
    ("vehicles", "VEHICLES"),
    ("bipeds", "BIPEDS"),
    ("scenery", "SCENERY"),
    ("doors", "DOORS"),
    ("lights", "LIGHTS"),
    ("spawns", "SPAWNS"),
    ("objectives", "OBJECTIVES"),
    ("ai_squads", "AI SQUADS"),
    ("firefight", "FIREFIGHT"),
]
CATEGORIES_9 = [c for c in CATEGORIES_11 if c[0] not in ("bipeds", "ai_squads")]


def _load_font(path: Path, size: int) -> ImageFont.FreeTypeFont:
    if path.exists():
        return ImageFont.truetype(str(path), size=size)
    return ImageFont.load_default()


def _render_icon_shape(slug: str, draw: ImageDraw.ImageDraw, s: float, fill, outline=None, w: int = 0) -> None:
    """Draw normalized [0..1] vector geometry scaled by `s` for a Forge category."""

    def pt(x: float, y: float) -> tuple[float, float]:
        return (x * s, y * s)

    def poly(pts: list[tuple[float, float]], f=fill, ol=outline, ow=w) -> None:
        p = [pt(x, y) for x, y in pts]
        draw.polygon(p, fill=f)
        if ol and ow > 0:
            draw.line(p + [p[0]], fill=ol, width=ow, joint="curve")

    def rect(x0: float, y0: float, x1: float, y1: float, r: float = 0.0, f=fill) -> None:
        if r > 0:
            draw.rounded_rectangle([x0 * s, y0 * s, x1 * s, y1 * s], radius=r * s, fill=f)
        else:
            draw.rectangle([x0 * s, y0 * s, x1 * s, y1 * s], fill=f)

    if slug == "weapons":
        # Halo CE MA5B Assault Rifle silhouette (clean angled profile)
        poly([
            (0.14, 0.44), (0.33, 0.40), (0.38, 0.31), (0.64, 0.31),
            (0.69, 0.37), (0.87, 0.37), (0.87, 0.43), (0.74, 0.44),
            (0.71, 0.50), (0.58, 0.50), (0.52, 0.67), (0.43, 0.65),
            (0.47, 0.51), (0.36, 0.52), (0.31, 0.68), (0.22, 0.66),
            (0.25, 0.52), (0.14, 0.55),
        ])
        # Barrel shroud detail
        rect(0.73, 0.45, 0.82, 0.49, f=fill)

    elif slug == "equipment":
        # UNSC Health / Equipment Pack with recessed cross cutout illusion
        rect(0.18, 0.24, 0.82, 0.78, r=0.07)
        # Top handle arch
        draw.rounded_rectangle([0.36 * s, 0.14 * s, 0.64 * s, 0.28 * s], radius=0.04 * s, outline=fill, width=max(2, int(0.055 * s)))
        # Inner emblem frame
        cut = (8, 30, 56, 220) if fill[3] > 200 and fill[0] > 100 else (0, 0, 0, 0)
        draw.rectangle([0.44 * s, 0.36 * s, 0.56 * s, 0.66 * s], fill=cut)
        draw.rectangle([0.34 * s, 0.45 * s, 0.66 * s, 0.57 * s], fill=cut)

    elif slug == "vehicles":
        # Halo CE Warthog side silhouette
        poly([
            (0.11, 0.55), (0.16, 0.42), (0.35, 0.39), (0.47, 0.26),
            (0.66, 0.26), (0.70, 0.40), (0.88, 0.44), (0.91, 0.55),
            (0.84, 0.59), (0.79, 0.50), (0.67, 0.50), (0.62, 0.59),
            (0.39, 0.59), (0.34, 0.50), (0.22, 0.50), (0.17, 0.59),
        ])
        # Turret gun barrel on rear bed
        poly([(0.20, 0.39), (0.24, 0.22), (0.36, 0.20), (0.36, 0.25), (0.27, 0.26), (0.26, 0.39)])
        # Front and rear tires
        for cx in (0.28, 0.73):
            r_out = 0.125 * s
            cy = 0.64 * s
            draw.ellipse([cx * s - r_out, cy - r_out, cx * s + r_out, cy + r_out], fill=fill)
            r_in = 0.052 * s
            draw.ellipse([cx * s - r_in, cy - r_in, cx * s + r_in, cy + r_in], fill=(8, 30, 56, 210))

    elif slug == "bipeds":
        # Spartan Mark V helmet icon
        poly([
            (0.29, 0.36), (0.35, 0.19), (0.50, 0.15), (0.65, 0.19), (0.71, 0.36),
            (0.75, 0.54), (0.67, 0.72), (0.56, 0.79), (0.44, 0.79), (0.33, 0.72),
            (0.25, 0.54),
        ])
        # Visor brow peak & bright visor band
        visor_cut = (12, 42, 78, 225) if fill[0] > 100 else (0, 0, 0, 0)
        poly([
            (0.32, 0.41), (0.50, 0.37), (0.68, 0.41),
            (0.65, 0.55), (0.50, 0.52), (0.35, 0.55),
        ], f=visor_cut)
        # Chin / neck collar
        poly([(0.34, 0.80), (0.66, 0.80), (0.76, 0.90), (0.24, 0.90)])

    elif slug == "scenery":
        # Forerunner pylon / isometric crate monolith
        poly([(0.20, 0.84), (0.26, 0.22), (0.42, 0.14), (0.58, 0.14), (0.74, 0.22), (0.80, 0.84)])
        cut = (8, 30, 56, 220) if fill[0] > 100 else (0, 0, 0, 0)
        poly([(0.44, 0.26), (0.56, 0.26), (0.59, 0.72), (0.41, 0.72)], f=cut)
        rect(0.14, 0.82, 0.86, 0.90, r=0.02)

    elif slug == "doors":
        # Blast door gate frame with angled chevrons
        poly([(0.16, 0.86), (0.16, 0.22), (0.28, 0.14), (0.72, 0.14), (0.84, 0.22), (0.84, 0.86)])
        cut = (8, 30, 56, 230) if fill[0] > 100 else (0, 0, 0, 0)
        poly([(0.28, 0.86), (0.28, 0.30), (0.36, 0.24), (0.64, 0.24), (0.72, 0.30), (0.72, 0.86)], f=cut)
        # Split door leaves with gap
        rect(0.32, 0.32, 0.48, 0.82)
        rect(0.52, 0.32, 0.68, 0.82)

    elif slug == "lights":
        # Beacon bulb + crisp radial rays
        cx, cy = 0.50, 0.46
        r = 0.175 * s
        draw.ellipse([cx * s - r, cy * s - r, cx * s + r, cy * s + r], fill=fill)
        rect(0.41, 0.65, 0.59, 0.74, r=0.02)
        rect(0.43, 0.76, 0.57, 0.83, r=0.02)
        lw = max(2, int(0.055 * s))
        for deg in (-90, -45, 0, 45, 135, 180, 225):
            rad = math.radians(deg)
            p0 = ((cx + 0.25 * math.cos(rad)) * s, (cy + 0.25 * math.sin(rad)) * s)
            p1 = ((cx + 0.37 * math.cos(rad)) * s, (cy + 0.37 * math.sin(rad)) * s)
            draw.line([p0, p1], fill=fill, width=lw)

    elif slug == "spawns":
        # Spawn pad ellipse + upward beacon chevron
        draw.ellipse([0.16 * s, 0.66 * s, 0.84 * s, 0.88 * s], outline=fill, width=max(3, int(0.065 * s)))
        draw.ellipse([0.34 * s, 0.73 * s, 0.66 * s, 0.81 * s], fill=fill)
        # Upward arrow / chevron
        poly([(0.50, 0.14), (0.74, 0.40), (0.61, 0.40), (0.61, 0.64), (0.39, 0.64), (0.39, 0.40), (0.26, 0.40)])

    elif slug == "objectives":
        # Halo CTF Flag on stand
        rect(0.24, 0.16, 0.32, 0.86, r=0.02)
        rect(0.16, 0.82, 0.40, 0.90, r=0.02)
        poly([(0.32, 0.18), (0.84, 0.26), (0.72, 0.40), (0.84, 0.54), (0.32, 0.50)])

    elif slug == "ai_squads":
        # Double tactical squad chevrons + central target pip
        poly([(0.50, 0.14), (0.82, 0.40), (0.73, 0.49), (0.50, 0.30), (0.27, 0.49), (0.18, 0.40)])
        poly([(0.50, 0.38), (0.82, 0.64), (0.73, 0.73), (0.50, 0.54), (0.27, 0.73), (0.18, 0.64)])
        rect(0.41, 0.72, 0.59, 0.88, r=0.04)

    elif slug == "firefight":
        # Tactical ODST/Firefight Shield Crest with crossed target reticle
        poly([
            (0.20, 0.18), (0.50, 0.12), (0.80, 0.18),
            (0.82, 0.54), (0.68, 0.76), (0.50, 0.88),
            (0.32, 0.76), (0.18, 0.54),
        ])
        cut = (8, 30, 56, 225) if fill[0] > 100 else (0, 0, 0, 0)
        draw.ellipse([0.34 * s, 0.32 * s, 0.66 * s, 0.64 * s], fill=cut)
        draw.ellipse([0.41 * s, 0.39 * s, 0.59 * s, 0.57 * s], fill=fill)
        rect(0.47, 0.24, 0.53, 0.36, f=fill)
        rect(0.47, 0.60, 0.53, 0.74, f=fill)
        rect(0.26, 0.45, 0.38, 0.51, f=fill)
        rect(0.62, 0.45, 0.74, 0.51, f=fill)


def generate_icon(slug: str) -> Image.Image:
    ss = 512
    img = Image.new("RGBA", (ss, ss), (0, 0, 0, 0))
    # Layer 1: dark cyan halo glow under silhouette
    glow = Image.new("RGBA", (ss, ss), (0, 0, 0, 0))
    gd = ImageDraw.Draw(glow)
    _render_icon_shape(slug, gd, float(ss), fill=(52, 178, 255, 165))
    glow = glow.filter(ImageFilter.GaussianBlur(radius=14))
    img = Image.alpha_composite(img, glow)

    # Layer 2: deep navy drop shadow for crisp readability
    shad = Image.new("RGBA", (ss, ss), (0, 0, 0, 0))
    sd = ImageDraw.Draw(shad)
    _render_icon_shape(slug, sd, float(ss), fill=(4, 16, 36, 220))
    shad_off = Image.new("RGBA", (ss, ss), (0, 0, 0, 0))
    shad_off.paste(shad, (0, 10))
    img = Image.alpha_composite(img, shad_off)

    # Layer 3: crisp icy-cyan foreground silhouette
    fg = Image.new("RGBA", (ss, ss), (0, 0, 0, 0))
    fd = ImageDraw.Draw(fg)
    _render_icon_shape(slug, fd, float(ss), fill=(198, 240, 255, 255))
    img = Image.alpha_composite(img, fg)

    return img.resize((128, 128), Image.Resampling.LANCZOS)


def _draw_sector_arc_label(
    canvas: Image.Image,
    label: str,
    center_deg: float,
    sector_span_deg: float,
    r_text: float,
    font: ImageFont.FreeTypeFont,
    color: tuple[int, int, int, int],
    outline_color: tuple[int, int, int, int],
) -> None:
    """Render curved text upright along circular radius `r_text` around canvas center."""
    cx = canvas.width * 0.5
    cy = canvas.height * 0.5
    dummy = Image.new("RGBA", (64, 64), (0, 0, 0, 0))
    dd = ImageDraw.Draw(dummy)

    advances: list[float] = []
    for ch in label:
        adv = dd.textlength(ch, font=font)
        advances.append(max(adv, 8.0) + 1.8)
    total_px = sum(advances)
    max_arc_px = math.radians(sector_span_deg * 0.80) * r_text
    scale = min(1.0, max_arc_px / max(1.0, total_px))
    advances = [a * scale for a in advances]
    total_px *= scale

    norm_center = ((center_deg + 180.0) % 360.0) - 180.0
    bottom_half = math.sin(math.radians(norm_center)) > 0.18

    total_rad = total_px / r_text
    cursor = -total_rad * 0.5 if not bottom_half else +total_rad * 0.5

    for ch, adv in zip(label, advances):
        dtheta = adv / r_text
        theta = (math.radians(norm_center) + cursor + dtheta * 0.5) if not bottom_half else (math.radians(norm_center) + cursor - dtheta * 0.5)
        theta_deg = math.degrees(theta)
        pillow_rot = (90.0 - theta_deg) if bottom_half else -(theta_deg + 90.0)

        gx = cx + r_text * math.cos(theta)
        gy = cy + r_text * math.sin(theta)

        patch_sz = int(font.size * 2.2)
        patch = Image.new("RGBA", (patch_sz, patch_sz), (0, 0, 0, 0))
        pd = ImageDraw.Draw(patch)
        px = patch_sz * 0.5
        py = patch_sz * 0.5
        for ox, oy in ((-2, 0), (2, 0), (0, -2), (0, 2), (-1, -1), (1, 1)):
            pd.text((px + ox, py + oy), ch, font=font, fill=outline_color, anchor="mm")
        pd.text((px, py), ch, font=font, fill=color, anchor="mm")

        if abs(scale - 1.0) > 0.04:
            new_w = max(4, int(patch_sz * scale))
            patch = patch.resize((new_w, patch_sz), Image.Resampling.LANCZOS)
        rot_patch = patch.rotate(pillow_rot, resample=Image.Resampling.BICUBIC, expand=True)
        canvas.alpha_composite(rot_patch, (int(round(gx - rot_patch.width * 0.5)), int(round(gy - rot_patch.height * 0.5))))

        cursor += dtheta if not bottom_half else -dtheta


def _annular_sector_poly(cx: float, cy: float, r0: float, r1: float, a0_deg: float, a1_deg: float, steps: int = 28) -> list[tuple[float, float]]:
    pts: list[tuple[float, float]] = []
    for i in range(steps + 1):
        a = math.radians(a0_deg + (a1_deg - a0_deg) * (i / steps))
        pts.append((cx + r1 * math.cos(a), cy + r1 * math.sin(a)))
    for i in range(steps, -1, -1):
        a = math.radians(a0_deg + (a1_deg - a0_deg) * (i / steps))
        pts.append((cx + r0 * math.cos(a), cy + r0 * math.sin(a)))
    return pts


def generate_ring_and_wedges(categories: list[tuple[str, str]], prefix: str) -> None:
    ss = 1024
    half = ss * 0.5
    n = len(categories)
    span = 360.0 / n
    r_in = ss * 0.165
    r_label_in = ss * 0.365
    r_out = ss * 0.478
    r_text = ss * 0.422
    font = _load_font(FONT_BOLD if FONT_BOLD.exists() else FONT_HEAVY, 30 if n <= 8 else 26)

    ring = Image.new("RGBA", (ss, ss), (0, 0, 0, 0))
    rd = ImageDraw.Draw(ring)

    # Outer dark navy translucent ring & inner hub backdrop
    rd.ellipse([half - r_out, half - r_out, half + r_out, half + r_out], fill=(5, 22, 46, 222))
    # Clear slightly deeper center hub
    rd.ellipse([half - r_in, half - r_in, half + r_in, half + r_in], fill=(3, 14, 30, 236))
    # Subtle outer label band tint
    for idx in range(n):
        a0 = -90.0 + (idx - 0.5) * span
        a1 = a0 + span
        rd.polygon(_annular_sector_poly(half, half, r_label_in, r_out, a0, a1), fill=(8, 34, 68, 228))

    # Concentric Halo CE cyan rings
    for r, col, w in (
        (r_out, (90, 198, 255, 240), 5),
        (r_out - 6, (22, 92, 152, 200), 3),
        (r_label_in, (62, 166, 232, 180), 3),
        (r_in, (110, 212, 255, 235), 4),
    ):
        rd.ellipse([half - r, half - r, half + r, half + r], outline=col, width=w)

    # Radial divider lines
    for idx in range(n):
        ang = math.radians(-90.0 + (idx - 0.5) * span)
        p0 = (half + r_in * math.cos(ang), half + r_in * math.sin(ang))
        p1 = (half + r_out * math.cos(ang), half + r_out * math.sin(ang))
        rd.line([p0, p1], fill=(76, 188, 255, 165), width=3)

    # Upright curved outer-arc labels
    for idx, (_slug, label) in enumerate(categories):
        center_deg = -90.0 + idx * span
        _draw_sector_arc_label(
            ring,
            label,
            center_deg,
            span,
            r_text,
            font,
            color=(194, 236, 255, 245),
            outline_color=(2, 12, 26, 230),
        )

    ring.resize((512, 512), Image.Resampling.LANCZOS).save(OUT_DIR / f"radial_ring_{prefix}.png", optimize=True)

    # Active glowing sector wedges
    for idx, (_slug, label) in enumerate(categories):
        wedge = Image.new("RGBA", (ss, ss), (0, 0, 0, 0))
        wd = ImageDraw.Draw(wedge)
        a0 = -90.0 + (idx - 0.5) * span
        a1 = a0 + span
        wd.polygon(_annular_sector_poly(half, half, r_in + 2, r_out - 2, a0, a1), fill=(36, 146, 238, 175))
        wd.polygon(_annular_sector_poly(half, half, r_label_in, r_out - 2, a0, a1), fill=(52, 178, 255, 205))
        # Luminous arc rim & side borders
        pts_outer = [
            (half + (r_out - 2) * math.cos(math.radians(a0 + (a1 - a0) * t / 28)),
             half + (r_out - 2) * math.sin(math.radians(a0 + (a1 - a0) * t / 28)))
            for t in range(29)
        ]
        wd.line(pts_outer, fill=(224, 249, 255, 255), width=7)
        for edge in (a0, a1):
            rad = math.radians(edge)
            wd.line(
                [(half + r_in * math.cos(rad), half + r_in * math.sin(rad)),
                 (half + r_out * math.cos(rad), half + r_out * math.sin(rad))],
                fill=(185, 242, 255, 245),
                width=4,
            )
        _draw_sector_arc_label(
            wedge,
            label,
            -90.0 + idx * span,
            span,
            r_text,
            font,
            color=(255, 255, 255, 255),
            outline_color=(4, 24, 52, 250),
        )
        wedge.resize((512, 512), Image.Resampling.LANCZOS).save(OUT_DIR / f"radial_wedge_{prefix}_{idx}.png", optimize=True)


def main() -> None:
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    for slug, _label in CATEGORIES_11:
        generate_icon(slug).save(OUT_DIR / f"icon_{slug}.png", optimize=True)
    generate_ring_and_wedges(CATEGORIES_9, "9")
    generate_ring_and_wedges(CATEGORIES_11, "11")
    print(f"Generated {len(list(OUT_DIR.glob('*.png')))} radial PNGs in {OUT_DIR}")


if __name__ == "__main__":
    main()
