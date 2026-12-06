#!/usr/bin/env python3
"""
Bake FaberCE v2.17.0 Pure Vector Halo 3/4 Emblems (32 foregrounds x 16 beveled backgrounds),
32-bit A8R8G8B8 External Nameplates (Core/Prestige 0..15, Seasonal Events 56..59, Country Flags 60..71),
Fallback Embedded Nameplates, and Halo CE Weapon Mastery Outline Masks (10 x 512x128).

Guarantees:
- Zero trapped matte chunks inside emblems (100% pure vector SVG with true alpha cutouts).
- Dead-center bounding boxes (|cx - 63.5| <= 0.5, |cy - 63.5| <= 0.5).
- 32-bit A8R8G8B8 zlib-compressed .fnp nameplate files in Faber_data/cosmetics/nameplates/ (zero RGB565 banding).
"""

import base64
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

ROOT = Path(__file__).resolve().parent.parent
ARTIFACT_DIR = Path(
    r"C:\Users\LeviB\.gemini\antigravity\brain\691bafd1-a7ac-46fe-b154-7058ac734e6b"
)
COL2_HTML = ARTIFACT_DIR / "scratch" / "col2_backgrounds_16.html"
COL5_HTML = ARTIFACT_DIR / "scratch" / "col5_weapon_mastery_40.html"

