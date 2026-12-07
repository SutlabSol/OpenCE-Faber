#!/usr/bin/env python3
"""
Bake FaberCE v2.21.0 Self-Contained Halo 3 + Halo 4 Multi-Layer Emblems (164 deduplicated foregrounds x 16 beveled backgrounds),
32-bit A8R8G8B8 External Country Flag Nameplates (60..83 -> 24 synced countries),
Website PNG Atlases (16x11 emblems_fg_atlas.png + emblems_bg_atlas.png) + Nameplate PNGs (halostats-web/),
and Embedded C Header Fallbacks (mcc_emblem_nameplate_data.h).

Sources:
- tools/assets/emblems_halo3_sheet.webp (47 unique Halo 3 emblems, deduplicated against Halo 4)
- tools/assets/emblems_halo4_sheet.webp (all 117 multi-layer Halo 4 emblems)
Preserves existing mcc_nameplate_art[16], event nameplates 56..59, and mcc_weapon_mask[10].
"""

import base64
from collections import deque
import http.server
import json
import os
import re
import socketserver
import struct
import subprocess
import threading
import zlib
from pathlib import Path

import numpy as np
from PIL import Image, ImageFilter

ROOT = Path(__file__).resolve().parent.parent
HALOSTATS_WEB = ROOT.parent / "halostats-web"
EDGE_PATH = Path(r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe")

H3_SHEET_PATH = ROOT / "tools" / "assets" / "emblems_halo3_sheet.webp"
H4_SHEET_PATH = ROOT / "tools" / "assets" / "emblems_halo4_sheet.webp"
OUT_HEADER = ROOT / "port" / "linux" / "game" / "mcc_emblem_nameplate_data.h"
OUT_NP_DIR = ROOT / "Faber_data" / "cosmetics" / "nameplates"
OUT_WEB_NP_DIR = HALOSTATS_WEB / "nameplates"

# Canonical 24-Country Table (np_60..np_83) — MUST match firefight_stats.c, menu_functions.c, & app.js 1:1
COUNTRY_FLAG_DEFS = [
    ("au", "Australia"),
    ("nz", "New Zealand"),
    ("us", "United States"),
    ("uk", "United Kingdom"),
    ("ca", "Canada"),
    ("jp", "Japan"),
    ("de", "Germany"),
    ("fr", "France"),
    ("br", "Brazil"),
    ("mx", "Mexico"),
    ("se", "Sweden"),
    ("kr", "South Korea"),
    ("ie", "Ireland"),
    ("sc", "Scotland"),
    ("es", "Spain"),
    ("it", "Italy"),
    ("nl", "Netherlands"),
    ("pl", "Poland"),
    ("no", "Norway"),
    ("fi", "Finland"),
    ("ar", "Argentina"),
    ("cl", "Chile"),
    ("ph", "Philippines"),
    ("za", "South Africa"),
]

# Crisp Union Jack helper at (x=0, y=0, w=220, h=76) for AU/NZ cantons
def _union_jack(w=220, h=76):
    return (
        f'<g clip-path="url(#uj_clip)">'
        f'<defs><clipPath id="uj_clip"><rect width="{w}" height="{h}"/></clipPath></defs>'
        f'<rect width="{w}" height="{h}" fill="#012169"/>'
        f'<path d="M0,0 L{w},{h} M{w},0 L0,{h}" stroke="#FFF" stroke-width="15"/>'
        f'<path d="M0,0 L{w},{h} M{w},0 L0,{h}" stroke="#C8102E" stroke-width="7.5"/>'
        f'<path d="M{w/2},0 V{h} M0,{h/2} H{w}" stroke="#FFF" stroke-width="24"/>'
        f'<path d="M{w/2},0 V{h} M0,{h/2} H{w}" stroke="#C8102E" stroke-width="14"/>'
        f'</g>'
    )

def _star_points(cx, cy, r_out, r_in, n=5):
    import math
    pts = []
    for i in range(n * 2):
        ang = -math.pi / 2 + i * math.pi / n
        r = r_out if (i % 2 == 0) else r_in
        pts.append(f"{cx + r * math.cos(ang):.1f},{cy + r * math.sin(ang):.1f}")
    return " ".join(pts)

COUNTRY_FLAG_SVGS = [
    # 60: Australia
    (
        '<rect width="512" height="128" fill="#012169"/>'
        + _union_jack(216, 74) +
        f'<polygon points="{_star_points(108, 100, 14, 6, 7)}" fill="#FFF"/>'
        f'<polygon points="{_star_points(378, 24, 8.5, 3.8, 7)}" fill="#FFF"/>'
        f'<polygon points="{_star_points(432, 52, 8.5, 3.8, 7)}" fill="#FFF"/>'
        f'<polygon points="{_star_points(336, 56, 8.5, 3.8, 7)}" fill="#FFF"/>'
        f'<polygon points="{_star_points(382, 102, 9.5, 4.2, 7)}" fill="#FFF"/>'
        f'<polygon points="{_star_points(408, 74, 5.5, 2.6, 5)}" fill="#FFF"/>'
    ),
    # 61: New Zealand
    (
        '<rect width="512" height="128" fill="#012169"/>'
        + _union_jack(216, 74) +
        f'<polygon points="{_star_points(382, 23, 8.5, 3.4, 5)}" fill="#C8102E" stroke="#FFF" stroke-width="2"/>'
        f'<polygon points="{_star_points(434, 52, 8.5, 3.4, 5)}" fill="#C8102E" stroke="#FFF" stroke-width="2"/>'
        f'<polygon points="{_star_points(338, 56, 8.5, 3.4, 5)}" fill="#C8102E" stroke="#FFF" stroke-width="2"/>'
        f'<polygon points="{_star_points(382, 103, 9.5, 3.8, 5)}" fill="#C8102E" stroke="#FFF" stroke-width="2"/>'
    ),
    # 62: United States
    (
        '<rect width="512" height="128" fill="#B22234"/>'
        '<g fill="#FFF">'
        '<rect y="9.8" width="512" height="9.8"/><rect y="29.5" width="512" height="9.8"/>'
        '<rect y="49.2" width="512" height="9.8"/><rect y="68.9" width="512" height="9.8"/>'
        '<rect y="88.6" width="512" height="9.8"/><rect y="108.3" width="512" height="9.8"/>'
        '</g><rect width="212" height="69" fill="#3C3B6E"/><g fill="#FFF">'
        + "".join(
            f'<polygon points="{_star_points(20 + c * 31 + (15 if r % 2 else 0), 11 + r * 11.5, 4.2, 1.7, 5)}"/>'
            for r in range(5) for c in range(6 if r % 2 == 0 else 5)
        )
        + "</g>"
    ),
    # 63: United Kingdom
    (
        '<rect width="512" height="128" fill="#012169"/>'
        '<path d="M0,0 L512,128 M512,0 L0,128" stroke="#FFF" stroke-width="26"/>'
        '<path d="M0,0 L512,128 M512,0 L0,128" stroke="#C8102E" stroke-width="13"/>'
        '<path d="M256,0 V128 M0,64 H512" stroke="#FFF" stroke-width="38"/>'
        '<path d="M256,0 V128 M0,64 H512" stroke="#C8102E" stroke-width="22"/>'
    ),
    # 64: Canada
    (
        '<rect width="512" height="128" fill="#FFFFFF"/>'
        '<rect width="128" height="128" fill="#D80621"/>'
        '<rect x="384" width="128" height="128" fill="#D80621"/>'
        '<path d="M256,14 L264,34 L276,30 L270,54 L288,44 L286,56 L300,59 L288,72 L292,82 '
        'L268,78 L269,92 L259,90 L259,114 H253 V90 L243,92 L244,78 L220,82 L224,72 '
        'L212,59 L226,56 L224,44 L242,54 L236,30 L248,34 Z" fill="#D80621"/>'
    ),
    # 65: Japan
    '<rect width="512" height="128" fill="#F4F6FA"/><circle cx="300" cy="64" r="39" fill="#BC002D"/>',
    # 66: Germany
    '<rect width="512" height="43" fill="#111115"/><rect y="43" width="512" height="43" fill="#DD0000"/><rect y="86" width="512" height="42" fill="#FFCE00"/>',
    # 67: France
    '<rect width="171" height="128" fill="#002395"/><rect x="171" width="170" height="128" fill="#F4F6FA"/><rect x="341" width="171" height="128" fill="#ED2939"/>',
    # 68: Brazil
    (
        '<rect width="512" height="128" fill="#009B3A"/>'
        '<polygon points="320,10 462,64 320,118 178,64" fill="#FEDF00"/>'
        '<circle cx="320" cy="64" r="31" fill="#002776"/>'
        '<path d="M289,58 Q322,47 351,71" fill="none" stroke="#FFF" stroke-width="5.5"/>'
        '<g fill="#FFF"><circle cx="306" cy="72" r="1.8"/><circle cx="320" cy="78" r="1.8"/><circle cx="332" cy="70" r="1.8"/></g>'
    ),
    # 69: Mexico
    (
        '<rect width="171" height="128" fill="#006847"/><rect x="171" width="170" height="128" fill="#F5F7FA"/>'
        '<rect x="341" width="171" height="128" fill="#CE1126"/>'
        '<circle cx="256" cy="64" r="22" fill="#8C5A2B" stroke="#C59B38" stroke-width="3"/>'
        '<path d="M244,68 Q256,52 268,68" fill="none" stroke="#1B6B3A" stroke-width="4" stroke-linecap="round"/>'
    ),
    # 70: Sweden
    '<rect width="512" height="128" fill="#006AA7"/><rect x="200" width="28" height="128" fill="#FECC00"/><rect y="50" width="512" height="28" fill="#FECC00"/>',
    # 71: South Korea
    (
        '<rect width="512" height="128" fill="#F4F7FC"/>'
        '<circle cx="310" cy="64" r="32" fill="#CD2E3A"/>'
        '<path d="M278,64 A32,32 0 0,0 342,64 A16,16 0 0,0 310,64 A16,16 0 0,1 278,64 Z" fill="#0047A0"/>'
        '<g stroke="#111" stroke-width="4">'
        '<line x1="252" y1="26" x2="268" y2="42"/><line x1="245" y1="33" x2="261" y2="49"/><line x1="238" y1="40" x2="254" y2="56"/>'
        '<line x1="352" y1="42" x2="368" y2="26"/><line x1="359" y1="49" x2="375" y2="33"/>'
        '<line x1="252" y1="102" x2="268" y2="86"/><line x1="238" y1="88" x2="254" y2="72"/>'
        '<line x1="352" y1="86" x2="368" y2="102"/><line x1="366" y1="72" x2="382" y2="88"/>'
        '</g>'
    ),
    # 72: Ireland
    '<rect width="171" height="128" fill="#169B62"/><rect x="171" width="170" height="128" fill="#FFFFFF"/><rect x="341" width="171" height="128" fill="#FF883E"/>',
    # 73: Scotland
    '<rect width="512" height="128" fill="#005EB8"/><path d="M0,0 L512,128 M512,0 L0,128" stroke="#FFFFFF" stroke-width="26"/>',
    # 74: Spain
    (
        '<rect width="512" height="32" fill="#AA151B"/><rect y="32" width="512" height="64" fill="#F1BF00"/><rect y="96" width="512" height="32" fill="#AA151B"/>'
        '<rect x="205" y="42" width="32" height="40" rx="5" fill="#AA151B" stroke="#C59B27" stroke-width="3"/>'
        '<rect x="214" y="34" width="14" height="7" fill="#C59B27"/>'
    ),
    # 75: Italy
    '<rect width="171" height="128" fill="#009246"/><rect x="171" width="170" height="128" fill="#F4F6FA"/><rect x="341" width="171" height="128" fill="#CE2B37"/>',
    # 76: Netherlands
    '<rect width="512" height="43" fill="#AE1C28"/><rect y="43" width="512" height="43" fill="#F4F6FA"/><rect y="86" width="512" height="42" fill="#21468B"/>',
    # 77: Poland
    '<rect width="512" height="64" fill="#F4F6FA"/><rect y="64" width="512" height="64" fill="#DC143C"/>',
    # 78: Norway
    '<rect width="512" height="128" fill="#BA0C2F"/><rect x="184" width="44" height="128" fill="#FFF"/><rect y="42" width="512" height="44" fill="#FFF"/><rect x="195" width="22" height="128" fill="#00205B"/><rect y="53" width="512" height="22" fill="#00205B"/>',
    # 79: Finland
    '<rect width="512" height="128" fill="#F4F6FA"/><rect x="188" width="42" height="128" fill="#003580"/><rect y="43" width="512" height="42" fill="#003580"/>',
    # 80: Argentina
    (
        '<rect width="512" height="43" fill="#74ACDF"/><rect y="43" width="512" height="42" fill="#FFFFFF"/><rect y="85" width="512" height="43" fill="#74ACDF"/>'
        f'<polygon points="{_star_points(300, 64, 18, 11, 12)}" fill="#F6B40E" stroke="#85340A" stroke-width="1.5"/>'
        '<circle cx="300" cy="64" r="9" fill="#F6B40E"/>'
    ),
    # 81: Chile
    (
        '<rect width="512" height="64" fill="#FFFFFF"/><rect y="64" width="512" height="64" fill="#D52B1E"/>'
        '<rect width="160" height="64" fill="#0039A6"/>'
        f'<polygon points="{_star_points(80, 32, 18, 7.2, 5)}" fill="#FFFFFF"/>'
    ),
    # 82: Philippines
    (
        '<rect width="512" height="64" fill="#0038A8"/><rect y="64" width="512" height="64" fill="#CE1126"/>'
        '<polygon points="0,0 185,64 0,128" fill="#FFFFFF"/>'
        f'<polygon points="{_star_points(62, 64, 18, 10, 8)}" fill="#FCD116"/>'
        f'<polygon points="{_star_points(20, 20, 7, 3, 5)}" fill="#FCD116"/>'
        f'<polygon points="{_star_points(20, 108, 7, 3, 5)}" fill="#FCD116"/>'
        f'<polygon points="{_star_points(148, 64, 7, 3, 5)}" fill="#FCD116"/>'
    ),
    # 83: South Africa
    (
        '<rect width="512" height="64" fill="#E03C31"/><rect y="64" width="512" height="64" fill="#001489"/>'
        '<path d="M0,0 L190,46 H512 V82 H190 L0,128 Z" fill="#FFFFFF"/>'
        '<path d="M0,4 L182,50 H512 V78 H182 L0,124 Z" fill="#007749"/>'
        '<polygon points="0,12 135,64 0,116" fill="#FFB81C"/>'
        '<polygon points="0,22 108,64 0,106" fill="#000000"/>'
    ),
]

# 47 Unique Halo 3 Emblems (deduplicated against the 117 Halo 4 roster -> 17 duplicates removed)
# Format: (row, col, display_name)
HALO3_DEFS = [
    (0, 1, "Seventh Column"),
    (1, 1, "Marathon"),
    (0, 0, "Gas Mask"),
    (0, 2, "Bullseye"),
    (0, 3, "Surge"),
    (0, 5, "Da Bomb"),
    (0, 6, "Frown"),
    (1, 2, "Phoenix"),
    (1, 4, "Starburst"),
    (1, 5, "Sergeant"),
    (1, 6, "Smiley"),
    (1, 7, "Buzzsaw"),
    (2, 1, "Asterisk"),
    (2, 2, "Honeycomb"),
    (2, 3, "Tri-Junction"),
    (2, 4, "Demon Mask"),
    (2, 5, "Vortex"),
    (2, 6, "Double Chevron"),
    (3, 0, "Number 0"),
    (3, 1, "Number 1"),
    (3, 2, "Number 2"),
    (3, 3, "Number 3"),
    (3, 4, "Number 4"),
    (3, 5, "Number 5"),
    (3, 6, "Number 6"),
    (3, 7, "Number 7"),
    (4, 0, "Number 8"),
    (4, 1, "Number 9"),
    (4, 2, "Capsule"),
    (4, 3, "Inverted Triad"),
    (4, 4, "Club"),
    (4, 5, "Diamond"),
    (4, 6, "Crescent"),
    (5, 2, "Rebreather"),
    (5, 3, "Pinwheel"),
    (5, 4, "Hawk Swords"),
    (5, 5, "Heart"),
    (5, 6, "Kiss"),
    (5, 7, "Mark of Shame"),
    (6, 1, "Spade"),
    (6, 2, "Target Ring"),
    (6, 4, "Trident"),
    (7, 0, "Anvil"),
    (7, 1, "Plasma Grenade"),
    (7, 3, "Lightning"),
    (7, 4, "V-Wings"),
    (7, 6, "Military Star"),
]

# All 117 Authentic Multi-Layer Halo 4 Emblems (row-major 10 cols x 12 rows, row 11 has 7)
HALO4_DEFS = [
    # Row 0 (47..56)
    (0, 0, "Recruit"), (0, 1, "Tomcat"), (0, 2, "Triad"), (0, 3, "Bear Claw"), (0, 4, "Wasp"),
    (0, 5, "Campfire"), (0, 6, "Active Rooster"), (0, 7, "Cup of Death"), (0, 8, "Bulltrue"), (0, 9, "Leo"),
    # Row 1 (57..66)
    (1, 0, "Drone"), (1, 1, "Atomic"), (1, 2, "Grunt"), (1, 3, "Dog Tags"), (1, 4, "Yin Yang"),
    (1, 5, "No Camping"), (1, 6, "Radioactive"), (1, 7, "Crosshairs"), (1, 8, "Anchor"), (1, 9, "Runes"),
    # Row 2 (67..76)
    (2, 0, "Cone'd"), (2, 1, "Flaming Ninja"), (2, 2, "Stuck"), (2, 3, "Halt"), (2, 4, "Black Widow"),
    (2, 5, "Flaming Horns"), (2, 6, "Wolf"), (2, 7, "Valkyrie"), (2, 8, "Spartan Helmet"), (2, 9, "Pirate"),
    # Row 3 (77..86)
    (3, 0, "Snake"), (3, 1, "Headshot"), (3, 2, "Skull King"), (3, 3, "Spartan Swords"), (3, 4, "Horse"),
    (3, 5, "Crossed Swords"), (3, 6, "Helmet"), (3, 7, "Jolly Roger"), (3, 8, "Spartan League"), (3, 9, "Rank Up"),
    # Row 4 (87..96)
    (4, 0, "Wetworks"), (4, 1, "Stealth"), (4, 2, "Arrow on Target"), (4, 3, "Killer Bee"), (4, 4, "Operator"),
    (4, 5, "Winged"), (4, 6, "Anchored"), (4, 7, "Hog Tire"), (4, 8, "Pioneer"), (4, 9, "Arrowhead"),
    # Row 5 (97..106)
    (5, 0, "Compass"), (5, 1, "Missile"), (5, 2, "Pathfinder"), (5, 3, "Lens"), (5, 4, "Grid"),
    (5, 5, "Recon Bot"), (5, 6, "Engineer"), (5, 7, "Screw"), (5, 8, "Wrench"), (5, 9, "Network"),
    # Row 6 (107..116)
    (6, 0, "Rogue"), (6, 1, "Muzzled"), (6, 2, "Patch"), (6, 3, "Avian"), (6, 4, "Tracker"),
    (6, 5, "Planetary"), (6, 6, "The Trail"), (6, 7, "Celestial"), (6, 8, "Stalker"), (6, 9, "Foxed"),
    # Row 7 (117..126)
    (7, 0, "Evil Stare"), (7, 1, "The Eye"), (7, 2, "Mastery"), (7, 3, "Projectile"), (7, 4, "Energy"),
    (7, 5, "Hardlight"), (7, 6, "Splatter"), (7, 7, "Covenant"), (7, 8, "Promethean"), (7, 9, "Vehicular"),
    # Row 8 (127..136)
    (8, 0, "117"), (8, 1, "Ordnance"), (8, 2, "The Slayer"), (8, 3, "Kingslayer"), (8, 4, "Flag"),
    (8, 5, "Extracted"), (8, 6, "The Hill"), (8, 7, "Baller"), (8, 8, "Infected"), (8, 9, "Dominated"),
    # Row 9 (137..146)
    (9, 0, "On Your Shield"), (9, 1, "Raider"), (9, 2, "Raider Distort"), (9, 3, "Wiseguy"), (9, 4, "1K Club"),
    (9, 5, "LASO"), (9, 6, "Overachiever"), (9, 7, "ONI"), (9, 8, "Guilty"), (9, 9, "Flying Colors"),
    # Row 10 (147..156)
    (10, 0, "Corbulo"), (10, 1, "Prime"), (10, 2, "Unicorn"), (10, 3, "Falcon"), (10, 4, "Bonebreaker"),
    (10, 5, "Assassin"), (10, 6, "Bulletproof"), (10, 7, "Spartan"), (10, 8, "Mjolnir"), (10, 9, "Shark"),
    # Row 11 (157..163)
    (11, 0, "Manta Ray"), (11, 1, "Hyena"), (11, 2, "Panther"), (11, 3, "Eagle"), (11, 4, "Rhino"),
    (11, 5, "Tyrannosaur"), (11, 6, "Viper"),
]

ALL_EMBLEM_NAMES = [d[2] for d in HALO3_DEFS] + [d[2] for d in HALO4_DEFS]
assert len(ALL_EMBLEM_NAMES) == 164
assert len({n.lower() for n in ALL_EMBLEM_NAMES}) == 164, "Duplicate emblem name!"

# Keep empty list placeholder in HTML baker for compatibility (foregrounds now come straight from H3+H4 sheets)
VECTOR_EMBLEMS = []

# 16 Authentic Halo 3 Beveled Emblem Backgrounds (index 0 = None, 1..15 = metallic beveled plates)
def _bg_wrap(inner):
    return (
        '<svg width="256" height="256" viewBox="0 0 100 100" xmlns="http://www.w3.org/2000/svg">'
        '<defs><linearGradient id="bgMetal" x1="0" y1="0" x2="0" y2="1">'
        '<stop offset="0%" stop-color="#D8D8D8"/><stop offset="45%" stop-color="#9A9A9A"/>'
        '<stop offset="100%" stop-color="#606060"/></linearGradient></defs>'
        f'{inner}</svg>'
    )

BACKGROUND_SVGS = [
    None,  # 0: None
    # 1: Circle
    _bg_wrap('<circle cx="50" cy="50" r="45" fill="url(#bgMetal)" stroke="#FFFFFF" stroke-width="5"/>'),
    # 2: Shield
    _bg_wrap('<path d="M14,14 H86 V54 C86,74 50,90 50,90 C50,90 14,74 14,54 Z" fill="url(#bgMetal)" stroke="#FFFFFF" stroke-width="5"/>'),
    # 3: Diamond
    _bg_wrap('<polygon points="50,6 94,50 50,94 6,50" fill="url(#bgMetal)" stroke="#FFFFFF" stroke-width="5"/>'),
    # 4: Hexagon
    _bg_wrap('<polygon points="50,6 88,28 88,72 50,94 12,72 12,28" fill="url(#bgMetal)" stroke="#FFFFFF" stroke-width="5"/>'),
    # 5: Octagon
    _bg_wrap('<polygon points="32,8 68,8 92,32 92,68 68,92 32,92 8,68 8,32" fill="url(#bgMetal)" stroke="#FFFFFF" stroke-width="5"/>'),
    # 6: Cross (Maltese)
    _bg_wrap('<path d="M35,10 H65 L58,36 L90,35 V65 L64,58 L65,90 H35 L42,64 L10,65 V35 L36,42 Z" fill="url(#bgMetal)" stroke="#FFFFFF" stroke-width="4.5"/>'),
    # 7: Square
    _bg_wrap('<rect x="11" y="11" width="78" height="78" rx="9" fill="url(#bgMetal)" stroke="#FFFFFF" stroke-width="5"/>'),
    # 8: Star
    _bg_wrap(f'<polygon points="{_star_points(50, 50, 46, 21, 5)}" fill="url(#bgMetal)" stroke="#FFFFFF" stroke-width="4.5"/>'),
    # 9: Banner
    _bg_wrap('<path d="M16,10 H84 V88 L50,70 L16,88 Z" fill="url(#bgMetal)" stroke="#FFFFFF" stroke-width="5"/>'),
    # 10: Chevron
    _bg_wrap('<polygon points="10,16 50,42 90,16 90,60 50,88 10,60" fill="url(#bgMetal)" stroke="#FFFFFF" stroke-width="5"/>'),
    # 11: Oval / Split Bar
    _bg_wrap('<ellipse cx="50" cy="50" rx="45" ry="34" fill="url(#bgMetal)" stroke="#FFFFFF" stroke-width="5"/>'),
    # 12: Cog Gear
    _bg_wrap(
        '<circle cx="50" cy="50" r="35" fill="url(#bgMetal)" stroke="#FFFFFF" stroke-width="5"/>'
        '<g fill="#FFFFFF"><rect x="44" y="4" width="12" height="12" rx="2"/><rect x="44" y="84" width="12" height="12" rx="2"/>'
        '<rect x="4" y="44" width="12" height="12" rx="2"/><rect x="84" y="44" width="12" height="12" rx="2"/>'
        '<rect x="14" y="14" width="12" height="12" rx="2" transform="rotate(45 20 20)"/>'
        '<rect x="74" y="14" width="12" height="12" rx="2" transform="rotate(45 80 20)"/>'
        '<rect x="14" y="74" width="12" height="12" rx="2" transform="rotate(45 20 80)"/>'
        '<rect x="74" y="74" width="12" height="12" rx="2" transform="rotate(45 80 80)"/></g>'
    ),
    # 13: Winged Crest
    _bg_wrap('<path d="M6,26 L36,36 L50,18 L64,36 L94,26 L80,58 L50,84 L20,58 Z" fill="url(#bgMetal)" stroke="#FFFFFF" stroke-width="4.5"/>'),
    # 14: Forerunner Ring
    _bg_wrap('<circle cx="50" cy="50" r="44" fill="none" stroke="url(#bgMetal)" stroke-width="11"/><circle cx="50" cy="50" r="45" fill="none" stroke="#FFFFFF" stroke-width="3"/><circle cx="50" cy="50" r="37" fill="none" stroke="#FFFFFF" stroke-width="2.5"/>'),
    # 15: Mythic Laurel
    _bg_wrap(
        '<circle cx="50" cy="50" r="33" fill="url(#bgMetal)"/>'
        '<path d="M22,82 C8,62 9,26 30,14 M78,82 C92,62 91,26 70,14" fill="none" stroke="#FFFFFF" stroke-width="7.5" stroke-linecap="round"/>'
    ),
]


def load_existing_blobs_from_header():
    """Extract existing compressed byte blobs from mcc_emblem_nameplate_data.h to preserve Core/Prestige, Event, & Weapon assets."""
    text = OUT_HEADER.read_text(encoding="utf-8")
    preserved = {}
    for prefix, count in (("mcc_nameplate_art", 16), ("mcc_extra_nameplate_art", 4), ("mcc_weapon_mask", 10)):
        arr = []
        for idx in range(count):
            sym = f"s_{prefix}_blob_{idx}"
            m = re.search(rf"static unsigned char const {sym}\[\d+\]\s*=\s*\{{(.*?)\}};", text, re.S)
            if not m:
                raise RuntimeError(f"Could not find {sym} in {OUT_HEADER}")
            vals = [int(h, 16) for h in re.findall(r"0x([0-9A-Fa-f]+)u?", m.group(1))]
            arr.append(bytes(vals))
        preserved[prefix] = arr
    return preserved


def _pack_normalized_fg(cls_map, alpha_float):
    """Center non-empty fg pixels optically into 128x128 so emblems sit cleanly inside beveled backgrounds."""
    H, W = alpha_float.shape
    ys, xs = np.where(alpha_float > 0.14)
    if len(ys) == 0:
        raise ValueError("Empty emblem cell")
    y0, y1 = int(ys.min()), int(ys.max()) + 1
    x0, x1 = int(xs.min()), int(xs.max()) + 1
    bw, bh = x1 - x0, y1 - y0
    OUT = 128

    sub_a = alpha_float[y0:y1, x0:x1]
    sub_cls = cls_map[y0:y1, x0:x1]
    sy, sx = np.where(sub_a > 0.14)
    w_a = sub_a[sy, sx]
    com_x = float((sx * w_a).sum() / max(1e-6, w_a.sum()))
    com_y = float((sy * w_a).sum() / max(1e-6, w_a.sum()))
    bbox_cx = (bw - 1) * 0.5
    bbox_cy = (bh - 1) * 0.5
    opt_x = 0.72 * bbox_cx + 0.28 * com_x
    opt_y = 0.72 * bbox_cy + 0.28 * com_y

    rad99 = float(np.percentile(np.hypot(sx - opt_x, sy - opt_y), 99.0))
    scale = min(86.0 / max(bw, bh), 46.5 / max(rad99, 1.0))

    dst_w = max(1, int(round(bw * scale)))
    dst_h = max(1, int(round(bh * scale)))
    dst_x = int(round(OUT * 0.5 - opt_x * scale))
    dst_y = int(round(OUT * 0.5 - opt_y * scale))
    dst_x = max(14, min(OUT - 14 - dst_w, dst_x))
    dst_y = max(14, min(OUT - 14 - dst_h, dst_y))

    pri_m = Image.fromarray(((sub_cls == 1).astype(np.float32) * sub_a * 255.0).clip(0, 255).astype(np.uint8), "L")
    sec_m = Image.fromarray(((sub_cls == 2).astype(np.float32) * sub_a * 255.0).clip(0, 255).astype(np.uint8), "L")

    pri_r = np.array(pri_m.resize((dst_w, dst_h), Image.Resampling.LANCZOS), dtype=np.float32) / 255.0
    sec_r = np.array(sec_m.resize((dst_w, dst_h), Image.Resampling.LANCZOS), dtype=np.float32) / 255.0

    pri_canvas = np.zeros((OUT, OUT), dtype=np.float32)
    sec_canvas = np.zeros((OUT, OUT), dtype=np.float32)
    pri_canvas[dst_y : dst_y + dst_h, dst_x : dst_x + dst_w] = pri_r
    sec_canvas[dst_y : dst_y + dst_h, dst_x : dst_x + dst_w] = sec_r

    tot_a = np.clip(np.maximum(pri_canvas, sec_canvas) + 0.35 * np.minimum(pri_canvas, sec_canvas), 0.0, 1.0)
    active = tot_a > 0.10
    ys2, xs2 = np.where(active)
    cx = 0.5 * (float(xs2.min()) + float(xs2.max()))
    cy = 0.5 * (float(ys2.min()) + float(ys2.max()))

    packed = np.zeros((OUT, OUT, 2), dtype=np.uint8)
    y_idx = np.arange(OUT, dtype=np.float32)[:, None]
    bevel = np.clip(np.round(238.0 * (1.0 - (y_idx / (OUT - 1.0)) * 0.15)), 190, 250).astype(np.uint8)
    bevel_2d = np.broadcast_to(bevel, (OUT, OUT))

    cls_out = np.where(sec_canvas > pri_canvas, 2, 1).astype(np.uint8)
    a6 = np.clip(np.round(tot_a * 63.0), 1, 63).astype(np.uint8)

    packed[:, :, 0] = np.where(active, (cls_out << 6) | a6, 0)
    packed[:, :, 1] = np.where(active, bevel_2d, 0)
    return base64.b64encode(packed.tobytes()).decode("ascii"), cx, cy


def _connected_components_8(mask):
    H, W = mask.shape
    labels = np.zeros((H, W), dtype=np.int32)
    areas = [0]
    centroids = [(0.0, 0.0)]
    cur = 0
    for y in range(H):
        for x in range(W):
            if mask[y, x] and labels[y, x] == 0:
                cur += 1
                q = deque([(y, x)])
                labels[y, x] = cur
                cnt = 0
                sy = 0
                sx = 0
                while q:
                    cy, cx = q.popleft()
                    cnt += 1
                    sy += cy
                    sx += cx
                    for ny in range(max(0, cy - 1), min(H, cy + 2)):
                        for nx in range(max(0, cx - 1), min(W, cx + 2)):
                            if mask[ny, nx] and labels[ny, nx] == 0:
                                labels[ny, nx] = cur
                                q.append((ny, nx))
                areas.append(cnt)
                centroids.append((sx / cnt, sy / cnt))
    return labels, areas, centroids


def bake_halo3_emblems():
    im = Image.open(H3_SHEET_PATH).convert("L")
    arr_full = np.array(im, dtype=np.uint8)
    row_y3 = [(0, 62), (63, 123), (123, 187), (187, 244), (244, 306), (306, 371), (371, 433), (433, 496)]
    dark_full = arr_full < 180

    # Derive exact per-row 8 column ranges, splitting the 3 touching col-3/col-4 pairs at their minimum ink valley
    row_col_boxes = []
    for r, (ry0, ry1) in enumerate(row_y3):
        col_p = dark_full[ry0:ry1].sum(axis=0)
        blobs = []
        in_b = False
        ax = 0
        for x in range(len(col_p)):
            if col_p[x] > 0 and not in_b:
                in_b = True
                ax = x
            elif col_p[x] == 0 and in_b:
                in_b = False
                if x - ax >= 8:
                    blobs.append((ax, x))
        if in_b and len(col_p) - ax >= 8:
            blobs.append((ax, len(col_p)))

        split_blobs = []
        for bx0, bx1 in blobs:
            if bx1 - bx0 > 90:
                mid = (bx0 + bx1) // 2
                seam = mid - 12 + int(np.argmin(col_p[mid - 12 : mid + 13]))
                split_blobs.append((bx0, seam))
                split_blobs.append((seam + 1, bx1))
            else:
                split_blobs.append((bx0, bx1))
        assert len(split_blobs) == 8, f"Expected 8 Halo 3 col blobs in row {r}, got {len(split_blobs)}: {split_blobs}"
        row_col_boxes.append(split_blobs)

    enclosed_prefer = {
        "Gas Mask", "Phoenix", "Sergeant", "Smiley", "Frown", "Honeycomb", "Capsule",
        "Pinwheel", "Heart", "Kiss", "Rebreather", "Surge", "Spade", "Club", "Diamond",
        "Military Star",
    } | {f"Number {d}" for d in range(10)}

    out_b64, out_stats = [], []
    for idx, (r, c, name) in enumerate(HALO3_DEFS):
        y0, y1 = row_y3[r]
        x0, x1 = row_col_boxes[r][c]
        crop = arr_full[y0:y1, x0:x1]
        # Clean stray specks < 5px while keeping intact cell shape
        dark = crop < 200
        labels, areas, _ = _connected_components_8(dark)
        keep_mask = np.zeros_like(dark)
        for cid in range(1, len(areas)):
            if areas[cid] >= 5:
                keep_mask |= (labels == cid)
        clean_gray = np.where(keep_mask, crop, 255).astype(np.uint8)
        # Pad 3px pure white margin around cell before high-res sharpen + upscale
        padded = np.pad(clean_gray, 3, mode="constant", constant_values=255)
        ph, pw = padded.shape
        up_img = Image.fromarray(padded, "L").resize((pw * 6, ph * 6), Image.Resampling.LANCZOS)
        up_img = up_img.filter(ImageFilter.UnsharpMask(radius=1.8, percent=150, threshold=2))
        up = np.array(up_img, dtype=np.float32)

        fg_alpha = 1.0 / (1.0 + np.exp((up - 154.0) / 14.0))
        fg_alpha = np.where(fg_alpha < 0.04, 0.0, np.where(fg_alpha > 0.96, 1.0, fg_alpha)).astype(np.float32)
        solid = up < 154.0

        S_h, S_w = solid.shape
        pad_s = np.zeros((S_h + 8, S_w + 8), dtype=bool)
        pad_s[4:-4, 4:-4] = solid

        cls_map = np.zeros(solid.shape, dtype=np.uint8)
        cls_map[solid] = 1

        use_enclosed = name in enclosed_prefer
        assigned_sec = False
        if use_enclosed:
            white = ~pad_s
            ext = np.zeros_like(white)
            q = deque([(0, 0)])
            ext[0, 0] = True
            while q:
                py, px = q.popleft()
                for ny, nx in ((py - 1, px), (py + 1, px), (py, px - 1), (py, px + 1)):
                    if 0 <= ny < S_h + 8 and 0 <= nx < S_w + 8 and white[ny, nx] and not ext[ny, nx]:
                        ext[ny, nx] = True
                        q.append((ny, nx))
            pockets = (white & ~ext)[4:-4, 4:-4]
            p_lbl, p_areas, _ = _connected_components_8(pockets)
            for pid in range(1, len(p_areas)):
                if p_areas[pid] >= 120:
                    if name.startswith("Number "):
                        if p_areas[pid] == max(p_areas[1:]):
                            cls_map[p_lbl == pid] = 2
                            fg_alpha[p_lbl == pid] = 1.0
                            assigned_sec = True
                    else:
                        cls_map[p_lbl == pid] = 2
                        fg_alpha[p_lbl == pid] = 1.0
                        assigned_sec = True

        if not assigned_sec:
            d_lbl, d_areas, _ = _connected_components_8(solid)
            sig = [(d_areas[cid], cid) for cid in range(1, len(d_areas)) if d_areas[cid] >= 50]
            sig.sort(reverse=True)
            if len(sig) >= 2:
                total_d = sum(a for a, _ in sig)
                sec_sum = 0
                for a, cid in sig[1:]:
                    if sec_sum + a <= total_d * 0.50:
                        cls_map[d_lbl == cid] = 2
                        sec_sum += a
                        assigned_sec = True
            if not assigned_sec:
                h_i, w_i = np.ogrid[:S_h, :S_w]
                dist2 = ((h_i - S_h * 0.5) / max(1.0, S_h * 0.5)) ** 2 + ((w_i - S_w * 0.5) / max(1.0, S_w * 0.5)) ** 2
                core = solid & (dist2 < 0.14)
                if core.sum() >= 80 and core.sum() < solid.sum() * 0.40:
                    cls_map[core] = 2

        b64, cx, cy = _pack_normalized_fg(cls_map, fg_alpha)
        out_b64.append(b64)
        out_stats.append({"idx": idx, "name": name, "cx": cx, "cy": cy})
    return out_b64, out_stats


def bake_halo4_emblems():
    im = Image.open(H4_SHEET_PATH).convert("RGB")
    arr_full = np.array(im, dtype=np.float32)
    row_y = [
        (53, 114), (131, 195), (217, 279), (299, 361),
        (380, 442), (463, 523), (542, 607), (627, 689),
        (709, 771), (789, 852), (870, 935), (956, 1018),
    ]
    col_x = [
        (4, 74), (74, 147), (147, 216), (216, 291), (291, 360),
        (360, 434), (434, 503), (503, 572), (572, 650), (650, 718),
    ]
    dark_animals = {"Hyena", "Panther", "Rhino", "Tyrannosaur", "Viper"}

    out_b64, out_stats = [], []
    base_idx = len(HALO3_DEFS)
    for k, (r, c, name) in enumerate(HALO4_DEFS):
        y0, y1 = row_y[r]
        x0, x1 = col_x[c]
        sub = arr_full[y0:y1, x0:x1]
        bg = np.percentile(sub, 12, axis=(0, 1))

        crop_pil = Image.fromarray(sub.astype(np.uint8), "RGB")
        up_img = crop_pil.resize((sub.shape[1] * 4, sub.shape[0] * 4), Image.Resampling.LANCZOS)
        up_img = up_img.filter(ImageFilter.UnsharpMask(radius=1.4, percent=135, threshold=2))
        up = np.array(up_img, dtype=np.float32)

        R, G, B = up[:, :, 0], up[:, :, 1], up[:, :, 2]
        mag = np.linalg.norm(up - bg[None, None, :], axis=2)

        # Crisp smoothstep masks eliminating chart neon glow while preserving dark fur on Row 11 animals
        t_r = np.clip((R - 110.0) / 56.0, 0.0, 1.0)
        t_g = np.clip((G - 118.0) / 56.0, 0.0, 1.0)
        pri_a = t_r * t_g

        sec_lo, sec_hi = (64.0, 92.0) if name in dark_animals else (88.0, 114.0)
        t_s = np.clip((mag - sec_lo) / (sec_hi - sec_lo), 0.0, 1.0)
        sec_a = t_s * t_s * (3.0 - 2.0 * t_s)

        fg_alpha = np.maximum(pri_a, sec_a)
        fg_alpha = np.where(fg_alpha < 0.04, 0.0, np.where(fg_alpha > 0.96, 1.0, fg_alpha)).astype(np.float32)

        c_lbl, c_areas, _ = _connected_components_8(fg_alpha > 0.14)
        keep_fg = np.zeros_like(fg_alpha, dtype=bool)
        for cid in range(1, len(c_areas)):
            if c_areas[cid] >= 32:
                keep_fg |= (c_lbl == cid)
        if keep_fg.any():
            fg_alpha = np.where(keep_fg, fg_alpha, 0.0)

        cls_map = np.zeros(fg_alpha.shape, dtype=np.uint8)
        is_pri = (R > 108.0) & (R >= B * 0.62)
        cls_map[fg_alpha > 0.08] = np.where(is_pri[fg_alpha > 0.08], 1, 2)

        b64, cx, cy = _pack_normalized_fg(cls_map, fg_alpha)
        out_b64.append(b64)
        out_stats.append({"idx": base_idx + k, "name": name, "cx": cx, "cy": cy})
    return out_b64, out_stats


def make_png_rgba(width, height, rgba_bytes):
    """Write a pure-Python lossless RGBA PNG (immune to browser canvas premultiplication)."""
    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)

    ihdr = struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)
    raw = bytearray()
    stride = width * 4
    for y in range(height):
        raw.append(0)
        raw.extend(rgba_bytes[y * stride : (y + 1) * stride])
    idat = zlib.compress(bytes(raw), 9)
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", idat) + chunk(b"IEND", b"")


