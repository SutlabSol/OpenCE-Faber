#!/usr/bin/env python3
"""
Clean-Room Menu Placeholder Icon Replacements (NON_HANDDRAWN.md 13 frames).

Generates crisp 1024x512 (2x hi-res) transparent-background holographic menu
icons matching Halo's 1:1 top-left widget crop geometry:
  - mp_options__0, mp_options__1          (widget 307x244 -> 614x488 @ 2x, center 290, 204)
  - gametype_options__0, 3, 4, 6, 7       (widget 284x208 -> 568x416 @ 2x, center 284, 192)
  - profile_options__1, 3, 4, 5, 6, 8, 9, 10, 11 (widget 279x202 -> 558x404 @ 2x, center 280, 196)
"""

from __future__ import annotations

import base64
import http.server
import json
import socketserver
import subprocess
import threading
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
EDGE_PATH = Path(r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe")

# Each local icon is authored in a centered 512x256 coordinate space around (256, 108).
SPECS = [
    ("port/assets/menus/ce/shell/main_menu/multiplayer_type_select/mp_options__0.png", "SPLIT SCREEN", 290, 204,
     '<rect x="176" y="48" width="160" height="104" rx="10" fill="#0d284d" stroke="#5cc9ff" stroke-width="5"/><line x1="176" y1="100" x2="336" y2="100" stroke="#7dd3fc" stroke-width="4"/><circle cx="220" cy="74" r="10" fill="#38bdf8"/><circle cx="292" cy="126" r="10" fill="#38bdf8"/>'),
    ("port/assets/menus/ce/shell/main_menu/multiplayer_type_select/mp_options__1.png", "SYSTEM LINK / LAN", 290, 204,
     '<rect x="150" y="64" width="66" height="72" rx="8" fill="#0d284d" stroke="#5cc9ff" stroke-width="4"/><rect x="296" y="64" width="66" height="72" rx="8" fill="#0d284d" stroke="#5cc9ff" stroke-width="4"/><path d="M216,100 H296" stroke="#7dd3fc" stroke-width="6" stroke-dasharray="10 6"/><circle cx="256" cy="100" r="12" fill="#38bdf8"/>'),
    ("port/assets/menus/ce/shell/main_menu/settings_select/multiplayer_setup/playlist_edit/gametype_options__0.png", "GAMETYPE RULES", 284, 192,
     '<polygon points="256,36 322,74 322,146 256,184 190,146 190,74" fill="#0d284d" stroke="#5cc9ff" stroke-width="5"/><line x1="224" y1="88" x2="288" y2="88" stroke="#e0f2fe" stroke-width="5"/><line x1="224" y1="112" x2="288" y2="112" stroke="#7dd3fc" stroke-width="5"/><line x1="224" y1="136" x2="268" y2="136" stroke="#38bdf8" stroke-width="5"/>'),
    ("port/assets/menus/ce/shell/main_menu/settings_select/multiplayer_setup/playlist_edit/gametype_options__3.png", "TEAM PLAY", 284, 192,
     '<path d="M188,58 H242 V112 C242,142 215,160 215,160 C215,160 188,142 188,112 Z" fill="#1d4ed8" stroke="#93c5fd" stroke-width="4"/><path d="M270,58 H324 V112 C324,142 297,160 297,160 C297,160 270,142 270,112 Z" fill="#b91c1c" stroke="#fca5a5" stroke-width="4"/>'),
    ("port/assets/menus/ce/shell/main_menu/settings_select/multiplayer_setup/playlist_edit/gametype_options__4.png", "INDICATORS", 284, 192,
     '<circle cx="256" cy="108" r="52" fill="#0d284d" stroke="#5cc9ff" stroke-width="5"/><circle cx="256" cy="108" r="24" fill="none" stroke="#7dd3fc" stroke-width="4"/><polygon points="256,42 268,66 244,66" fill="#facc15"/><circle cx="288" cy="126" r="7" fill="#38bdf8"/>'),
    ("port/assets/menus/ce/shell/main_menu/settings_select/multiplayer_setup/playlist_edit/gametype_options__6.png", "WEAPONS & ITEMS", 284, 192,
     '<rect x="164" y="82" width="184" height="36" rx="8" fill="#0d284d" stroke="#5cc9ff" stroke-width="4"/><polygon points="236,118 268,118 256,154 226,154" fill="#38bdf8" stroke="#e0f2fe" stroke-width="3"/><line x1="184" y1="98" x2="320" y2="98" stroke="#e0f2fe" stroke-width="4"/>'),
    ("port/assets/menus/ce/shell/main_menu/settings_select/multiplayer_setup/playlist_edit/gametype_options__7.png", "VEHICLES", 284, 192,
     '<path d="M172,126 L202,82 H302 L340,126 Z" fill="#0d284d" stroke="#5cc9ff" stroke-width="5"/><circle cx="206" cy="134" r="22" fill="#091529" stroke="#7dd3fc" stroke-width="5"/><circle cx="306" cy="134" r="22" fill="#091529" stroke="#7dd3fc" stroke-width="5"/>'),
    ("port/assets/menus/ce/shell/main_menu/settings_select/player_setup/player_profile_edit/profile_options__1.png", "CONTROLS SETUP", 280, 196,
     '<rect x="148" y="54" width="216" height="108" rx="12" fill="#0b2447" stroke="#5cc9ff" stroke-width="4.5"/><rect x="206" y="72" width="28" height="26" rx="5" fill="#1d4ed8" stroke="#bae6fd" stroke-width="2.5"/><text x="220" y="90" text-anchor="middle" fill="#f0f9ff" font-family="Segoe UI,sans-serif" font-size="14" font-weight="800">W</text><rect x="172" y="104" width="28" height="26" rx="5" fill="#13386b" stroke="#7dd3fc" stroke-width="2.5"/><text x="186" y="122" text-anchor="middle" fill="#e0f2fe" font-family="Segoe UI,sans-serif" font-size="14" font-weight="800">A</text><rect x="206" y="104" width="28" height="26" rx="5" fill="#13386b" stroke="#7dd3fc" stroke-width="2.5"/><text x="220" y="122" text-anchor="middle" fill="#e0f2fe" font-family="Segoe UI,sans-serif" font-size="14" font-weight="800">S</text><rect x="240" y="104" width="28" height="26" rx="5" fill="#13386b" stroke="#7dd3fc" stroke-width="2.5"/><text x="254" y="122" text-anchor="middle" fill="#e0f2fe" font-family="Segoe UI,sans-serif" font-size="14" font-weight="800">D</text><rect x="284" y="74" width="60" height="14" rx="4" fill="#38bdf8" opacity="0.85"/><rect x="284" y="96" width="48" height="12" rx="4" fill="#7dd3fc" opacity="0.6"/><rect x="284" y="116" width="56" height="12" rx="4" fill="#38bdf8" opacity="0.45"/><rect x="192" y="138" width="128" height="12" rx="4" fill="#0f3261" stroke="#38bdf8" stroke-width="2"/>'),
    ("port/assets/menus/ce/shell/main_menu/settings_select/player_setup/player_profile_edit/profile_options__3.png", "MOUSE SETUP", 280, 196,
     '<rect x="210" y="46" width="76" height="122" rx="38" fill="#0b2447" stroke="#5cc9ff" stroke-width="5"/><line x1="212" y1="96" x2="284" y2="96" stroke="#7dd3fc" stroke-width="3.5"/><line x1="248" y1="48" x2="248" y2="96" stroke="#7dd3fc" stroke-width="3.5"/><rect x="242" y="64" width="12" height="22" rx="6" fill="#38bdf8" stroke="#e0f2fe" stroke-width="2"/><circle cx="316" cy="86" r="24" fill="none" stroke="#7dd3fc" stroke-width="3" stroke-dasharray="6 4"/><line x1="316" y1="54" x2="316" y2="118" stroke="#38bdf8" stroke-width="2.5"/><line x1="284" y1="86" x2="348" y2="86" stroke="#38bdf8" stroke-width="2.5"/><circle cx="316" cy="86" r="5" fill="#bae6fd"/><rect x="164" y="124" width="28" height="6" rx="2" fill="#38bdf8"/><rect x="164" y="136" width="20" height="6" rx="2" fill="#7dd3fc" opacity="0.7"/><rect x="164" y="148" width="12" height="6" rx="2" fill="#38bdf8" opacity="0.45"/>'),
    ("port/assets/menus/ce/shell/main_menu/settings_select/player_setup/player_profile_edit/profile_options__4.png", "AUDIO SETUP", 280, 196,
     '<polygon points="182,88 220,88 262,50 262,164 220,126 182,126" fill="#0b2447" stroke="#5cc9ff" stroke-width="5" stroke-linejoin="round"/><line x1="220" y1="88" x2="220" y2="126" stroke="#38bdf8" stroke-width="3" opacity="0.7"/><path d="M280,82 A34,34 0 0,1 280,132" fill="none" stroke="#bae6fd" stroke-width="5" stroke-linecap="round"/><path d="M298,66 A54,54 0 0,1 298,148" fill="none" stroke="#5cc9ff" stroke-width="5" stroke-linecap="round"/><path d="M316,52 A74,74 0 0,1 316,162" fill="none" stroke="#38bdf8" stroke-width="4" stroke-linecap="round" opacity="0.65"/>'),
    ("port/assets/menus/ce/shell/main_menu/settings_select/player_setup/player_profile_edit/profile_options__5.png", "VIDEO SETUP", 280, 196,
     '<rect x="164" y="50" width="184" height="106" rx="8" fill="#0b2447" stroke="#5cc9ff" stroke-width="5"/><rect x="174" y="60" width="164" height="86" rx="4" fill="#071832" stroke="#1e4d82" stroke-width="2"/><polygon points="184,136 226,88 262,118 294,78 330,136" fill="#38bdf8" opacity="0.65"/><circle cx="212" cy="80" r="9" fill="#bae6fd" opacity="0.85"/><path d="M182,76 V66 H194 M330,76 V66 H318 M182,128 V138 H194 M330,128 V138 H318" fill="none" stroke="#e0f2fe" stroke-width="2.5"/><line x1="256" y1="156" x2="256" y2="172" stroke="#7dd3fc" stroke-width="6"/><line x1="214" y1="172" x2="298" y2="172" stroke="#5cc9ff" stroke-width="6" stroke-linecap="round"/>'),
    ("port/assets/menus/ce/shell/main_menu/settings_select/player_setup/player_profile_edit/profile_options__6.png", "NETWORK SETUP", 280, 196,
     '<circle cx="256" cy="108" r="54" fill="#0b2447" stroke="#5cc9ff" stroke-width="5"/><ellipse cx="256" cy="108" rx="26" ry="54" fill="none" stroke="#7dd3fc" stroke-width="3.5"/><line x1="202" y1="108" x2="310" y2="108" stroke="#7dd3fc" stroke-width="3.5"/><line x1="212" y1="80" x2="300" y2="80" stroke="#38bdf8" stroke-width="2.5"/><line x1="212" y1="136" x2="300" y2="136" stroke="#38bdf8" stroke-width="2.5"/><circle cx="212" cy="80" r="6" fill="#bae6fd"/><circle cx="298" cy="136" r="6" fill="#bae6fd"/><circle cx="256" cy="108" r="6" fill="#38bdf8" stroke="#e0f2fe" stroke-width="2"/>'),
    ("port/assets/menus/ce/shell/main_menu/settings_select/player_setup/player_profile_edit/profile_options__8.png", "ABOUT & CREDITS", 280, 196,
     '<ellipse cx="256" cy="108" rx="68" ry="26" transform="rotate(-24 256 108)" fill="none" stroke="#5cc9ff" stroke-width="7"/><ellipse cx="256" cy="108" rx="68" ry="26" transform="rotate(-24 256 108)" fill="none" stroke="#e0f2fe" stroke-width="2" opacity="0.8"/><circle cx="256" cy="108" r="34" fill="#0b2447" stroke="#7dd3fc" stroke-width="4.5"/><circle cx="256" cy="91" r="5.5" fill="#bae6fd"/><rect x="251" y="103" width="10" height="25" rx="4" fill="#bae6fd"/>'),
    ("port/assets/menus/ce/shell/main_menu/settings_select/player_setup/player_profile_edit/profile_options__9.png", "GAMEPLAY", 280, 196,
     '<circle cx="256" cy="108" r="54" fill="#0b2447" stroke="#5cc9ff" stroke-width="4.5"/><circle cx="256" cy="108" r="38" fill="none" stroke="#38bdf8" stroke-width="2.5" stroke-dasharray="10 6"/><line x1="256" y1="42" x2="256" y2="66" stroke="#bae6fd" stroke-width="4" stroke-linecap="round"/><line x1="256" y1="150" x2="256" y2="174" stroke="#bae6fd" stroke-width="4" stroke-linecap="round"/><line x1="190" y1="108" x2="214" y2="108" stroke="#bae6fd" stroke-width="4" stroke-linecap="round"/><line x1="298" y1="108" x2="322" y2="108" stroke="#bae6fd" stroke-width="4" stroke-linecap="round"/><polygon points="240,84 272,84 280,102 275,120 266,128 266,136 246,136 246,128 237,120 232,102" fill="#38bdf8" stroke="#e0f2fe" stroke-width="2.5" stroke-linejoin="round"/><polygon points="239,104 251,107 249,116 239,113" fill="#061224"/><polygon points="273,104 261,107 263,116 273,113" fill="#061224"/><polygon points="256,115 252,123 260,123" fill="#061224"/>'),
    ("port/assets/menus/ce/shell/main_menu/settings_select/player_setup/player_profile_edit/profile_options__10.png", "USER INTERFACE", 280, 196,
     '<rect x="164" y="54" width="184" height="110" rx="10" fill="#0b2447" stroke="#5cc9ff" stroke-width="5"/><rect x="178" y="68" width="156" height="18" rx="4" fill="#1d4ed8" stroke="#7dd3fc" stroke-width="2"/><rect x="178" y="96" width="66" height="12" rx="3" fill="#bae6fd"/><rect x="178" y="114" width="56" height="10" rx="3" fill="#38bdf8" opacity="0.7"/><rect x="178" y="130" width="62" height="10" rx="3" fill="#38bdf8" opacity="0.5"/><rect x="178" y="146" width="48" height="10" rx="3" fill="#38bdf8" opacity="0.35"/><rect x="256" y="96" width="78" height="58" rx="5" fill="#071832" stroke="#facc15" stroke-width="2.5" stroke-dasharray="5 3"/><rect x="252" y="92" width="8" height="8" fill="#facc15"/><rect x="330" y="92" width="8" height="8" fill="#facc15"/><rect x="252" y="150" width="8" height="8" fill="#facc15"/><rect x="330" y="150" width="8" height="8" fill="#facc15"/><polygon points="296,116 296,144 304,137 312,148 317,144 309,133 319,133" fill="#f0f9ff" stroke="#091529" stroke-width="2"/>'),
    ("port/assets/menus/ce/shell/main_menu/settings_select/player_setup/player_profile_edit/profile_options__11.png", "SOCIAL", 280, 196,
     '<circle cx="204" cy="96" r="16" fill="#0e315d" stroke="#7dd3fc" stroke-width="3.5"/><path d="M174,148 C174,126 188,118 204,118 C220,118 234,126 234,148 Z" fill="#0e315d" stroke="#7dd3fc" stroke-width="3.5"/><circle cx="308" cy="96" r="16" fill="#0e315d" stroke="#7dd3fc" stroke-width="3.5"/><path d="M278,148 C278,126 292,118 308,118 C324,118 338,126 338,148 Z" fill="#0e315d" stroke="#7dd3fc" stroke-width="3.5"/><circle cx="256" cy="84" r="20" fill="#133d73" stroke="#bae6fd" stroke-width="4"/><path d="M218,154 C218,126 234,112 256,112 C278,112 294,126 294,154 Z" fill="#133d73" stroke="#bae6fd" stroke-width="4"/><rect x="284" y="46" width="54" height="32" rx="8" fill="#1d4ed8" stroke="#bae6fd" stroke-width="3"/><polygon points="296,78 292,89 308,78" fill="#1d4ed8" stroke="#bae6fd" stroke-width="2"/><circle cx="300" cy="62" r="3.5" fill="#f0f9ff"/><circle cx="311" cy="62" r="3.5" fill="#f0f9ff"/><circle cx="322" cy="62" r="3.5" fill="#f0f9ff"/>'),
]


def main() -> None:
    svgs = []
    for _, label, cx, cy, icon in SPECS:
        safe_label = label.replace("&", "&amp;")
        scale = 1.45
        icon_y = cy - 22
        svg = (
            f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1024 512" width="1024" height="512">'
            f'<defs><radialGradient id="bg" cx="50%" cy="50%" r="50%">'
            f'<stop offset="0%" stop-color="#143c73" stop-opacity="0.72"/>'
            f'<stop offset="65%" stop-color="#0b2245" stop-opacity="0.32"/>'
            f'<stop offset="100%" stop-color="#050d1e" stop-opacity="0.0"/>'
            f'</radialGradient></defs>'
            f'<circle cx="{cx}" cy="{cy}" r="165" fill="url(#bg)"/>'
            f'<g transform="translate({cx},{icon_y}) scale({scale}) translate(-256,-108)">{icon}</g>'
            f'<text x="{cx}" y="{cy + 124}" text-anchor="middle" fill="#bae6fd" font-family="Segoe UI, sans-serif" font-size="22" font-weight="700" letter-spacing="3">{safe_label}</text>'
            f'</svg>'
        )
        svgs.append(svg)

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
function loadImg(u){{return new Promise((res,rej)=>{{const i=new Image();i.onload=()=>res(i);i.onerror=rej;i.src=u;}});}}
(async function(){{
  const out = [];
  const cv = document.createElement('canvas'); cv.width = 1024; cv.height = 512;
  const ctx = cv.getContext('2d');
  for (const s of SVGS) {{
    const img = await loadImg('data:image/svg+xml;charset=utf-8,' + encodeURIComponent(s));
    ctx.clearRect(0, 0, 1024, 512);
    ctx.drawImage(img, 0, 0, 1024, 512);
    const u8 = new Uint8Array(ctx.getImageData(0, 0, 1024, 512).data.buffer);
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
        [str(EDGE_PATH), "--headless=new", "--disable-gpu", "--no-first-run", "--window-size=1100,600",
         "--virtual-time-budget=12000", "--dump-dom", f"http://127.0.0.1:{port}/"],
        check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
    )
    srv.shutdown()
    srv.server_close()

    for (rel, _, _, _, _), b64 in zip(SPECS, received["data"]["out"]):
        im = Image.frombytes("RGBA", (1024, 512), base64.b64decode(b64))
        p = ROOT / rel
        p.parent.mkdir(parents=True, exist_ok=True)
        im.save(p, optimize=True)
    print(f"Replaced {len(SPECS)} menu placeholder images (1024x512 crop-centered)")


if __name__ == "__main__":
    main()