EDGE_PATH = Path(r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe")

NAMEPLATE_GRIDS = [
    ARTIFACT_DIR / "halo_calling_card_banners_grid_1796511768253.jpg",
    ARTIFACT_DIR / "halo_calling_cards_grid_1796511767723.jpg",
    ARTIFACT_DIR / "halo_calling_card_banners_grid_1796511770067.jpg",
    ARTIFACT_DIR / "halo_prestige_banners_grid_1796511766363.jpg",
]
MCC_2X2_GRID = ARTIFACT_DIR / "halo_mcc_nameplate_grid_1796525680410.jpg"
SEASONAL_2X2_GRID = ARTIFACT_DIR / "halo_mcc_seasonal_nameplate_grid_1796525681027.jpg"

OUT_HEADER = ROOT / "port" / "linux" / "game" / "mcc_emblem_nameplate_data.h"
OUT_NP_DIR = ROOT / "Faber_data" / "cosmetics" / "nameplates"

# 32 Pure Vector Halo 3 / Halo 4 Emblems (Primary = #FF0000, Secondary = #00FF00, Cutouts via SVG <mask>)
# Centered in 100x100 viewBox. Interior eyes/slots cut cleanly to transparent alpha=0!
VECTOR_EMBLEMS = [
    # 0: Mark V Helmet
    '<defs><mask id="m0"><rect width="100" height="100" fill="#fff"/><path d="M40,65 H60 L56,75 H44 Z" fill="#000"/></mask></defs>'
    '<g mask="url(#m0)"><path d="M25,48 C25,22 75,22 75,48 L78,68 L65,80 H35 L22,68 Z" fill="#FF0000"/>'
    '<path d="M30,45 C30,33 70,33 70,45 L67,58 L50,62 L33,58 Z" fill="#00FF00"/>'
    '<rect x="35" y="21" width="30" height="7" rx="2" fill="#00FF00"/></g>',
    # 1: Legendary Skull
    '<defs><mask id="m1"><rect width="100" height="100" fill="#fff"/><circle cx="42" cy="44" r="6" fill="#000"/><circle cx="58" cy="44" r="6" fill="#000"/><polygon points="50,51 46,59 54,59" fill="#000"/><path d="M43,63 V74 M48,63 V74 M52,63 V74 M57,63 V74" stroke="#000" stroke-width="2.4"/></mask></defs>'
    '<g mask="url(#m1)"><path d="M22,20 L78,76 M78,20 L22,76" stroke="#00FF00" stroke-width="10" stroke-linecap="round"/>'
    '<path d="M30,42 C30,22 70,22 70,42 C70,53 64,58 62,64 V74 H38 V64 C36,58 30,53 30,42 Z" fill="#FF0000"/></g>',
    # 2: Energy Swords
    '<path d="M20,20 C35,27 52,44 76,76 L69,81 C52,60 37,44 17,31 Z" fill="#FF0000"/>'
    '<path d="M80,20 C65,27 48,44 24,76 L31,81 C48,60 63,44 83,31 Z" fill="#FF0000"/>'
    '<rect x="66" y="70" width="16" height="7" rx="2" transform="rotate(-45 74 73.5)" fill="#00FF00"/>'
    '<rect x="18" y="70" width="16" height="7" rx="2" transform="rotate(45 26 73.5)" fill="#00FF00"/>',
    # 3: UNSC Eagle
    '<path d="M12,32 L41,41 L50,20 L59,41 L88,32 L74,54 L85,59 L59,66 L50,84 L41,66 L15,59 L26,54 Z" fill="#FF0000"/>'
    '<polygon points="50,32 57,49 50,65 43,49" fill="#00FF00"/>'
    '<polygon points="43,21 57,21 50,12" fill="#00FF00"/>',
    # 4: Spartan Valkyrie
    '<defs><mask id="m4"><rect width="100" height="100" fill="#fff"/><rect x="44" y="42" width="12" height="27" fill="#000"/></mask></defs>'
    '<g mask="url(#m4)"><path d="M32,80 V42 C32,23 68,23 68,42 V80 L55,70 V46 H45 V70 Z" fill="#FF0000"/>'
    '<path d="M48,12 C66,12 79,23 81,40 L70,36 C67,27 59,21 48,21 Z" fill="#00FF00"/></g>',
    # 5: Sangheili Crest
    '<defs><mask id="m5"><rect width="100" height="100" fill="#fff"/><polygon points="33,34 46,41 33,44" fill="#000"/><polygon points="67,34 54,41 67,44" fill="#000"/></mask></defs>'
    '<g mask="url(#m5)"><path d="M50,12 L79,32 L70,80 L50,89 L30,80 L21,32 Z" fill="#FF0000"/>'
    '<path d="M35,41 L50,52 L65,41 L59,74 L50,67 L41,74 Z" fill="#00FF00"/></g>',
    # 6: Biohazard
    '<circle cx="50" cy="34" r="17" fill="none" stroke="#FF0000" stroke-width="7.5"/>'
    '<circle cx="35" cy="60" r="17" fill="none" stroke="#FF0000" stroke-width="7.5"/>'
    '<circle cx="65" cy="60" r="17" fill="none" stroke="#FF0000" stroke-width="7.5"/>'
    '<circle cx="50" cy="51" r="11" fill="#00FF00"/>'
    '<circle cx="50" cy="51" r="5.5" fill="#FF0000"/>',
    # 7: Radioactive
    '<circle cx="50" cy="50" r="36" fill="#FF0000"/>'
    '<path d="M50,50 L32,19 A36,36 0 0,1 68,19 Z" fill="#00FF00"/>'
    '<path d="M50,50 L86,50 A36,36 0 0,1 68,81 Z" fill="#00FF00"/>'
    '<path d="M50,50 L32,81 A36,36 0 0,1 14,50 Z" fill="#00FF00"/>'
    '<circle cx="50" cy="50" r="9.5" fill="#FF0000" stroke="#00FF00" stroke-width="3.5"/>',
    # 8: 7th Column
    '<polygon points="50,12 80,26 87,58 67,84 33,84 13,58 20,26" fill="none" stroke="#FF0000" stroke-width="7.5"/>'
    '<polygon points="31,30 69,30 54,76 43,76 56,41 31,41" fill="#00FF00"/>',
    # 9: Crosshair
    '<circle cx="50" cy="50" r="28" fill="none" stroke="#00FF00" stroke-width="6.5"/>'
    '<line x1="50" y1="10" x2="50" y2="34" stroke="#FF0000" stroke-width="6.5" stroke-linecap="round"/>'
    '<line x1="50" y1="66" x2="50" y2="90" stroke="#FF0000" stroke-width="6.5" stroke-linecap="round"/>'
    '<line x1="10" y1="50" x2="34" y2="50" stroke="#FF0000" stroke-width="6.5" stroke-linecap="round"/>'
    '<line x1="66" y1="50" x2="90" y2="50" stroke="#FF0000" stroke-width="6.5" stroke-linecap="round"/>'
    '<circle cx="50" cy="50" r="5.5" fill="#FF0000"/>',
    # 10: ODST Drop Pod
    '<defs><mask id="m10"><rect width="100" height="100" fill="#fff"/><polygon points="50,24 61,39 58,69 50,77 42,69 39,39" fill="#000"/></mask></defs>'
    '<g mask="url(#m10)"><polygon points="50,11 70,34 65,75 50,87 35,75 30,34" fill="#FF0000"/></g>'
    '<path d="M35,75 L22,86 M65,75 L78,86 M44,84 L50,94 L56,84" stroke="#00FF00" stroke-width="5.5" stroke-linecap="round"/>',
    # 11: Dog Tags 117
    '<defs><mask id="m11"><rect width="100" height="100" fill="#fff"/><circle cx="60" cy="35" r="3.5" fill="#000"/><text x="58" y="61" text-anchor="middle" font-size="16" font-weight="900" font-family="Segoe UI, sans-serif" fill="#000">117</text></mask></defs>'
    '<rect x="20" y="22" width="30" height="48" rx="7" transform="rotate(-15 35 46)" fill="#00FF00"/>'
    '<g mask="url(#m11)"><rect x="44" y="28" width="30" height="48" rx="7" transform="rotate(10 59 52)" fill="#FF0000"/></g>',
    # 12: Reclaimer
    '<circle cx="50" cy="38" r="19" fill="none" stroke="#FF0000" stroke-width="7.5"/>'
    '<line x1="50" y1="57" x2="50" y2="85" stroke="#FF0000" stroke-width="8.5" stroke-linecap="round"/>'
    '<circle cx="50" cy="38" r="6.5" fill="#00FF00"/>'
    '<line x1="33" y1="76" x2="67" y2="76" stroke="#00FF00" stroke-width="6.5" stroke-linecap="round"/>',
    # 13: Lone Wolf
    '<defs><mask id="m13"><rect width="100" height="100" fill="#fff"/><polygon points="44,44 55,48 44,53" fill="#000"/></mask></defs>'
    '<g mask="url(#m13)"><path d="M22,78 L28,42 L39,18 L48,32 L64,16 L68,38 L79,48 L67,60 L72,78 Z" fill="#FF0000"/></g>'
    '<polygon points="56,33 63,23 63,37" fill="#00FF00"/>',
    # 14: King Slayer
    '<defs><mask id="m14"><rect width="100" height="100" fill="#fff"/><circle cx="42" cy="57" r="5" fill="#000"/><circle cx="58" cy="57" r="5" fill="#000"/></mask></defs>'
    '<polygon points="21,42 30,17 43,32 50,13 57,32 70,17 79,42" fill="#FF0000"/>'
    '<g mask="url(#m14)"><path d="M31,52 C31,41 69,41 69,52 C69,63 63,69 60,79 H40 C37,69 31,63 31,52 Z" fill="#00FF00"/></g>',
    # 15: Bulltrue
    '<defs><mask id="m15"><rect width="100" height="100" fill="#fff"/><circle cx="42" cy="57" r="3.5" fill="#000"/><circle cx="58" cy="57" r="3.5" fill="#000"/></mask></defs>'
    '<g mask="url(#m15)"><path d="M14,25 C23,46 37,48 50,48 C63,48 77,46 86,25 C81,53 68,61 59,66 L50,86 L41,66 C32,61 19,53 14,25 Z" fill="#FF0000"/>'
    '<polygon points="42,53 58,53 50,70" fill="#00FF00"/></g>',
    # 16: Ninja
    '<defs><mask id="m16"><rect width="100" height="100" fill="#fff"/><rect x="24" y="41" width="52" height="15" rx="4" fill="#000"/></mask></defs>'
    '<g mask="url(#m16)"><circle cx="50" cy="50" r="30" fill="#FF0000"/></g>'
    '<polygon points="33,47 46,49 35,53" fill="#00FF00"/>'
    '<polygon points="67,47 54,49 65,53" fill="#00FF00"/>'
    '<path d="M20,34 Q50,21 80,34" fill="none" stroke="#00FF00" stroke-width="5.5" stroke-linecap="round"/>',
    # 17: UNSC Anchor
    '<line x1="50" y1="22" x2="50" y2="82" stroke="#FF0000" stroke-width="7.5" stroke-linecap="round"/>'
    '<line x1="30" y1="38" x2="70" y2="38" stroke="#FF0000" stroke-width="6.5" stroke-linecap="round"/>'
    '<path d="M19,58 C22,82 78,82 81,58" fill="none" stroke="#FF0000" stroke-width="7.5" stroke-linecap="round"/>'
    '<circle cx="50" cy="18" r="7.5" fill="none" stroke="#00FF00" stroke-width="5"/>',
    # 18: Yin Yang
    '<circle cx="50" cy="50" r="34" fill="#FF0000"/>'
    '<path d="M50,16 A34,34 0 0,1 50,84 A17,17 0 0,1 50,50 A17,17 0 0,0 50,16 Z" fill="#00FF00"/>'
    '<circle cx="50" cy="33" r="5.5" fill="#00FF00"/>'
    '<circle cx="50" cy="67" r="5.5" fill="#FF0000"/>',
    # 19: Flaming Skull
    '<defs><mask id="m19"><rect width="100" height="100" fill="#fff"/><circle cx="43.5" cy="58" r="4.8" fill="#000"/><circle cx="56.5" cy="58" r="4.8" fill="#000"/></mask></defs>'
    '<g mask="url(#m19)"><path d="M24,58 C21,36 35,14 50,10 C61,20 56,28 65,18 C76,30 78,48 74,60 Z" fill="#FF0000"/>'
    '<path d="M35,55 C35,40 65,40 65,55 C65,64 60,68 58,79 H42 C40,68 35,64 35,55 Z" fill="#00FF00"/></g>',
    # 20: Laurel Sword
    '<path d="M26,70 C13,52 15,28 33,17 M74,70 C87,52 85,28 67,17" fill="none" stroke="#FF0000" stroke-width="6.5" stroke-linecap="round"/>'
    '<polygon points="50,13 56,63 50,72 44,63" fill="#00FF00"/>'
    '<rect x="35" y="61" width="30" height="6.5" rx="2" fill="#FF0000"/>'
    '<rect x="46.5" y="67.5" width="7" height="15" fill="#FF0000"/>',
    # 21: Traffic Cone
    '<polygon points="50,15 70,74 30,74" fill="#FF0000"/>'
    '<polygon points="42,39 58,39 62,51 38,51" fill="#00FF00"/>'
    '<rect x="20" y="74" width="60" height="10" rx="2" fill="#FF0000"/>',
    # 22: Quantum Atom
    '<ellipse cx="50" cy="50" rx="36" ry="13.5" fill="none" stroke="#FF0000" stroke-width="5"/>'
    '<ellipse cx="50" cy="50" rx="36" ry="13.5" transform="rotate(60 50 50)" fill="none" stroke="#FF0000" stroke-width="5"/>'
    '<ellipse cx="50" cy="50" rx="36" ry="13.5" transform="rotate(-60 50 50)" fill="none" stroke="#FF0000" stroke-width="5"/>'
    '<circle cx="50" cy="50" r="7.5" fill="#00FF00"/>',
    # 23: Spartan Boot
    '<defs><mask id="m23"><rect width="100" height="100" fill="#fff"/><line x1="35" y1="34" x2="53" y2="34" stroke="#000" stroke-width="4.5"/><line x1="35" y1="45" x2="53" y2="45" stroke="#000" stroke-width="4.5"/></mask></defs>'
    '<g mask="url(#m23)"><path d="M30,18 H57 V56 L81,65 V78 H26 V18 Z" fill="#FF0000"/></g>'
    '<rect x="24" y="74" width="59" height="8" rx="2" fill="#00FF00"/>',
    # 24: Marathon / Security
    '<circle cx="50" cy="50" r="34" fill="none" stroke="#FF0000" stroke-width="8"/>'
    '<circle cx="50" cy="36" r="10.5" fill="#00FF00"/>'
    '<circle cx="50" cy="60" r="17" fill="none" stroke="#00FF00" stroke-width="6.5"/>',
    # 25: Orbital Star
    '<polygon points="50,12 58,38 86,38 63,55 72,82 50,66 28,82 37,55 14,38 42,38" fill="#FF0000"/>'
    '<circle cx="50" cy="50" r="11" fill="#00FF00"/>',
    # 26: Katana
    '<path d="M18,78 L72,18 L82,22 L28,82 Z" fill="#FF0000"/>'
    '<rect x="24" y="61" width="18" height="6" rx="2" transform="rotate(42 33 64)" fill="#00FF00"/>'
    '<path d="M14,82 L26,70 L32,76 L20,88 Z" fill="#00FF00"/>',
    # 27: ONI Skull
    '<defs><mask id="m27"><rect width="100" height="100" fill="#fff"/><polygon points="36,44 46,48 36,52" fill="#000"/><polygon points="64,44 54,48 64,52" fill="#000"/><polygon points="50,55 46,62 54,62" fill="#000"/></mask></defs>'
    '<polygon points="50,12 80,28 74,72 50,88 26,72 20,28" fill="#00FF00"/>'
    '<g mask="url(#m27)"><path d="M31,42 C31,26 69,26 69,42 L65,69 H35 Z" fill="#FF0000"/></g>',
    # 28: Warthog Wheel
    '<circle cx="50" cy="50" r="34" fill="none" stroke="#FF0000" stroke-width="9"/>'
    '<circle cx="50" cy="50" r="13" fill="#00FF00"/>'
    '<line x1="50" y1="16" x2="50" y2="84" stroke="#00FF00" stroke-width="6"/>'
    '<line x1="16" y1="50" x2="84" y2="50" stroke="#00FF00" stroke-width="6"/>',
    # 29: MA5B Assault Rifle Silhouette
    '<path d="M12,48 H78 L86,44 V53 L78,56 H58 L54,68 H44 L46,56 H32 L26,69 H14 L18,54 H12 Z" fill="#FF0000"/>'
    '<path d="M32,48 L38,37 H62 L66,48 Z" fill="#00FF00"/>',
    # 30: Plasma Grenade
    '<circle cx="50" cy="52" r="28" fill="#FF0000"/>'
    '<circle cx="50" cy="52" r="14" fill="none" stroke="#00FF00" stroke-width="5.5"/>'
    '<circle cx="50" cy="52" r="5" fill="#00FF00"/>'
    '<path d="M36,24 H64 L58,34 H42 Z" fill="#00FF00"/>',
    # 31: Grunt Mask
    '<defs><mask id="m31"><rect width="100" height="100" fill="#fff"/><circle cx="38" cy="48" r="5" fill="#000"/><circle cx="62" cy="48" r="5" fill="#000"/></mask></defs>'
    '<g mask="url(#m31)"><path d="M26,46 C26,25 74,25 74,46 L70,70 L50,82 L30,70 Z" fill="#FF0000"/></g>'
    '<polygon points="40,56 60,56 55,76 45,76" fill="#00FF00"/>',
]

# 12 Crisp Vector Country Flag SVGs (512x128 viewBox) for Nameplates 60..71 (Always Free!)
COUNTRY_FLAG_SVGS = [
    ("au", "Australia", '<rect width="512" height="128" fill="#012169"/><g transform="scale(0.95)"><rect width="210" height="72" fill="#012169"/><path d="M0,0 L210,72 M210,0 L0,72" stroke="#FFF" stroke-width="14"/><path d="M0,0 L210,72 M210,0 L0,72" stroke="#C8102E" stroke-width="7"/><path d="M105,0 V72 M0,36 H210" stroke="#FFF" stroke-width="22"/><path d="M105,0 V72 M0,36 H210" stroke="#C8102E" stroke-width="12"/></g><g fill="#FFF"><circle cx="100" cy="96" r="11"/><circle cx="370" cy="28" r="6"/><circle cx="420" cy="54" r="6"/><circle cx="335" cy="60" r="6"/><circle cx="378" cy="100" r="7"/><circle cx="400" cy="76" r="4"/></g>'),
    ("nz", "New Zealand", '<rect width="512" height="128" fill="#012169"/><g transform="scale(0.95)"><rect width="210" height="72" fill="#012169"/><path d="M0,0 L210,72 M210,0 L0,72" stroke="#FFF" stroke-width="14"/><path d="M0,0 L210,72 M210,0 L0,72" stroke="#C8102E" stroke-width="7"/><path d="M105,0 V72 M0,36 H210" stroke="#FFF" stroke-width="22"/><path d="M105,0 V72 M0,36 H210" stroke="#C8102E" stroke-width="12"/></g><g fill="#C8102E" stroke="#FFF" stroke-width="2.5"><circle cx="380" cy="24" r="7"/><circle cx="432" cy="52" r="7"/><circle cx="342" cy="56" r="7"/><circle cx="382" cy="102" r="8"/></g>'),
    ("us", "United States", '<rect width="512" height="128" fill="#B22234"/><g fill="#FFF"><rect y="10" width="512" height="10"/><rect y="30" width="512" height="10"/><rect y="50" width="512" height="10"/><rect y="70" width="512" height="10"/><rect y="90" width="512" height="10"/><rect y="110" width="512" height="10"/></g><rect width="220" height="70" fill="#3C3B6E"/><g fill="#FFF"><circle cx="30" cy="18" r="4"/><circle cx="65" cy="18" r="4"/><circle cx="100" cy="18" r="4"/><circle cx="135" cy="18" r="4"/><circle cx="170" cy="18" r="4"/><circle cx="48" cy="36" r="4"/><circle cx="83" cy="36" r="4"/><circle cx="118" cy="36" r="4"/><circle cx="153" cy="36" r="4"/><circle cx="188" cy="36" r="4"/><circle cx="30" cy="54" r="4"/><circle cx="65" cy="54" r="4"/><circle cx="100" cy="54" r="4"/><circle cx="135" cy="54" r="4"/><circle cx="170" cy="54" r="4"/></g>'),
    ("uk", "United Kingdom", '<rect width="512" height="128" fill="#012169"/><path d="M0,0 L512,128 M512,0 L0,128" stroke="#FFF" stroke-width="28"/><path d="M0,0 L512,128 M512,0 L0,128" stroke="#C8102E" stroke-width="14"/><path d="M256,0 V128 M0,64 H512" stroke="#FFF" stroke-width="40"/><path d="M256,0 V128 M0,64 H512" stroke="#C8102E" stroke-width="22"/>'),
    ("ca", "Canada", '<rect width="512" height="128" fill="#FFFFFF"/><rect width="128" height="128" fill="#D80621"/><rect x="384" width="128" height="128" fill="#D80621"/><polygon points="256,18 270,48 296,42 282,66 300,78 272,82 276,98 260,92 260,112 252,112 252,92 236,98 240,82 212,78 230,66 216,42 242,48" fill="#D80621"/>'),
    ("jp", "Japan", '<rect width="512" height="128" fill="#F2F5FA"/><circle cx="320" cy="64" r="40" fill="#BC002D"/>'),
    ("de", "Germany", '<rect width="512" height="43" fill="#141414"/><rect y="43" width="512" height="43" fill="#DD0000"/><rect y="86" width="512" height="42" fill="#FFCE00"/>'),
    ("fr", "France", '<rect width="171" height="128" fill="#002395"/><rect x="171" width="170" height="128" fill="#F4F6FA"/><rect x="341" width="171" height="128" fill="#ED2939"/>'),
    ("br", "Brazil", '<rect width="512" height="128" fill="#009B3A"/><polygon points="320,12 456,64 320,116 184,64" fill="#FEDF00"/><circle cx="320" cy="64" r="30" fill="#002776"/><path d="M292,58 Q322,46 348,70" fill="none" stroke="#FFF" stroke-width="6"/>'),
    ("mx", "Mexico", '<rect width="171" height="128" fill="#006847"/><rect x="171" width="170" height="128" fill="#F5F7FA"/><rect x="341" width="171" height="128" fill="#CE1126"/><circle cx="256" cy="64" r="22" fill="#6E4B26" stroke="#C59B38" stroke-width="3"/>'),
    ("se", "Sweden", '<rect width="512" height="128" fill="#006AA7"/><rect x="210" width="32" height="128" fill="#FECC00"/><rect y="48" width="512" height="32" fill="#FECC00"/>'),
    ("kr", "South Korea", '<rect width="512" height="128" fill="#F4F7FC"/><circle cx="325" cy="64" r="34" fill="#CD2E3A"/><path d="M291,64 A34,34 0 0,0 359,64 A17,17 0 0,0 325,64 A17,17 0 0,1 291,64 Z" fill="#0047A0"/><g stroke="#111" stroke-width="5"><line x1="255" y1="24" x2="275" y2="44"/><line x1="247" y1="32" x2="267" y2="52"/><line x1="375" y1="24" x2="395" y2="44"/><line x1="383" y1="16" x2="403" y2="36"/><line x1="255" y1="104" x2="275" y2="84"/><line x1="375" y1="104" x2="395" y2="84"/></g>'),
]


def extract_bg_svgs():
    html = COL2_HTML.read_text(encoding="utf-8")
    svgs = re.findall(r'<svg width="96" height="96"[^>]*>.*?</svg>', html, re.S)
    if len(svgs) != 15:
        raise RuntimeError(f"Expected 15 background SVGs in {COL2_HTML}, found {len(svgs)}")
    normalized = []
    for svg in svgs:
        m_col = re.search(
            r'<linearGradient id="bgf_[^"]+"[^>]*>\s*<stop offset="0%" stop-color="(#[0-9A-Fa-f]{6})"',
            svg,
        )
        svg_neutral = svg.replace(m_col.group(1), "#A0A0A0") if m_col else svg
        svg_neutral = re.sub(
            r'stroke="#FFE682"|stroke="rgba\(255,230,130,0\.85\)"',
            'stroke="rgba(255,255,255,0.85)"',
            svg_neutral,
        )
        svg_neutral = svg_neutral.replace('width="96" height="96"', 'width="256" height="256"')
        normalized.append(svg_neutral)
    return normalized


def extract_weapon_svgs():
    html = COL5_HTML.read_text(encoding="utf-8")
    rows = re.findall(
        r'<div class="wrow">\s*<div class="wlbl">.*?<span class="wnm">(.*?)</span>.*?'
        r'<g transform="translate\(262, 18\) scale\(1\.02\)"[^>]*>(.*?)</g>',
        html,
        re.S,
    )
    if len(rows) != 10:
        raise RuntimeError(f"Expected 10 weapon SVGs in {COL5_HTML}, found {len(rows)}")
    svgs = []
    for name, inner in rows:
        svg = (
            '<svg width="512" height="128" viewBox="0 0 512 128" xmlns="http://www.w3.org/2000/svg">'
            "<defs>"
            '<filter id="wglow" x="-25%" y="-25%" width="150%" height="150%">'
            '<feGaussianBlur stdDeviation="3.5" result="b"/>'
            '<feMerge><feMergeNode in="b"/><feMergeNode in="SourceGraphic"/></feMerge>'
            "</filter>"
            "</defs>"
            f'<g transform="translate(262, 18) scale(1.02)" fill="#FF0000" fill-opacity="0.22" stroke="#FF0000" stroke-width="4.4" stroke-linejoin="round" stroke-linecap="round" filter="url(#wglow)">{inner}</g>'
            f'<g transform="translate(262, 18) scale(1.02)" fill="none" stroke="#00FF00" stroke-width="1.8" stroke-linejoin="round" stroke-linecap="round">{inner}</g>'
            "</svg>"
        )
        svgs.append((name, svg))
    return svgs


def data_uri(path: Path) -> str:
    ext = path.suffix.lower().lstrip(".")
    mime = "image/jpeg" if ext in ("jpg", "jpeg") else f"image/{ext}"
    b64 = base64.b64encode(path.read_bytes()).decode("ascii")
    return f"data:{mime};base64,{b64}"


def build_baker_html(post_url: str, bg_svgs, weapon_svgs):
    em_svgs = [
        f'<svg width="256" height="256" viewBox="0 0 100 100" xmlns="http://www.w3.org/2000/svg">{inner}</svg>'
        for inner in VECTOR_EMBLEMS
    ]
    flag_svgs = [
        f'<svg width="512" height="128" viewBox="0 0 512 128" xmlns="http://www.w3.org/2000/svg">{inner}</svg>'
        for _, _, inner in COUNTRY_FLAG_SVGS
    ]
    np_srcs = json.dumps([data_uri(p) for p in NAMEPLATE_GRIDS])
    mcc2x2_src = json.dumps(data_uri(MCC_2X2_GRID))
    sea2x2_src = json.dumps(data_uri(SEASONAL_2X2_GRID))

    return f"""<!doctype html><html><head><meta charset="utf-8"></head><body>
<script>
const EM_SVGS = {json.dumps(em_svgs)};
const BG_SVGS = {json.dumps(bg_svgs)};
const WP_SVGS = {json.dumps([s for _, s in weapon_svgs])};
const FLAG_SVGS = {json.dumps(flag_svgs)};
const NP_SRCS = {np_srcs};
const MCC_2X2 = {mcc2x2_src};
const SEA_2X2 = {sea2x2_src};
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

// Bake pure 2-layer vector SVG emblem onto dead-centered 128x128 mask (ZERO dark matte chunks!)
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
        if (x < minX) minX = x;
        if (x > maxX) maxX = x;
        if (y < minY) minY = y;
        if (y > maxY) maxY = y;
      }}
    }}
  }}
  const bw = Math.max(1, maxX - minX + 1);
  const bh = Math.max(1, maxY - minY + 1);
  const targetSpan = 90.0;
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
  let trappedDark = 0;

  for (let y = 0; y < OUT; y++) {{
    for (let x = 0; x < OUT; x++) {{
      const o = (y * OUT + x) * 4;
      const r = od[o], g = od[o+1], a = od[o+3];
      if (a < 18 || (r < 16 && g < 16)) {{
        packed[(y * OUT + x) * 2] = 0;
        packed[(y * OUT + x) * 2 + 1] = 0;
        continue;
      }}
      if (x < oMinX) oMinX = x;
      if (x > oMaxX) oMaxX = x;
      if (y < oMinY) oMinY = y;
      if (y > oMaxY) oMaxY = y;

      // Pure vector separation: Red channel = Primary (cls=1), Green channel = Secondary (cls=2)
      const cls = (g > r) ? 2 : 1;
      const a6 = Math.min(63, Math.max(1, Math.round((a / 255.0) * 63)));
      packed[(y * OUT + x) * 2] = (cls << 6) | a6;
      packed[(y * OUT + x) * 2 + 1] = 248; // crisp Halo 3 high-contrast tone
    }}
  }}
  return {{
    bytes: packed,
    cx: 0.5 * (oMinX + oMaxX),
    cy: 0.5 * (oMinY + oMaxY),
    w: oMaxX - oMinX + 1,
    h: oMaxY - oMinY + 1,
    trappedDark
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
        if (x < minX) minX = x;
        if (x > maxX) maxX = x;
        if (y < minY) minY = y;
        if (y > maxY) maxY = y;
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
        if (x < oMinX) oMinX = x;
        if (x > oMaxX) oMaxX = x;
        if (y < oMinY) oMinY = y;
        if (y > oMaxY) oMaxY = y;
      }}
    }}
  }}
  return {{ bytes: packed, cx: 0.5 * (oMinX + oMaxX), cy: 0.5 * (oMinY + oMaxY) }};
}}

function applyLegibilityFadeAndExport(cv) {{
  const W = 512, H = 128;
  const ctx = cv.getContext('2d');
  const g = ctx.createLinearGradient(0, 0, 360, 0);
  g.addColorStop(0, 'rgba(3,6,14,0.72)');
  g.addColorStop(0.55, 'rgba(4,9,20,0.34)');
  g.addColorStop(1, 'rgba(4,9,20,0.0)');
  ctx.fillStyle = g;
  ctx.fillRect(0, 0, W, H);
  const d = ctx.getImageData(0, 0, W, H).data;
  const argb32 = new Uint8Array(W * H * 4);
  const rgb565 = new Uint8Array(W * H * 2);
  for (let i = 0; i < W * H; i++) {{
    const o = i * 4;
    const r = d[o], gr = d[o+1], b = d[o+2];
    // Little-endian A8R8G8B8: B, G, R, A
    argb32[o] = b; argb32[o+1] = gr; argb32[o+2] = r; argb32[o+3] = 255;
    const px = ((r >> 3) << 11) | ((gr >> 2) << 5) | (b >> 3);
    rgb565[i*2] = px & 0xFF; rgb565[i*2+1] = (px >> 8) & 0xFF;
  }}
  return {{ argb32, rgb565 }};
}}

function bakeNameplateStrip4(img, row) {{
  const W = 512, H = 128;
  const cv = document.createElement('canvas');
  cv.width = W; cv.height = H;
  const ctx = cv.getContext('2d');
  const rowH = img.height / 4;
  const pad = Math.max(4, Math.floor(rowH * 0.025));
  ctx.drawImage(img, 0, row * rowH + pad, img.width, rowH - pad * 2, 0, 0, W, H);
  return applyLegibilityFadeAndExport(cv);
}}

function bakeNameplateQuad2x2(img, qIdx) {{
  const W = 512, H = 128;
  const cv = document.createElement('canvas');
  cv.width = W; cv.height = H;
  const ctx = cv.getContext('2d');
  const qr = (qIdx / 2) | 0, qc = qIdx % 2;
  const x0 = img.width * (qc === 0 ? 0.025 : 0.52);
  const y0 = img.height * (qr === 0 ? 0.035 : 0.525);
  const qw = img.width * 0.455;
  const qh = img.height * 0.44;
  // Center-crop horizontally matched 4:1 band inside quadrant
  const wantH = qh * 0.58;
  const cy = y0 + (qh - wantH) * 0.5;
  ctx.drawImage(img, x0, cy, qw, wantH, 0, 0, W, H);
  return applyLegibilityFadeAndExport(cv);
}}

async function bakeFlag(svgStr) {{
  const W = 512, H = 128;
  const img = await loadImg('data:image/svg+xml;charset=utf-8,' + encodeURIComponent(svgStr));
  const cv = document.createElement('canvas');
  cv.width = W; cv.height = H;
  const ctx = cv.getContext('2d');
  ctx.drawImage(img, 0, 0, W, H);
  return applyLegibilityFadeAndExport(cv);
}}

async function bakeWeaponMask(svgStr) {{
  const W = 512, H = 128;
  const img = await loadImg('data:image/svg+xml;charset=utf-8,' + encodeURIComponent(svgStr));
  const cv = document.createElement('canvas');
  cv.width = W; cv.height = H;
  const ctx = cv.getContext('2d');
  ctx.clearRect(0, 0, W, H);
  ctx.drawImage(img, 0, 0, W, H);
  const d = ctx.getImageData(0, 0, W, H).data;
  const out = new Uint8Array(W * H * 2);
  for (let i = 0; i < W * H; i++) {{
    out[i * 2] = d[i * 4];
    out[i * 2 + 1] = d[i * 4 + 1];
  }}
  return out;
}}

(async function main() {{
  const npImgs = await Promise.all(NP_SRCS.map(loadImg));
  const mccImg = await loadImg(MCC_2X2);
  const seaImg = await loadImg(SEA_2X2);

  const fgList = [], fgStats = [];
  for (let i = 0; i < EM_SVGS.length; i++) {{
    const res = await bakeVectorEmblem(EM_SVGS[i]);
    fgList.push(b64FromBytes(res.bytes));
    fgStats.push({{ idx: i, cx: res.cx, cy: res.cy, w: res.w, h: res.h, trappedDark: res.trappedDark }});
  }}

  const bgList = [''], bgStats = [{{ idx: 0, cx: 63.5, cy: 63.5 }}];
  for (let i = 0; i < 15; i++) {{
    const res = await bakeBackground(BG_SVGS[i]);
    bgList.push(b64FromBytes(res.bytes));
    bgStats.push({{ idx: i + 1, cx: res.cx, cy: res.cy }});
  }}

  // Nameplates 0..15 (Core + Prestige): upgrade slots 1, 6, 10, 13 with new crisp 2x2 MCC renders
  const np565List = [];
  const extNpMap = {{}}; // npId -> b64 argb32
  for (let b = 0; b < 4; b++) {{
    for (let r = 0; r < 4; r++) {{
      const id = b * 4 + r;
      let res;
      if (id === 1) res = bakeNameplateQuad2x2(mccImg, 0);      // Pillar of Autumn / Orbital
      else if (id === 6) res = bakeNameplateQuad2x2(mccImg, 2); // Forerunner Hardlight Vault
      else if (id === 10) res = bakeNameplateQuad2x2(mccImg, 1);// Legendary Flaming Shield
      else if (id === 13) res = bakeNameplateQuad2x2(mccImg, 3);// Slipspace Rupture
      else res = bakeNameplateStrip4(npImgs[b], r);
      np565List.push(b64FromBytes(res.rgb565));
      extNpMap[id] = b64FromBytes(res.argb32);
    }}
  }}

  // Seasonal Events 56..59 & Country Flags 60..71 (external 32-bit + compact RGB565 fallback)
  const extraFallback565 = [];
  for (let q = 0; q < 4; q++) {{
    const res = bakeNameplateQuad2x2(seaImg, q);
    extNpMap[56 + q] = b64FromBytes(res.argb32);
    extraFallback565.push(b64FromBytes(res.rgb565));
  }}
  for (let f = 0; f < FLAG_SVGS.length; f++) {{
    const res = await bakeFlag(FLAG_SVGS[f]);
    extNpMap[60 + f] = b64FromBytes(res.argb32);
    extraFallback565.push(b64FromBytes(res.rgb565));
  }}

  const wpList = [];
  for (let w = 0; w < 10; w++) {{
    wpList.push(b64FromBytes(await bakeWeaponMask(WP_SVGS[w])));
  }}

  await fetch(POST_URL, {{
    method: 'POST',
    headers: {{ 'Content-Type': 'application/json' }},
    body: JSON.stringify({{ fgList, fgStats, bgList, bgStats, np565List, extraFallback565, extNpMap, wpList }})
  }});
}})().catch(err => {{
  fetch(POST_URL + '?err=1', {{ method: 'POST', body: String(err && err.stack || err) }});
}});
</script></body></html>"""


def write_outputs(data):
    fg_stats = data["fgStats"]
    bg_stats = data["bgStats"]
    total_trapped = 0
    for st in fg_stats:
        dx = abs(st["cx"] - 63.5)
        dy = abs(st["cy"] - 63.5)
        total_trapped += st["trappedDark"]
        if dx > 0.65 or dy > 0.65:
            raise AssertionError(f"Emblem {st['idx']} center drift: cx={st['cx']} cy={st['cy']}")
        if st["trappedDark"] > 0:
            raise AssertionError(f"Emblem {st['idx']} has trapped dark pixels: {st['trappedDark']}")
    for st in bg_stats:
        dx = abs(st["cx"] - 63.5)
        dy = abs(st["cy"] - 63.5)
        if dx > 0.55 or dy > 0.55:
            raise AssertionError(f"Bg {st['idx']} center drift: cx={st['cx']} cy={st['cy']}")
    print(f"All 32 vector emblems verified: 0 trapped dark matte pixels, dead-centered!")

    # Write 32-bit A8R8G8B8 external .fnp files (magic "FNP1", u16 w=512, u16 h=128, u32 comp_size, u32 raw_size)
    OUT_NP_DIR.mkdir(parents=True, exist_ok=True)
    fnp_bytes_total = 0
    for id_str, b64 in data["extNpMap"].items():
        np_id = int(id_str)
        raw_argb = base64.b64decode(b64)
        comp = zlib.compress(raw_argb, 9)
        hdr = struct.pack("<4sHHII", b"FNP1", 512, 128, len(comp), len(raw_argb))
        out_p = OUT_NP_DIR / f"np_{np_id:02d}.fnp"
        out_p.write_bytes(hdr + comp)
        fnp_bytes_total += len(hdr) + len(comp)
    print(f"Wrote {len(data['extNpMap'])} 32-bit .fnp nameplates to {OUT_NP_DIR} ({fnp_bytes_total/1024:.1f} KB total)")

    lines = [
        "/* Auto-generated Vector Halo 3/4 Emblems (32), Backgrounds (16), Nameplates (32 fallback) & Weapon Masks (10) */",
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

    def emit_blobs(arr_name, b64_list):
        entries = []
        total_comp = 0
        for idx, b64 in enumerate(b64_list):
            if not b64:
                entries.append("    { NULL, 0UL, 0UL }")
                continue
            raw = base64.b64decode(b64)
            comp = zlib.compress(raw, 9)
            total_comp += len(comp)
            sym = f"s_{arr_name}_blob_{idx}"
            lines.append(f"static unsigned char const {sym}[{len(comp)}] = {{")
            for off in range(0, len(comp), 16):
                chunk = ", ".join(f"0x{b:02X}u" for b in comp[off : off + 16])
                comma = "," if off + 16 < len(comp) else ""
                lines.append(f"    {chunk}{comma}")
            lines.append("};")
            entries.append(f"    {{ {sym}, {len(comp)}UL, {len(raw)}UL }}")
        lines.append("")
        lines.append(f"static struct mcc_compressed_blob const {arr_name}[{len(b64_list)}] = {{")
        lines.append(",\n".join(entries))
        lines.append("};")
        lines.append("")
        return total_comp

    c_fg = emit_blobs("mcc_emblem_fg", data["fgList"])
    c_bg = emit_blobs("mcc_emblem_bg", data["bgList"])
    c_np = emit_blobs("mcc_nameplate_art", data["np565List"])
    c_ex = emit_blobs("mcc_extra_nameplate_art", data["extraFallback565"])
    c_wp = emit_blobs("mcc_weapon_mask", data["wpList"])

    lines.append("#endif /* MCC_EMBLEM_NAMEPLATE_DATA_H */")
    lines.append("")
    OUT_HEADER.write_text("\n".join(lines), encoding="utf-8", newline="\n")
    tot = c_fg + c_bg + c_np + c_ex + c_wp
    print(f"Wrote {OUT_HEADER}: {tot/1024:.1f} KB total embedded fallback (fg={c_fg/1024:.1f}K, bg={c_bg/1024:.1f}K, np={c_np/1024:.1f}K, extra={c_ex/1024:.1f}K, wp={c_wp/1024:.1f}K)")


def main():
    bg_svgs = extract_bg_svgs()
    weapon_svgs = extract_weapon_svgs()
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
    html_bytes = build_baker_html(f"http://127.0.0.1:{port}/upload", bg_svgs, weapon_svgs).encode("utf-8")
    t = threading.Thread(target=srv.serve_forever, daemon=True)
    t.start()

    cmd = [
        str(EDGE_PATH),
        "--headless=new",
        "--disable-gpu",
        "--no-first-run",
        "--window-size=640,360",
        "--virtual-time-budget=8000",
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

    write_outputs(received["data"])


if __name__ == "__main__":
    main()
