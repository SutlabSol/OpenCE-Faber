#!/usr/bin/env python3
"""
Clean-Room Original Arena Medals (38) & Modifier Skulls (43) Generator.

Renders crisp 96x96 RGBA icons via Edge Headless SVG->Canvas matching FaberCE's
blue/bronze/silver/gold/crimson beveled palette (zero Halo 3/Reach/MCC assets)
and writes to BOTH:
  - port/assets/medals/ & port/assets/menus/ce/port/medals/
  - port/assets/skulls/ & port/assets/menus/ce/port/skulls/
(plus optionally --sync-suite to mirror cleanly into FaberSuite).
"""

from __future__ import annotations

import argparse
import base64
import http.server
import json
import math
import shutil
import socketserver
import subprocess
import threading
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
EDGE_PATH = Path(r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe")

MEDALS = [
    "assassin", "avenger", "beat_down", "close_call", "death_from_the_grave",
    "double_kill", "first_strike", "grenade_stick", "headshot", "incineration",
    "inconceivable", "invincible", "killimanjaro", "killing_frenzy", "killing_spree",
    "killionaire", "killpocalypse", "killtacular", "killtastrophe", "killtrocity",
    "open_season", "overkill", "perfection", "rampage", "revenge", "running_riot",
    "sharpshooter", "shotgun_spree", "sniper_kill", "sniper_spree", "splatter",
    "splatter_spree", "stick_spree", "triple_kill", "unfriggenbelievable",
    "untouchable", "vehicular_manslaughter", "wheelman",
]

SKULLS = [
    "anger", "armistice", "assassins", "bandanna", "black_eye", "blind", "boom",
    "catch", "confetti_party", "dropped", "efficient", "envy", "eye_patch",
    "famine", "floor_is_lava", "fog", "foreign", "ghost", "give_and_take",
    "grunt_birthday_party", "grunt_funeral", "iron", "johnny_ammo", "leadhead",
    "lost", "m_rating", "malfunction", "mythic", "need_glasses",
    "outbreak", "pinata", "protected", "recession", "rip_and_tear",
    "scarab", "sputnik", "streaking", "swarm", "thats_just_wrong", "thunderstorm",
    "tough_luck", "unlocked", "woe_is_me",
]


def _poly(cx: float, cy: float, r: float, sides: int, rot_deg: float = -90.0) -> str:
    return " ".join(
        f"{cx + r * math.cos(math.radians(rot_deg + i * (360.0 / sides))):.1f},"
        f"{cy + r * math.sin(math.radians(rot_deg + i * (360.0 / sides))):.1f}"
        for i in range(sides)
    )


def _star(cx: float, cy: float, r_out: float, r_in: float, pts: int = 5, rot_deg: float = -90.0) -> str:
    coords = []
    for i in range(pts * 2):
        ang = math.radians(rot_deg + i * (180.0 / pts))
        r = r_out if (i % 2 == 0) else r_in
        coords.append(f"{cx + r * math.cos(ang):.1f},{cy + r * math.sin(ang):.1f}")
    return " ".join(coords)


MEDAL_DEFS = """<defs>
<linearGradient id="m_bronze" x1="0" y1="0" x2="1" y2="1"><stop offset="0%" stop-color="#f5c28c"/><stop offset="55%" stop-color="#b4692c"/><stop offset="100%" stop-color="#5c2f0c"/></linearGradient>
<linearGradient id="m_cobalt" x1="0" y1="0" x2="1" y2="1"><stop offset="0%" stop-color="#7dd3fc"/><stop offset="55%" stop-color="#1d4ed8"/><stop offset="100%" stop-color="#0f172a"/></linearGradient>
<linearGradient id="m_silver" x1="0" y1="0" x2="1" y2="1"><stop offset="0%" stop-color="#f8fafc"/><stop offset="55%" stop-color="#94a3b8"/><stop offset="100%" stop-color="#334155"/></linearGradient>
<linearGradient id="m_gold" x1="0" y1="0" x2="1" y2="1"><stop offset="0%" stop-color="#fef08a"/><stop offset="55%" stop-color="#eab308"/><stop offset="100%" stop-color="#854d0e"/></linearGradient>
<linearGradient id="m_crimson" x1="0" y1="0" x2="1" y2="1"><stop offset="0%" stop-color="#fca5a5"/><stop offset="55%" stop-color="#dc2626"/><stop offset="100%" stop-color="#450a0a"/></linearGradient>
<linearGradient id="m_emerald" x1="0" y1="0" x2="1" y2="1"><stop offset="0%" stop-color="#86efac"/><stop offset="55%" stop-color="#059669"/><stop offset="100%" stop-color="#064e3b"/></linearGradient>
<linearGradient id="m_violet" x1="0" y1="0" x2="1" y2="1"><stop offset="0%" stop-color="#e9d5ff"/><stop offset="55%" stop-color="#9333ea"/><stop offset="100%" stop-color="#3b0764"/></linearGradient>
<linearGradient id="m_cyan" x1="0" y1="0" x2="1" y2="1"><stop offset="0%" stop-color="#e0f2fe"/><stop offset="55%" stop-color="#06b6d4"/><stop offset="100%" stop-color="#083344"/></linearGradient>
</defs>"""


def medal_svg(name: str) -> str:
    multikill = {
        "double_kill": ("m_bronze", "hex", 2),
        "triple_kill": ("m_cobalt", "hex", 3),
        "overkill": ("m_silver", "hex", 4),
        "killtacular": ("m_gold", "hex", 5),
        "killtrocity": ("m_crimson", "oct", 6),
        "killimanjaro": ("m_violet", "oct", 7),
        "killtastrophe": ("m_cyan", "oct", 8),
        "killpocalypse": ("m_gold", "oct", 9),
        "killionaire": ("m_crimson", "star8", 10),
    }
    sprees = {
        "killing_spree": ("m_emerald", 1),
        "killing_frenzy": ("m_cobalt", 2),
        "running_riot": ("m_cyan", 3),
        "rampage": ("m_gold", 4),
        "untouchable": ("m_crimson", 5),
        "invincible": ("m_violet", 6),
        "inconceivable": ("m_cyan", 7),
        "unfriggenbelievable": ("m_gold", 8),
    }

    def frame(grad: str, kind: str) -> str:
        if kind == "hex":
            return (
                f'<polygon points="{_poly(48, 48, 42, 6)}" fill="url(#{grad})" stroke="#090d16" stroke-width="3"/>'
                f'<polygon points="{_poly(48, 48, 34, 6)}" fill="#0b1322" stroke="#e2e8f0" stroke-width="1.5" opacity="0.9"/>'
            )
        if kind == "oct":
            return (
                f'<polygon points="{_poly(48, 48, 42, 8, -67.5)}" fill="url(#{grad})" stroke="#090d16" stroke-width="3"/>'
                f'<polygon points="{_poly(48, 48, 34, 8, -67.5)}" fill="#0b1322" stroke="#f8fafc" stroke-width="1.5"/>'
            )
        if kind == "star8":
            return (
                f'<polygon points="{_star(48, 48, 45, 34, 8)}" fill="url(#m_gold)" stroke="#090d16" stroke-width="2.5"/>'
                f'<polygon points="{_poly(48, 48, 30, 8, -67.5)}" fill="url(#{grad})" stroke="#f8fafc" stroke-width="2"/>'
            )
        if kind == "diamond":
            return (
                f'<polygon points="48,5 91,48 48,91 5,48" fill="url(#{grad})" stroke="#090d16" stroke-width="3"/>'
                f'<polygon points="48,15 81,48 48,81 15,48" fill="#0b1322" stroke="#f8fafc" stroke-width="1.5"/>'
            )
        # Shield
        return (
            f'<path d="M12,12 H84 V52 C84,74 48,88 48,88 C48,88 12,74 12,52 Z" fill="url(#{grad})" stroke="#090d16" stroke-width="3"/>'
            f'<path d="M20,20 H76 V50 C76,66 48,78 48,78 C48,78 20,66 20,50 Z" fill="#0b1322" stroke="#f8fafc" stroke-width="1.5"/>'
        )

    body = ""
    if name in multikill:
        grad, kind, count = multikill[name]
        body = frame(grad, kind)
        if count <= 4:
            for i in range(count):
                cx = 48 + (i - (count - 1) * 0.5) * 14
                body += f'<polygon points="{_star(cx, 48, 7.5, 3.2, 5)}" fill="#f8fafc" stroke="#090d16" stroke-width="1.2"/>'
        else:
            # Ring of clean mini stars around a radiant central core
            body += f'<polygon points="{_star(48, 48, 13, 5.5, 4)}" fill="url(#m_gold)"/>'
            n_outer = min(8, count - 1)
            for i in range(n_outer):
                ang = math.radians(-90 + i * (360.0 / n_outer))
                sx = 48 + 22 * math.cos(ang)
                sy = 48 + 22 * math.sin(ang)
                body += f'<polygon points="{_star(sx, sy, 5, 2.2, 5)}" fill="#f8fafc"/>'
    elif name in sprees:
        grad, level = sprees[name]
        body = frame(grad, "shield")
        # Layered rising chevrons / flame crown
        chev_n = min(4, 1 + (level - 1) // 2)
        for i in range(chev_n):
            y = 58 - i * 10
            body += f'<polygon points="30,{y+5} 48,{y-5} 66,{y+5} 62,{y+10} 48,{y+2} 34,{y+10}" fill="url(#{grad})"/>'
        if level >= 5:
            body += f'<polygon points="{_star(48, 28, 9, 4, 5)}" fill="#fef08a"/>'
    else:
        # Tailored tactical diamonds / hexes for objective & weapon medals
        sym_map = {
            "headshot": ("m_crimson", "diamond", '<circle cx="48" cy="48" r="14" fill="none" stroke="#fca5a5" stroke-width="3"/><line x1="48" y1="26" x2="48" y2="70" stroke="#f8fafc" stroke-width="2.5"/><line x1="26" y1="48" x2="70" y2="48" stroke="#f8fafc" stroke-width="2.5"/><circle cx="48" cy="48" r="4" fill="#fef08a"/>'),
            "sniper_kill": ("m_emerald", "diamond", '<circle cx="48" cy="48" r="16" fill="none" stroke="#86efac" stroke-width="2.5"/><line x1="24" y1="48" x2="72" y2="48" stroke="#f8fafc" stroke-width="2"/><line x1="48" y1="24" x2="48" y2="72" stroke="#f8fafc" stroke-width="2"/><polygon points="48,38 56,48 48,58 40,48" fill="#34d399"/>'),
            "sniper_spree": ("m_emerald", "shield", '<circle cx="48" cy="45" r="16" fill="none" stroke="#34d399" stroke-width="3"/><line x1="28" y1="45" x2="68" y2="45" stroke="#f8fafc" stroke-width="2"/><line x1="48" y1="25" x2="48" y2="65" stroke="#f8fafc" stroke-width="2"/><polygon points="40,68 48,62 56,68 48,74" fill="#fef08a"/>'),
            "sharpshooter": ("m_cobalt", "diamond", '<circle cx="48" cy="48" r="14" fill="none" stroke="#7dd3fc" stroke-width="3"/><circle cx="48" cy="48" r="6" fill="#38bdf8"/>'),
            "grenade_stick": ("m_cyan", "hex", '<circle cx="48" cy="48" r="16" fill="#06b6d4" stroke="#e0f2fe" stroke-width="2.5"/><polygon points="48,26 53,43 70,48 53,53 48,70 43,53 26,48 43,43" fill="#e0f2fe"/>'),
            "stick_spree": ("m_cyan", "shield", '<circle cx="48" cy="46" r="14" fill="#06b6d4" stroke="#f8fafc" stroke-width="2.5"/><polygon points="34,70 48,60 62,70 48,78" fill="#7dd3fc"/>'),
            "assassin": ("m_violet", "diamond", '<polygon points="48,22 58,56 48,74 38,56" fill="#e9d5ff"/><polygon points="32,56 64,56 48,64" fill="#c084fc"/>'),
            "beat_down": ("m_silver", "hex", '<rect x="32" y="34" width="32" height="28" rx="6" fill="#cbd5e1" stroke="#0f172a" stroke-width="2"/><rect x="36" y="40" width="24" height="6" fill="#38bdf8"/>'),
            "avenger": ("m_cobalt", "shield", f'<polygon points="{_star(48, 46, 18, 7, 4)}" fill="#7dd3fc"/><circle cx="48" cy="46" r="6" fill="#fef08a"/>'),
            "revenge": ("m_crimson", "shield", '<polygon points="30,36 48,64 66,36 56,36 48,50 40,36" fill="#fca5a5"/>'),
            "close_call": ("m_gold", "hex", '<polygon points="52,24 34,50 48,50 42,72 64,44 50,44" fill="#fef08a"/>'),
            "death_from_the_grave": ("m_violet", "hex", '<polygon points="48,24 62,36 58,58 38,58 34,36" fill="#d8b4fe"/><rect x="42" y="60" width="12" height="10" rx="2" fill="#f8fafc"/>'),
            "first_strike": ("m_gold", "diamond", '<polygon points="54,22 34,50 48,50 40,74 64,44 50,44" fill="#fef08a"/>'),
            "incineration": ("m_crimson", "hex", '<path d="M48,24 C60,36 64,48 58,64 C54,70 42,70 38,64 C32,48 36,38 48,24 Z" fill="#fb923c"/><path d="M48,38 C54,46 55,56 48,64 C41,56 42,46 48,38 Z" fill="#fef08a"/>'),
            "open_season": ("m_gold", "shield", '<rect x="28" y="34" width="40" height="10" rx="2" fill="#cbd5e1"/><rect x="34" y="50" width="28" height="10" rx="2" fill="#eab308"/>'),
            "shotgun_spree": ("m_crimson", "shield", '<rect x="26" y="40" width="44" height="10" rx="2" fill="#fca5a5"/><polygon points="36,64 48,56 60,64" fill="#fef08a"/>'),
            "splatter": ("m_bronze", "hex", '<path d="M26,56 L36,36 H60 L70,56 Z" fill="#f5c28c"/><circle cx="34" cy="60" r="6" fill="#cbd5e1"/><circle cx="62" cy="60" r="6" fill="#cbd5e1"/>'),
            "splatter_spree": ("m_gold", "shield", '<path d="M28,50 L38,32 H58 L68,50 Z" fill="#fef08a"/><circle cx="36" cy="56" r="5.5" fill="#cbd5e1"/><circle cx="60" cy="56" r="5.5" fill="#cbd5e1"/><polygon points="36,70 48,63 60,70" fill="#fb923c"/>'),
            "vehicular_manslaughter": ("m_crimson", "oct", '<path d="M26,52 L36,32 H60 L70,52 Z" fill="#fca5a5"/><circle cx="35" cy="58" r="6" fill="#f8fafc"/><circle cx="61" cy="58" r="6" fill="#f8fafc"/>'),
            "wheelman": ("m_cobalt", "hex", '<circle cx="48" cy="48" r="18" fill="none" stroke="#7dd3fc" stroke-width="5"/><line x1="32" y1="48" x2="64" y2="48" stroke="#e2e8f0" stroke-width="4"/><line x1="48" y1="48" x2="48" y2="66" stroke="#e2e8f0" stroke-width="4"/><circle cx="48" cy="48" r="5" fill="#fef08a"/>'),
            "perfection": ("m_gold", "star8", f'<polygon points="{_star(48, 48, 18, 8, 5)}" fill="#fef08a" stroke="#0f172a" stroke-width="1.5"/>'),
        }
        grad, kind, glyph = sym_map[name]
        body = frame(grad, kind) + glyph

    return f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 96 96" width="96" height="96">{MEDAL_DEFS}{body}</svg>'


SKULL_DEFS = """<defs>
<radialGradient id="s_bg" cx="50%" cy="40%" r="60%"><stop offset="0%" stop-color="#172a45"/><stop offset="100%" stop-color="#060c18"/></radialGradient>
<linearGradient id="s_cyan" x1="0" y1="0" x2="0" y2="1"><stop offset="0%" stop-color="#e0f2fe"/><stop offset="55%" stop-color="#38bdf8"/><stop offset="100%" stop-color="#0369a1"/></linearGradient>
<linearGradient id="s_steel" x1="0" y1="0" x2="0" y2="1"><stop offset="0%" stop-color="#f1f5f9"/><stop offset="55%" stop-color="#64748b"/><stop offset="100%" stop-color="#1e293b"/></linearGradient>
<linearGradient id="s_gold" x1="0" y1="0" x2="1" y2="1"><stop offset="0%" stop-color="#fef08a"/><stop offset="60%" stop-color="#eab308"/><stop offset="100%" stop-color="#854d0e"/></linearGradient>
</defs>"""


def skull_svg(name: str, idx: int) -> str:
    # Distinct faceted geometric cyber-skull (matches Board 2 Row 4)
    cranium_fill = "url(#s_steel)" if name in ("iron", "protected") else "url(#s_cyan)"
    rim_col = "#eab308" if name in ("mythic", "confetti_party", "grunt_birthday_party") else "#38bdf8"
    if name == "locked":
        rim_col = "#64748b"

    base_medallion = (
        f'<circle cx="48" cy="48" r="44" fill="url(#s_bg)" stroke="{rim_col}" stroke-width="3"/>'
        f'<circle cx="48" cy="48" r="39" fill="none" stroke="#1e3a5f" stroke-width="1"/>'
    )
    geometric_skull = (
        f'<polygon points="32,24 64,24 73,42 68,62 58,70 58,80 38,80 38,70 28,62 23,42" '
        f'fill="{cranium_fill}" stroke="#060b14" stroke-width="2.5" stroke-linejoin="round"/>'
        f'<polygon points="38,24 58,24 62,36 34,36" fill="#ffffff" opacity="0.22"/>'
        f'<polygon points="29,45 43,49 41,58 29,55" fill="#060b14"/>'
        f'<polygon points="67,45 53,49 55,58 67,55" fill="#060b14"/>'
        f'<polygon points="48,57 44,65 52,65" fill="#060b14"/>'
        f'<line x1="43" y1="71" x2="43" y2="79" stroke="#060b14" stroke-width="2"/>'
        f'<line x1="48" y1="71" x2="48" y2="79" stroke="#060b14" stroke-width="2"/>'
        f'<line x1="53" y1="71" x2="53" y2="79" stroke="#060b14" stroke-width="2"/>'
    )

    prop = ""
    if name == "bandanna":
        prop = '<path d="M22,34 Q48,28 74,34 L72,42 Q48,36 24,42 Z" fill="#1d4ed8" stroke="#93c5fd" stroke-width="1.5"/><polygon points="72,38 86,32 82,42" fill="#3b82f6"/>'
    elif name in ("grunt_birthday_party", "confetti_party", "pinata"):
        cols = ("#f43f5e", "#facc15", "#34d399", "#38bdf8", "#a855f7")
        pts = [(18, 22), (76, 20), (14, 52), (82, 48), (22, 74), (74, 74), (48, 13), (62, 16)]
        prop = "".join(
            f'<polygon points="{_poly(x, y, 5, 4, i*25)}" fill="{cols[i % len(cols)]}"/>'
            for i, (x, y) in enumerate(pts)
        )
    elif name in ("black_eye", "eye_patch"):
        prop = '<polygon points="27,43 45,48 43,60 27,57" fill="#dc2626" stroke="#fca5a5" stroke-width="1.5"/><line x1="20" y1="34" x2="48" y2="54" stroke="#f8fafc" stroke-width="2"/>'
    elif name == "blind":
        prop = '<rect x="22" y="44" width="52" height="14" rx="3" fill="#0f172a" stroke="#38bdf8" stroke-width="2"/>'
    elif name == "need_glasses":
        prop = '<rect x="26" y="43" width="18" height="14" rx="3" fill="none" stroke="#fde047" stroke-width="2.5"/><rect x="52" y="43" width="18" height="14" rx="3" fill="none" stroke="#fde047" stroke-width="2.5"/><line x1="44" y1="50" x2="52" y2="50" stroke="#fde047" stroke-width="2.5"/>'
    elif name in ("thunderstorm", "sputnik"):
        prop = '<polygon points="20,24 12,44 20,44 14,60 28,38 20,38" fill="#fde047"/><polygon points="76,24 68,44 76,44 70,60 84,38 76,38" fill="#fde047"/>'
    elif name == "mythic":
        prop = f'<polygon points="{_poly(48, 16, 10, 6)}" fill="url(#s_gold)" stroke="#0f172a" stroke-width="1.5"/><polygon points="{_star(48, 16, 6, 2.5, 4)}" fill="#fef08a"/>'
    elif name in ("boom", "grunt_funeral"):
        prop = f'<polygon points="{_star(48, 48, 42, 26, 8)}" fill="none" stroke="#fb923c" stroke-width="2.5" opacity="0.85"/>'
    elif name == "fog":
        prop = '<ellipse cx="32" cy="74" rx="18" ry="6" fill="#94a3b8" opacity="0.75"/><ellipse cx="64" cy="74" rx="18" ry="6" fill="#94a3b8" opacity="0.75"/>'
    elif name in ("assassins", "envy", "ghost"):
        prop = '<polygon points="48,14 58,28 38,28" fill="#c084fc"/><polygon points="24,44 72,44 68,64 28,64" fill="#3b0764" opacity="0.35"/>'
    elif name == "catch":
        prop = '<circle cx="76" cy="24" r="9" fill="#38bdf8" stroke="#e0f2fe" stroke-width="2"/>'
    elif name in ("famine", "johnny_ammo", "recession"):
        prop = '<rect x="18" y="66" width="12" height="18" rx="2" fill="#fbbf24" stroke="#0f172a" stroke-width="1.5"/><rect x="66" y="66" width="12" height="18" rx="2" fill="#ef4444" stroke="#0f172a" stroke-width="1.5"/>'
    elif name in ("anger", "tough_luck", "leadhead"):
        prop = '<polygon points="18,28 32,36 24,42" fill="#f87171"/><polygon points="78,28 64,36 72,42" fill="#f87171"/>'
    elif name in ("floor_is_lava", "scarab"):
        prop = '<path d="M16,78 Q32,68 48,78 T80,78" fill="none" stroke="#fb923c" stroke-width="4" stroke-linecap="round"/>'
    elif name == "unlocked":
        prop = f'<polygon points="{_star(74, 22, 9, 4, 5)}" fill="#34d399"/>'
    else:
        # Distinct angular tactical collar/badge by deterministic index
        col = ("#38bdf8", "#a78bfa", "#34d399", "#fbbf24", "#fb7185")[idx % 5]
        pip_cnt = 1 + (idx % 3)
        prop = "".join(
            f'<polygon points="{_poly(48 + (p - (pip_cnt - 1) * 0.5) * 14, 15, 4.5, 4)}" fill="{col}"/>'
            for p in range(pip_cnt)
        )

    return f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 96 96" width="96" height="96">{SKULL_DEFS}{base_medallion}{geometric_skull}{prop}</svg>'


def rasterize_svgs(svgs: list[str], size: int = 96) -> list[Image.Image]:
    received: dict = {}

    class Handler(http.server.BaseHTTPRequestHandler):
        def do_GET(self):
            self.send_response(200)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header("Content-Length", str(len(html_bytes)))
            self.end_headers()
            self.wfile.write(html_bytes)

        def do_POST(self):
            ln = int(self.headers.get("Content-Length", "0"))
            received["data"] = json.loads(self.rfile.read(ln).decode("utf-8"))
            self.send_response(200)
            self.end_headers()
            self.wfile.write(b"ok")

        def log_message(self, *a):
            pass

    srv = socketserver.TCPServer(("127.0.0.1", 0), Handler)
    port = srv.server_address[1]
    html = f"""<!DOCTYPE html><html><head><meta charset="utf-8"></head><body><script>
const POST_URL = {json.dumps(f"http://127.0.0.1:{port}/upload")};
const SVGS = {json.dumps(svgs)};
const S = {size};
function loadImg(u){{return new Promise((res,rej)=>{{const i=new Image();i.onload=()=>res(i);i.onerror=rej;i.src=u;}});}}
(async function(){{
  const out = [];
  const cv = document.createElement('canvas'); cv.width = S; cv.height = S;
  const ctx = cv.getContext('2d');
  for (const s of SVGS) {{
    const img = await loadImg('data:image/svg+xml;charset=utf-8,' + encodeURIComponent(s));
    ctx.clearRect(0, 0, S, S);
    ctx.drawImage(img, 0, 0, S, S);
    const u8 = new Uint8Array(ctx.getImageData(0, 0, S, S).data.buffer);
    let str = '';
    for (let k=0;k<u8.length;k+=8192) str += String.fromCharCode.apply(null, u8.subarray(k, Math.min(u8.length, k+8192)));
    out.push(btoa(str));
  }}
  await fetch(POST_URL, {{method:'POST', headers:{{'Content-Type':'application/json'}}, body:JSON.stringify({{out}})}});
}})();
</script></body></html>"""
    html_bytes = html.encode("utf-8")
    t = threading.Thread(target=srv.serve_forever, daemon=True)
    t.start()
    subprocess.run(
        [str(EDGE_PATH), "--headless=new", "--disable-gpu", "--no-first-run", "--window-size=200,200",
         "--virtual-time-budget=12000", "--dump-dom", f"http://127.0.0.1:{port}/"],
        check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
    )
    srv.shutdown()
    srv.server_close()

    return [Image.frombytes("RGBA", (size, size), base64.b64decode(b)) for b in received["data"]["out"]]


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument(
        "--suite-root",
        default=str(Path(__file__).resolve().parent.parent.parent.parent / "FaberOnline" / "FaberOnline - Testing"),
    )
    args = ap.parse_args()

    medal_svgs = [medal_svg(n) for n in MEDALS]
    skull_svgs = [skull_svg(n, i) for i, n in enumerate(SKULLS)]

    medal_imgs = rasterize_svgs(medal_svgs, 96)
    skull_imgs = rasterize_svgs(skull_svgs, 96)

    roots = [ROOT]
    sr = Path(args.suite_root)
    if sr.is_dir():
        roots.append(sr)

    for repo in roots:
        for rel in ("port/assets/medals", "port/assets/menus/ce/port/medals"):
            d = repo / rel
            if d.is_dir():
                for name, im in zip(MEDALS, medal_imgs):
                    im.save(d / f"{name}.png", optimize=True)
        for rel in ("port/assets/skulls", "port/assets/menus/ce/port/skulls"):
            d = repo / rel
            if d.is_dir():
                for name, im in zip(SKULLS, skull_imgs):
                    im.save(d / f"{name}.png", optimize=True)

    print(f"Generated 38 clean-room medals & 45 clean-room skulls across {len(roots)} repo(s)")


if __name__ == "__main__":
    main()
