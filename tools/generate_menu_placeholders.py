#!/usr/bin/env python3
"""
Clean-Room Menu Placeholder Icon Replacements (NON_HANDDRAWN.md 13 frames).

Generates crisp 1024x512 (2x hi-res) transparent-background holographic menu
icons matching Halo's 1:1 top-left widget crop geometry:
  - mp_options__0, mp_options__1          (widget 307x244 -> 614x488 @ 2x, center 290, 204)
  - gametype_options__0, 3, 4, 6, 7       (widget 284x208 -> 568x416 @ 2x, center 284, 192)
  - profile_options__1, 3, 4, 5, 6, 8     (widget 279x202 -> 558x404 @ 2x, center 280, 196)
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
    ("port/assets/menus/ce/shell/main_menu/settings_select/player_setup/player_profile_edit/profile_options__1.png", "PLAYER NAME", 280, 196,
     '<rect x="160" y="64" width="192" height="84" rx="10" fill="#0d284d" stroke="#5cc9ff" stroke-width="5"/><rect x="180" y="88" width="40" height="36" rx="4" fill="#38bdf8"/><line x1="234" y1="96" x2="332" y2="96" stroke="#e0f2fe" stroke-width="5"/><line x1="234" y1="116" x2="306" y2="116" stroke="#7dd3fc" stroke-width="4"/>'),
    ("port/assets/menus/ce/shell/main_menu/settings_select/player_setup/player_profile_edit/profile_options__3.png", "CONTROLLER", 280, 196,
     '<path d="M176,104 C176,78 202,68 256,68 C310,68 336,78 336,104 L344,148 C344,162 322,168 308,154 L288,134 H224 L204,154 C190,168 168,162 168,148 Z" fill="#0d284d" stroke="#5cc9ff" stroke-width="5"/><circle cx="216" cy="100" r="10" fill="#38bdf8"/><circle cx="296" cy="100" r="10" fill="#38bdf8"/>'),
    ("port/assets/menus/ce/shell/main_menu/settings_select/player_setup/player_profile_edit/profile_options__4.png", "AUDIO SETTINGS", 280, 196,
     '<polygon points="184,92 222,92 262,56 262,158 222,122 184,122" fill="#0d284d" stroke="#5cc9ff" stroke-width="5"/><path d="M282,82 A34,34 0 0,1 282,132" fill="none" stroke="#7dd3fc" stroke-width="5" stroke-linecap="round"/><path d="M302,66 A54,54 0 0,1 302,148" fill="none" stroke="#38bdf8" stroke-width="5" stroke-linecap="round"/>'),
    ("port/assets/menus/ce/shell/main_menu/settings_select/player_setup/player_profile_edit/profile_options__5.png", "VIDEO SETTINGS", 280, 196,
     '<rect x="164" y="54" width="184" height="104" rx="8" fill="#0d284d" stroke="#5cc9ff" stroke-width="5"/><line x1="216" y1="172" x2="296" y2="172" stroke="#7dd3fc" stroke-width="6"/><line x1="256" y1="158" x2="256" y2="172" stroke="#7dd3fc" stroke-width="6"/><polygon points="204,132 238,94 268,118 296,82 326,132" fill="#38bdf8" opacity="0.75"/>'),
    ("port/assets/menus/ce/shell/main_menu/settings_select/player_setup/player_profile_edit/profile_options__6.png", "MOUSE & KEYBOARD", 280, 196,
     '<rect x="166" y="76" width="112" height="72" rx="8" fill="#0d284d" stroke="#5cc9ff" stroke-width="4"/><rect x="294" y="64" width="46" height="84" rx="22" fill="#0d284d" stroke="#5cc9ff" stroke-width="4"/><line x1="317" y1="68" x2="317" y2="96" stroke="#7dd3fc" stroke-width="4"/><line x1="184" y1="100" x2="260" y2="100" stroke="#7dd3fc" stroke-width="4"/><line x1="184" y1="120" x2="246" y2="120" stroke="#38bdf8" stroke-width="4"/>'),
    ("port/assets/menus/ce/shell/main_menu/settings_select/player_setup/player_profile_edit/profile_options__8.png", "NETWORK SETUP", 280, 196,
     '<circle cx="256" cy="108" r="52" fill="#0d284d" stroke="#5cc9ff" stroke-width="5"/><ellipse cx="256" cy="108" rx="26" ry="52" fill="none" stroke="#7dd3fc" stroke-width="3.5"/><line x1="204" y1="108" x2="308" y2="108" stroke="#7dd3fc" stroke-width="3.5"/><line x1="214" y1="82" x2="298" y2="82" stroke="#38bdf8" stroke-width="2.5"/><line x1="214" y1="134" x2="298" y2="134" stroke="#38bdf8" stroke-width="2.5"/>'),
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