def build_baker_html(post_url: str):
    em_svgs = [
        f'<svg width="256" height="256" viewBox="0 0 100 100" xmlns="http://www.w3.org/2000/svg">{inner}</svg>'
        for inner in VECTOR_EMBLEMS
    ]
    flag_svgs = [
        f'<svg width="512" height="128" viewBox="0 0 512 128" xmlns="http://www.w3.org/2000/svg">{inner}</svg>'
        for inner in COUNTRY_FLAG_SVGS
    ]
    return f"""<!doctype html><html><head><meta charset="utf-8"></head><body>
<script>
const EM_SVGS = {json.dumps(em_svgs)};
const BG_SVGS = {json.dumps(BACKGROUND_SVGS)};
const FLAG_SVGS = {json.dumps(flag_svgs)};
const POST_URL = {json.dumps(post_url)};

function loadImg(src) {{
  return new Promise((res, rej) => {{
    const img = new Image();
    img.onload = () => res(img);
    img.onerror = rej;
    img.src = src;
  }});
}}

function b64FromBytes(u8) {{
  let s = '';
  const chunk = 0x8000;
  for (let i = 0; i < u8.length; i += chunk) {{
    s += String.fromCharCode.apply(null, u8.subarray(i, i + chunk));
  }}
  return btoa(s);
}}

async function bakeVectorEmblem(svgStr) {{
  const S = 256, OUT = 128;
  const img = await loadImg('data:image/svg+xml;charset=utf-8,' + encodeURIComponent(svgStr));
  const cv = document.createElement('canvas');
  cv.width = S; cv.height = S;
  const ctx = cv.getContext('2d');
  ctx.clearRect(0, 0, S, S);
  ctx.drawImage(img, 0, 0, S, S);
  const d = ctx.getImageData(0, 0, S, S).data;

  let minX = S, maxX = -1, minY = S, maxY = -1;
  for (let y = 0; y < S; y++) {{
    for (let x = 0; x < S; x++) {{
      if (d[(y * S + x) * 4 + 3] > 20) {{
        if (x < minX) minX = x; if (x > maxX) maxX = x;
        if (y < minY) minY = y; if (y > maxY) maxY = y;
      }}
    }}
  }}
  const bw = Math.max(1, maxX - minX + 1);
  const bh = Math.max(1, maxY - minY + 1);
  const targetSpan = 92.0;
  const scale = targetSpan / Math.max(bw, bh);
  const dstW = bw * scale, dstH = bh * scale;
  const dstX = (OUT - dstW) * 0.5, dstY = (OUT - dstH) * 0.5;

  const outCv = document.createElement('canvas');
  outCv.width = OUT; outCv.height = OUT;
  const octx = outCv.getContext('2d');
  octx.clearRect(0, 0, OUT, OUT);
  octx.imageSmoothingEnabled = true;
  octx.imageSmoothingQuality = 'high';
  octx.drawImage(cv, minX, minY, bw, bh, dstX, dstY, dstW, dstH);

  const od = octx.getImageData(0, 0, OUT, OUT).data;
  const packed = new Uint8Array(OUT * OUT * 2);
  let oMinX = OUT, oMaxX = -1, oMinY = OUT, oMaxY = -1;

  for (let y = 0; y < OUT; y++) {{
    const bevelY = 1.0 - (y / (OUT - 1)) * 0.24;
    for (let x = 0; x < OUT; x++) {{
      const o = (y * OUT + x) * 4;
      const r = od[o], g = od[o+1], b = od[o+2], a = od[o+3];
      if (a < 18) {{
        packed[(y * OUT + x) * 2] = 0;
        packed[(y * OUT + x) * 2 + 1] = 0;
        continue;
      }}
      if (x < oMinX) oMinX = x; if (x > oMaxX) oMaxX = x;
      if (y < oMinY) oMinY = y; if (y > oMaxY) oMaxY = y;

      let cls = 1;
      if (b > r && b > g) cls = 3;
      else if (g >= r) cls = 2;
      const a6 = Math.min(63, Math.max(1, Math.round((a / 255.0) * 63)));
      const lum = (cls === 3) ? 18 : Math.min(255, Math.max(150, Math.round(252 * bevelY)));
      packed[(y * OUT + x) * 2] = (cls << 6) | a6;
      packed[(y * OUT + x) * 2 + 1] = lum;
    }}
  }}
  return {{
    bytes: packed,
    cx: 0.5 * (oMinX + oMaxX),
    cy: 0.5 * (oMinY + oMaxY)
  }};
}}

async function bakeBackground(svgStr) {{
  const S = 256, OUT = 128;
  const img = await loadImg('data:image/svg+xml;charset=utf-8,' + encodeURIComponent(svgStr));
  const cv = document.createElement('canvas');
  cv.width = S; cv.height = S;
  const ctx = cv.getContext('2d');
  ctx.clearRect(0, 0, S, S);
  ctx.drawImage(img, 0, 0, S, S);
  const d = ctx.getImageData(0, 0, S, S).data;
  let minX = S, maxX = -1, minY = S, maxY = -1;
  for (let y = 0; y < S; y++) {{
    for (let x = 0; x < S; x++) {{
      if (d[(y * S + x) * 4 + 3] > 16) {{
        if (x < minX) minX = x; if (x > maxX) maxX = x;
        if (y < minY) minY = y; if (y > maxY) maxY = y;
      }}
    }}
  }}
  const bw = Math.max(1, maxX - minX + 1);
  const bh = Math.max(1, maxY - minY + 1);
  const scale = 118.0 / Math.max(bw, bh);
  const dstW = bw * scale, dstH = bh * scale;
  const dstX = (OUT - dstW) * 0.5, dstY = (OUT - dstH) * 0.5;
  const outCv = document.createElement('canvas');
  outCv.width = OUT; outCv.height = OUT;
  const octx = outCv.getContext('2d');
  octx.clearRect(0, 0, OUT, OUT);
  octx.imageSmoothingEnabled = true;
  octx.imageSmoothingQuality = 'high';
  octx.drawImage(cv, minX, minY, bw, bh, dstX, dstY, dstW, dstH);

  const od = octx.getImageData(0, 0, OUT, OUT).data;
  const packed = new Uint8Array(OUT * OUT * 2);
  let oMinX = OUT, oMaxX = -1, oMinY = OUT, oMaxY = -1;
  for (let y = 0; y < OUT; y++) {{
    for (let x = 0; x < OUT; x++) {{
      const o = (y * OUT + x) * 4;
      const lum = Math.round((od[o] * 0.3 + od[o+1] * 0.59 + od[o+2] * 0.11));
      const a = od[o+3];
      packed[(y * OUT + x) * 2] = a;
      packed[(y * OUT + x) * 2 + 1] = lum;
      if (a > 16) {{
        if (x < oMinX) oMinX = x; if (x > oMaxX) oMaxX = x;
        if (y < oMinY) oMinY = y; if (y > oMaxY) oMaxY = y;
      }}
    }}
  }}
  return {{ bytes: packed, cx: 0.5 * (oMinX + oMaxX), cy: 0.5 * (oMinY + oMaxY) }};
}}

async function bakeFlag(svgStr) {{
  const W = 512, H = 128;
  const img = await loadImg('data:image/svg+xml;charset=utf-8,' + encodeURIComponent(svgStr));
  const cv = document.createElement('canvas');
  cv.width = W; cv.height = H;
  const ctx = cv.getContext('2d');
  ctx.drawImage(img, 0, 0, W, H);
  // Subtle UNSC gloss + left-side readability vignette
  const g = ctx.createLinearGradient(0, 0, 340, 0);
  g.addColorStop(0, 'rgba(3,6,14,0.68)');
  g.addColorStop(0.50, 'rgba(4,9,20,0.28)');
  g.addColorStop(1, 'rgba(4,9,20,0.04)');
  ctx.fillStyle = g;
  ctx.fillRect(0, 0, W, H);
  const topG = ctx.createLinearGradient(0, 0, 0, H);
  topG.addColorStop(0, 'rgba(255,255,255,0.10)');
  topG.addColorStop(0.5, 'rgba(0,0,0,0.0)');
  topG.addColorStop(1, 'rgba(0,0,0,0.22)');
  ctx.fillStyle = topG;
  ctx.fillRect(0, 0, W, H);

  const d = ctx.getImageData(0, 0, W, H).data;
  const argb32 = new Uint8Array(W * H * 4);
  const rgb565 = new Uint8Array(W * H * 2);
  const pngUrl = cv.toDataURL('image/png');
  for (let i = 0; i < W * H; i++) {{
    const o = i * 4;
    const r = d[o], gr = d[o+1], b = d[o+2];
    argb32[o] = b; argb32[o+1] = gr; argb32[o+2] = r; argb32[o+3] = 255;
    const px = ((r >> 3) << 11) | ((gr >> 2) << 5) | (b >> 3);
    rgb565[i*2] = px & 0xFF; rgb565[i*2+1] = (px >> 8) & 0xFF;
  }}
  return {{ argb32, rgb565, pngB64: pngUrl.split(',')[1] }};
}}

(async function main() {{
  const fgList = [], fgStats = [];
  for (let i = 0; i < EM_SVGS.length; i++) {{
    const res = await bakeVectorEmblem(EM_SVGS[i]);
    fgList.push(b64FromBytes(res.bytes));
    fgStats.push({{ idx: i, cx: res.cx, cy: res.cy }});
  }}
  const bgList = [''], bgStats = [{{ idx: 0, cx: 63.5, cy: 63.5 }}];
  for (let i = 1; i < BG_SVGS.length; i++) {{
    const res = await bakeBackground(BG_SVGS[i]);
    bgList.push(b64FromBytes(res.bytes));
    bgStats.push({{ idx: i, cx: res.cx, cy: res.cy }});
  }}
  const flags = [];
  for (let f = 0; f < FLAG_SVGS.length; f++) {{
    const res = await bakeFlag(FLAG_SVGS[f]);
    flags.push({{
      npId: 60 + f,
      argb32: b64FromBytes(res.argb32),
      rgb565: b64FromBytes(res.rgb565),
      pngB64: res.pngB64
    }});
  }}
  await fetch(POST_URL, {{
    method: 'POST',
    headers: {{ 'Content-Type': 'application/json' }},
    body: JSON.stringify({{ fgList, fgStats, bgList, bgStats, flags }})
  }});
}})().catch(err => {{
  fetch(POST_URL + '?err=1', {{ method: 'POST', body: String(err && err.stack || err) }});
}});
</script></body></html>"""


def write_outputs(data):
    preserved = load_existing_blobs_from_header()

    for st in data["fgStats"]:
        if abs(st["cx"] - 63.5) > 7.5 or abs(st["cy"] - 63.5) > 7.5:
            raise AssertionError(f"Emblem {st['idx']} ({st.get('name')}) off-center: cx={st['cx']} cy={st['cy']}")
    print(f"All {len(data['fgList'])} Halo 3 + Halo 4 multi-layer emblems verified!")

    # 1. Write 24 external 32-bit .fnp files + 24 halostats-web/nameplates/np_60..83.png
    OUT_NP_DIR.mkdir(parents=True, exist_ok=True)
    if HALOSTATS_WEB.is_dir():
        OUT_WEB_NP_DIR.mkdir(parents=True, exist_ok=True)

    flag_rgb565_blobs = []
    for item in data["flags"]:
        np_id = item["npId"]
        raw_argb = base64.b64decode(item["argb32"])
        comp = zlib.compress(raw_argb, 9)
        hdr = struct.pack("<4sHHII", b"FNP1", 512, 128, len(comp), len(raw_argb))
        (OUT_NP_DIR / f"np_{np_id:02d}.fnp").write_bytes(hdr + comp)
        if HALOSTATS_WEB.is_dir():
            (OUT_WEB_NP_DIR / f"np_{np_id:02d}.png").write_bytes(base64.b64decode(item["pngB64"]))
        raw_565 = base64.b64decode(item["rgb565"])
        flag_rgb565_blobs.append((zlib.compress(raw_565, 9), len(raw_565)))

    # 2. Export lossless 64x64-per-tile PNG atlases for halostats-web (16x11 grid = 1024x704 for 164 emblems)
    if HALOSTATS_WEB.is_dir():
        tile = 64
        fg_cols = 16
        fg_rows = (len(data["fgList"]) + fg_cols - 1) // fg_cols
        fg_w, fg_h = fg_cols * tile, fg_rows * tile
        fg_rgba = bytearray(fg_w * fg_h * 4)
        for idx, b64 in enumerate(data["fgList"]):
            raw = base64.b64decode(b64)  # 128x128x2
            tx, ty = (idx % fg_cols) * tile, (idx // fg_cols) * tile
            for y in range(tile):
                sy = y * 2
                for x in range(tile):
                    sx = x * 2
                    si = (sy * 128 + sx) * 2
                    di = ((ty + y) * fg_w + (tx + x)) * 4
                    fg_rgba[di] = raw[si]         # (cls << 6) | a6
                    fg_rgba[di + 1] = raw[si + 1] # lum
                    fg_rgba[di + 2] = 0
                    fg_rgba[di + 3] = 255
        (HALOSTATS_WEB / "emblems_fg_atlas.png").write_bytes(make_png_rgba(fg_w, fg_h, bytes(fg_rgba)))

        bg_w, bg_h = 4 * tile, 4 * tile
        bg_rgba = bytearray(bg_w * bg_h * 4)
        for idx, b64 in enumerate(data["bgList"]):
            tx, ty = (idx % 4) * tile, (idx // 4) * tile
            if not b64:
                for y in range(tile):
                    for x in range(tile):
                        di = ((ty + y) * bg_w + (tx + x)) * 4
                        bg_rgba[di + 3] = 255
                continue
            raw = base64.b64decode(b64)  # 128x128x2
            for y in range(tile):
                sy = y * 2
                for x in range(tile):
                    sx = x * 2
                    si = (sy * 128 + sx) * 2
                    di = ((ty + y) * bg_w + (tx + x)) * 4
                    bg_rgba[di] = raw[si]         # alpha
                    bg_rgba[di + 1] = raw[si + 1] # lum
                    bg_rgba[di + 2] = 0
                    bg_rgba[di + 3] = 255
        (HALOSTATS_WEB / "emblems_bg_atlas.png").write_bytes(make_png_rgba(bg_w, bg_h, bytes(bg_rgba)))
        print(f"Exported 24 flags + {len(data['fgList'])} Halo 3+4 emblem atlases ({fg_cols}x{fg_rows}) to {HALOSTATS_WEB}")

    # 3. Emit C header (preserving Core/Prestige 0..15, Events 56..59, Weapon Masks 0..9)
    lines = [
        f"/* Auto-generated Halo 3 + Halo 4 Multi-Layer Emblems ({len(data['fgList'])}), Backgrounds (16), Nameplates (40 fallback) & Weapon Masks (10) */",
        "/* Generated by tools/bake_emblem_nameplate_assets.py - DO NOT EDIT BY HAND */",
        "#ifndef MCC_EMBLEM_NAMEPLATE_DATA_H",
        "#define MCC_EMBLEM_NAMEPLATE_DATA_H",
        "",
        "struct mcc_compressed_blob {",
        "    unsigned char const *data;",
        "    unsigned long comp_size;",
        "    unsigned long raw_size;",
        "};",
        "",
    ]

    def emit_compressed_entries(arr_name, comp_and_raw_list):
        entries = []
        total_comp = 0
        for idx, item in enumerate(comp_and_raw_list):
            if item is None:
                entries.append("    { NULL, 0UL, 0UL }")
                continue
            comp, raw_len = item
            total_comp += len(comp)
            sym = f"s_{arr_name}_blob_{idx}"
            lines.append(f"static unsigned char const {sym}[{len(comp)}] = {{")
            for off in range(0, len(comp), 16):
                chunk = ", ".join(f"0x{b:02X}u" for b in comp[off : off + 16])
                comma = "," if off + 16 < len(comp) else ""
                lines.append(f"    {chunk}{comma}")
            lines.append("};")
            entries.append(f"    {{ {sym}, {len(comp)}UL, {raw_len}UL }}")
        lines.append("")
        lines.append(f"static struct mcc_compressed_blob const {arr_name}[{len(comp_and_raw_list)}] = {{")
        lines.append(",\n".join(entries))
        lines.append("};")
        lines.append("")
        return total_comp

    def compress_b64_list(b64_list):
        out = []
        for b64 in b64_list:
            if not b64:
                out.append(None)
            else:
                raw = base64.b64decode(b64)
                out.append((zlib.compress(raw, 9), len(raw)))
        return out

    np_core_items = [(c, 512 * 128 * 2) for c in preserved["mcc_nameplate_art"]]
    extra_items = [(c, 512 * 128 * 2) for c in preserved["mcc_extra_nameplate_art"]] + flag_rgb565_blobs
    wp_items = [(c, 512 * 128 * 2) for c in preserved["mcc_weapon_mask"]]

    c_fg = emit_compressed_entries("mcc_emblem_fg", compress_b64_list(data["fgList"]))
    c_bg = emit_compressed_entries("mcc_emblem_bg", compress_b64_list(data["bgList"]))
    c_np = emit_compressed_entries("mcc_nameplate_art", np_core_items)
    c_ex = emit_compressed_entries("mcc_extra_nameplate_art", extra_items)
    c_wp = emit_compressed_entries("mcc_weapon_mask", wp_items)

    lines.append("#endif /* MCC_EMBLEM_NAMEPLATE_DATA_H */")
    lines.append("")
    OUT_HEADER.write_text("\n".join(lines), encoding="utf-8", newline="\n")
    tot = c_fg + c_bg + c_np + c_ex + c_wp
    print(f"Wrote {OUT_HEADER}: {tot/1024:.1f} KB total (fg={c_fg/1024:.1f}K, bg={c_bg/1024:.1f}K, np={c_np/1024:.1f}K, extra={c_ex/1024:.1f}K, wp={c_wp/1024:.1f}K)")


def main():
    received = {}
    done_ev = threading.Event()
    html_bytes = b""

    class Handler(http.server.BaseHTTPRequestHandler):
        def do_GET(self):
            self.send_response(200)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header("Content-Length", str(len(html_bytes)))
            self.end_headers()
            self.wfile.write(html_bytes)

        def do_POST(self):
            ln = int(self.headers.get("Content-Length", "0"))
            body = self.rfile.read(ln)
            if "err=1" in self.path:
                received["error"] = body.decode("utf-8", errors="replace")
            else:
                received["data"] = json.loads(body.decode("utf-8"))
            self.send_response(200)
            self.end_headers()
            self.wfile.write(b"ok")
            done_ev.set()

        def log_message(self, *args):
            pass

    srv = socketserver.TCPServer(("127.0.0.1", 0), Handler)
    port = srv.server_address[1]
    html_bytes = build_baker_html(f"http://127.0.0.1:{port}/upload").encode("utf-8")
    t = threading.Thread(target=srv.serve_forever, daemon=True)
    t.start()

    cmd = [
        str(EDGE_PATH),
        "--headless=new",
        "--disable-gpu",
        "--no-first-run",
        "--window-size=640,360",
        "--virtual-time-budget=12000",
        "--dump-dom",
        f"http://127.0.0.1:{port}/",
    ]
    subprocess.run(cmd, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

    srv.shutdown()
    srv.server_close()

    if "error" in received:
        raise RuntimeError(f"Browser baker error: {received['error']}")
    if "data" not in received:
        raise RuntimeError("No data received from browser baker")

    h3_b64, h3_stats = bake_halo3_emblems()
    h4_b64, h4_stats = bake_halo4_emblems()
    received["data"]["fgList"] = h3_b64 + h4_b64
    received["data"]["fgStats"] = h3_stats + h4_stats

    write_outputs(received["data"])


if __name__ == "__main__":
    main()
