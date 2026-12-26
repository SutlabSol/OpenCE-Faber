#!/usr/bin/env python3
"""
FaberCE Visual UI & HUD Theme Studio Server (stdlib-only HTTP + JSON API).
Runs locally on 127.0.0.1 and edits Faber_data/themes/<id>/ live, touching
Faber_data/themes/.reload_trigger so FaberCE hot-reloads on the next frame.
"""

from __future__ import annotations

import argparse
import base64
import html
import http.server
import io
import json
import os
import pathlib
import re
import shutil
import socket
import struct
import threading
import time
import tomllib
import urllib.parse
import webbrowser
import xml.etree.ElementTree as ET
import zipfile
import zlib
from pathlib import Path

STUDIO_DIR = Path(__file__).resolve().parent
SAFE_ID_RE = re.compile(r"^[A-Za-z0-9_-]{1,60}$")
SAFE_MAP_ID_RE = re.compile(r"^[a-z0-9_-]{1,60}$")
VALID_UPLOAD_CATEGORIES = {
    "menus", "menus/custom", "hud/images", "social", "forge", "cursor",
    "01_logos_and_headers", "02_buttons_and_panels", "03_menu_screens_and_maps",
    "03_menu_screens_and_maps/map_cards",
    "04_medals_skulls_and_icons", "05_hud", "06_social_drawer",
    "07_forge_ui", "08_fonts_and_cursor",
}

STOCK_CAMPAIGN_MAPS = [
    ("a10", "The Pillar of Autumn", "Escape intact as Covenant forces board your ship."),
    ("a30", "Halo", "Seek out surviving Marines and help them fight the Covenant."),
    ("a50", "The Truth and Reconciliation", "Board the Covenant cruiser and rescue Captain Keyes."),
    ("b30", "The Silent Cartographer", "Locate the map room that leads to Halo's control center."),
    ("b40", "Assault on the Control Room", "Fight through snowy canyons to seize the Control Room."),
    ("c10", "343 Guilty Spark", "Track down Captain Keyes in the ominous swamp facility."),
    ("c20", "The Library", "Retrieve the Activation Index alongside 343 Guilty Spark."),
    ("c40", "Two Betrayals", "Disable the Pulse Generators before Halo can be activated."),
    ("d20", "Keyes", "Fight aboard the infested Truth and Reconciliation to recover the neural implants."),
    ("d40", "The Maw", "Detonate the Pillar of Autumn's fusion reactors and escape."),
]

STOCK_MP_MAPS = [
    ("beavercreek", "Battle Creek", "Close-quarters canyon divided by two symmetrical bases and a stream."),
    ("sidewinder", "Sidewinder", "Glacial horseshoe gulch built for heavy vehicle assaults."),
    ("damnation", "Damnation", "Multi-tiered Covenant hydro facility with tight vertical sightlines."),
    ("ratrace", "Rat Race", "Twisting stone corridors rewarding flank speed and close combat."),
    ("prisoner", "Prisoner", "Vertical cage arena where holding the top walkways wins games."),
    ("hangemhigh", "Hang 'Em High", "Open warehouse catwalks built for sniper and pistol duels."),
    ("chillout", "Chill Out", "Compact industrial cryo-chambers with fast teleporter rotations."),
    ("carousel", "Derelict", "Rotating zero-gravity research station packed with power weapons."),
    ("boardingaction", "Boarding Action", "Two opposing ship hulls bridged only by teleporters and sightlines."),
    ("bloodgulch", "Blood Gulch", "Classic twin-base desert canyon built for Warthogs and CTF."),
    ("wizard", "Wizard", "Four-corner symmetrical stone shrine with elevated sniper perches."),
    ("putput", "Chiron TL34", "Interconnected teleporter maze for chaotic close-range skirmishes."),
    ("longest", "Longest", "Narrow parallel trench corridor built for non-stop close action."),
    ("icefields", "Ice Fields", "Frozen twin-fortress valley connected by icy bridges."),
    ("deathisland", "Death Island", "Massive tropical island fortified with coastal tunnels and Banshees."),
    ("dangercanyon", "Danger Canyon", "Twin-arch chasm with subterranean tunnels and sniper bluffs."),
    ("infinity", "Infinity", "Sprawling canyon stronghold connected by elevated skyways."),
    ("timberland", "Timberland", "Pine-forested basin anchored by twin hilltop bases."),
    ("gephyrophobia", "Gephyrophobia", "Towering cliffside chasm spanned by high-altitude suspension bridges."),
]

BACKUP_FILE_MAP = [
    ("theme.toml", "theme.toml"),
    ("map_cards.toml", "map_cards.toml"),
    ("menus/overrides.xml", "menus_overrides.xml"),
    ("05_hud/hud_layout.xml", "hud_layout.xml"),
    ("hud/hud_layout.xml", "hud_layout_legacy.xml"),
    ("overlays/overlays.xml", "overlays.xml"),
    ("forge/forge_ui.xml", "forge_ui.xml"),
    ("fonts/fonts.json", "fonts.json"),
]

THEMING_GUIDE_TEXT = """# FaberCE UI & Map Card Modding Guide

## Quick Workflows
1. In-Game Live Forge (`[F7]`): Open any screen or map selector and press `F7`. Drag/resize widgets, click `NAME` / `DESC` / `IMPORT PIC` on the Map Card Editor panel, then click `SAVE XML*`.
2. Companion Studio (`Launch_UI_Studio.bat`): Edit menus, `Maps & Cards`, HUD, overlays, Forge UI, palettes, and PNG artwork in your browser with automatic live reload.
3. Backups & One-Click Recovery: Every save snapshots editable files into `backup_last_good/`. Click `REVERT` in-game (`[F7]`) or `Restore Backup` in Studio anytime.

## `map_cards.toml` Canonical IDs
Entries use `[map."<canonical_id>"]` (`name`, `description`, `image`), matching map filenames (e.g. `a10`, `bloodgulch`, custom `.map` stems), so overrides stay locked to each map even when lists reorder.
"""

DEFAULT_HUD_ELEMENTS = [
    {"id": "shield_panel", "anchor": "top_right", "offset_x": 20, "offset_y": 18, "scale": 1.0, "tint": "", "visible": True, "default_rect": [430, 14, 190, 42]},
    {"id": "health_panel", "anchor": "top_right", "offset_x": 20, "offset_y": 58, "scale": 1.0, "tint": "", "visible": True, "default_rect": [470, 56, 150, 26]},
    {"id": "motion_sensor", "anchor": "bottom_left", "offset_x": 22, "offset_y": 22, "scale": 1.0, "tint": "", "visible": True, "default_rect": [22, 356, 102, 102]},
    {"id": "weapon_panel", "anchor": "top_left", "offset_x": 20, "offset_y": 18, "scale": 1.0, "tint": "", "visible": True, "default_rect": [20, 18, 170, 46]},
    {"id": "grenades", "anchor": "top_left", "offset_x": 20, "offset_y": 68, "scale": 1.0, "tint": "", "visible": True, "default_rect": [20, 68, 118, 28]},
    {"id": "crosshair", "anchor": "center", "offset_x": 0, "offset_y": 0, "scale": 1.0, "tint": "", "visible": True, "default_rect": [296, 216, 48, 48]},
    {"id": "timer", "anchor": "top_left", "offset_x": 260, "offset_y": 18, "scale": 1.0, "tint": "", "visible": True, "default_rect": [265, 16, 110, 26]},
    {"id": "nav_points", "anchor": "center", "offset_x": 0, "offset_y": 0, "scale": 1.0, "tint": "", "visible": True, "default_rect": [290, 150, 60, 32]},
    {"id": "damage_indicators", "anchor": "center", "offset_x": 0, "offset_y": 0, "scale": 1.0, "tint": "", "visible": True, "default_rect": [240, 160, 160, 160]},
    {"id": "flashlight", "anchor": "top_right", "offset_x": 20, "offset_y": 90, "scale": 1.0, "tint": "", "visible": True, "default_rect": [556, 90, 64, 22]},
]

DEFAULT_OVERLAY_ELEMENTS = [
    {"id": "firefight_status", "anchor": "bottom_left", "x": 14, "y": 284, "width": 196, "height": 56, "scale": 1.0, "side": "", "bg_color": "", "border_color": "", "text_color": "", "visible": True},
    {"id": "firefight_generators", "anchor": "top_left", "x": 14, "y": 106, "width": 136, "height": 80, "scale": 1.0, "side": "", "bg_color": "", "border_color": "", "text_color": "", "visible": True},
    {"id": "medals_popup", "anchor": "bottom_left", "x": 20, "y": 210, "width": 144, "height": 56, "scale": 1.0, "side": "", "bg_color": "", "border_color": "", "text_color": "", "visible": True},
    {"id": "campaign_score", "anchor": "center", "x": 170, "y": 110, "width": 300, "height": 220, "scale": 1.0, "side": "", "bg_color": "", "border_color": "", "text_color": "", "visible": True},
    {"id": "social_tab", "anchor": "top_right", "x": 0, "y": 0, "width": 24, "height": 152, "scale": 1.0, "side": "right", "bg_color": "", "border_color": "", "text_color": "", "visible": True},
    {"id": "social_drawer", "anchor": "top_right", "x": 0, "y": 0, "width": 248, "height": 340, "scale": 1.0, "side": "right", "bg_color": "", "border_color": "", "text_color": "", "visible": True},
    {"id": "social_chat", "anchor": "bottom_left", "x": 8, "y": 446, "width": 106, "height": 23, "scale": 1.0, "side": "", "bg_color": "", "border_color": "", "text_color": "", "visible": True},
    {"id": "social_feed", "anchor": "bottom_left", "x": 8, "y": 350, "width": 316, "height": 76, "scale": 1.0, "side": "", "bg_color": "", "border_color": "", "text_color": "", "visible": True},
    {"id": "fps_counter", "anchor": "bottom_right", "x": 560, "y": 456, "width": 76, "height": 20, "scale": 1.0, "side": "", "bg_color": "", "border_color": "", "text_color": "", "visible": True},
    {"id": "theater_bar", "anchor": "center", "x": 160, "y": 16, "width": 320, "height": 28, "scale": 1.0, "side": "", "bg_color": "", "border_color": "", "text_color": "", "visible": True},
    {"id": "armor_showcase", "anchor": "center", "x": 360, "y": 80, "width": 220, "height": 340, "scale": 1.0, "side": "", "bg_color": "", "border_color": "", "text_color": "", "visible": True},
    {"id": "overlay_menu", "anchor": "top_left", "x": 0, "y": 0, "width": 200, "height": 480, "scale": 1.0, "side": "left", "bg_color": "", "border_color": "", "text_color": "", "visible": True},
    {"id": "menu_nameplate", "anchor": "top_right", "x": 0, "y": 0, "width": 168, "height": 34, "scale": 1.0, "side": "", "bg_color": "", "border_color": "", "text_color": "", "visible": True, "relative_offset": True, "default_rect": [460, 6, 168, 34]},
    {"id": "faber_logo", "anchor": "top_right", "x": 0, "y": 0, "width": 104, "height": 18, "scale": 1.0, "side": "", "bg_color": "", "border_color": "", "text_color": "", "visible": True, "relative_offset": True, "default_rect": [524, 12, 104, 18]},
    {"id": "profile_edit_header", "anchor": "top_left", "x": 0, "y": 0, "width": 340, "height": 34, "scale": 1.0, "side": "", "bg_color": "", "border_color": "", "text_color": "", "visible": True, "relative_offset": True, "default_rect": [35, 11, 340, 34]},
]

FORGE_AREAS = [
    ("spawn_menu", "escape_menu_background.png", [16, 44, 210, 260]),
    ("preview_panel", "escape_menu_background.png", [16, 312, 210, 124]),
    ("properties_menu", "escape_menu_background.png", [410, 60, 214, 290]),
    ("top_bar", "panel_top_bar.png", [0, 0, 640, 28]),
    ("bottom_bar", "panel_bottom_bar.png", [0, 448, 640, 32]),
    ("save_modal", "escape_menu_background.png", [170, 130, 300, 180]),
    ("maps_modal", "panel_modal.png", [150, 110, 340, 240]),
    ("toast_bar", "panel_bottom_bar.png", [180, 408, 280, 28]),
    ("markers", "none", [240, 180, 160, 40]),
]


def discover_roots(explicit_data_root: str | None) -> tuple[Path, Path | None]:
    if explicit_data_root:
        dr = Path(explicit_data_root).resolve()
    else:
        dr = None
        for parent in [STUDIO_DIR, *STUDIO_DIR.parents]:
            if (parent / "FaberCE.exe").is_file() or (parent / "config.toml").is_file() or (parent / "port/assets").is_dir():
                dr = parent
                break
        if dr is None:
            dr = STUDIO_DIR.parent
    assets = (dr / "port/assets") if (dr / "port/assets").is_dir() else None
    if assets is None:
        for parent in [STUDIO_DIR, *STUDIO_DIR.parents]:
            if (parent / "port/assets").is_dir():
                assets = parent / "port/assets"
                break
    return dr, assets


def safe_rel_path(rel: str) -> str:
    clean = rel.replace("\\", "/").strip()
    if not clean or clean.startswith("/") or ":" in clean or "\x00" in clean:
        raise ValueError("Invalid relative path")
    parts = [p for p in clean.split("/") if p]
    if not parts or any(p in (".", "..") for p in parts):
        raise ValueError("Path traversal rejected")
    return "/".join(parts)


def safe_theme_id(tid: str) -> str:
    if not tid or not SAFE_ID_RE.match(tid):
        raise ValueError("Invalid theme id (use A-Z, 0-9, _, -)")
    return tid


def canonical_map_id(raw: str) -> str:
    stem = Path((raw or "").replace("\\", "/")).stem.lower()
    clean = re.sub(r"[^a-z0-9_-]+", "_", stem).strip("_")[:56]
    if not clean or not SAFE_MAP_ID_RE.match(clean):
        raise ValueError("Invalid canonical map id")
    return clean


def parse_map_cards_toml(text: str) -> dict[str, dict]:
    if not text.strip():
        return {}
    try:
        parsed = tomllib.loads(text)
    except Exception:
        return {}
    out: dict[str, dict] = {}
    raw_map = parsed.get("map") if isinstance(parsed.get("map"), dict) else parsed.get("maps", {})
    if isinstance(raw_map, dict):
        for raw_id, entry in raw_map.items():
            if not isinstance(entry, dict):
                continue
            try:
                mid = canonical_map_id(str(raw_id))
            except ValueError:
                continue
            out[mid] = {
                "name": str(entry.get("name", "") or ""),
                "description": str(entry.get("description", "") or ""),
                "image": str(entry.get("image", "") or ""),
            }
    return out


def format_map_cards_toml(cards: dict[str, dict]) -> str:
    def esc(val: str) -> str:
        return str(val or "").replace("\\", "\\\\").replace('"', '\\"').replace("\r", "").replace("\n", "\\n")

    lines = [
        "# FaberCE Per-Map Card Overrides (keys are canonical map filename stems)",
        "",
    ]
    for mid in sorted(cards.keys()):
        c = cards[mid]
        name = (c.get("name") or "").strip()
        desc = (c.get("description") or "").strip()
        img = (c.get("image") or "").strip()
        if not name and not desc and not img:
            continue
        lines.append(f'[map."{esc(mid)}"]')
        if name:
            lines.append(f'name = "{esc(name)}"')
        if desc:
            lines.append(f'description = "{esc(desc)}"')
        if img:
            lines.append(f'image = "{esc(img)}"')
        lines.append("")
    return "\n".join(lines)


MENU_LAYOUT_KEYS: dict[str, tuple[str, ...]] = {
    "server_browser": ("inherit", "classic", "modern"),
    "lobby": ("inherit", "classic", "modern"),
    "map_vote": ("inherit", "classic", "modern"),
    "map_selection": ("inherit", "classic", "modern"),
    "video_settings": ("inherit", "classic", "modern"),
    "map_selection_layout": ("inherit", "original", "filmstrip"),
    "map_thumbnail_style": ("inherit", "default", "original"),
}


def normalize_menu_layouts(raw: dict | None) -> dict[str, str]:
    src = raw if isinstance(raw, dict) else {}
    out: dict[str, str] = {}
    for key, allowed in MENU_LAYOUT_KEYS.items():
        val = str(src.get(key, "inherit") or "inherit").strip().lower()
        out[key] = val if val in allowed else "inherit"
    return out


def _identify_ui_map(path: Path) -> dict | None:
    """Validates a Halo Xbox (v5) or Custom Edition (v609) main-menu UI .map header."""
    try:
        size = path.stat().st_size
        if size < 0x800:
            return None
        with path.open("rb") as f:
            hdr = f.read(0x800)
        if len(hdr) < 0x800:
            return None
        if hdr[0:4] != b"daeh" or hdr[0x7FC:0x800] != b"toof":
            return None
        version = struct.unpack_from("<i", hdr, 0x04)[0]
        scenario_type = struct.unpack_from("<h", hdr, 0x60)[0]
        if version not in (5, 609) or scenario_type != 2:
            return None
        raw_name = hdr[0x20:0x40].split(b"\x00", 1)[0]
        internal_name = raw_name.decode("latin-1", errors="ignore").strip() or path.stem
        is_stock = (version == 5 and path.name.lower() == "ui.map")
        return {
            "kind": "ce" if version == 609 else "xbox",
            "version": int(version),
            "internal_name": internal_name,
            "size_bytes": int(size),
            "is_stock": is_stock,
        }
    except OSError:
        return None


def parse_simple_toml(text: str) -> dict:
    data: dict = {
        "name": "",
        "author": "",
        "version": "1.0",
        "inherits": "default",
        "description": "",
        "ui_map": "",
        "ui_style": "",
        "colors": {},
        "sections": {},
    }
    section = ""
    for raw in text.splitlines():
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        if line.startswith("[") and line.endswith("]"):
            section = line[1:-1].strip().lower()
            if section and section != "colors" and section not in data["sections"]:
                data["sections"][section] = {}
            continue
        if "=" not in line:
            continue
        k, v = line.split("=", 1)
        k = k.strip()
        if (k.startswith('"') and k.endswith('"')) or (k.startswith("'") and k.endswith("'")):
            k = k[1:-1]
        v = v.split("#", 1)[0].strip()
        if (v.startswith('"') and v.endswith('"')) or (v.startswith("'") and v.endswith("'")):
            v = v[1:-1]
        if section == "colors":
            data["colors"][k] = v
        elif section:
            data["sections"].setdefault(section, {})[k] = v
        else:
            data[k] = v
    return data


def format_theme_toml(meta: dict) -> str:
    def esc(val: str) -> str:
        return str(val or "").replace("\\", "\\\\").replace('"', '\\"')

    def fmt_key(k: str) -> str:
        if any(ch in k for ch in ("/", "\\", ":", ".", " ", "\t")):
            return f'"{esc(k)}"'
        return k

    lines = [
        f'name = "{esc(meta.get("name", meta.get("id", "")))}"',
        f'id = "{esc(meta.get("id", ""))}"',
        f'author = "{esc(meta.get("author", "User"))}"',
        f'version = "{esc(meta.get("version", "1.0"))}"',
        f'inherits = "{esc(meta.get("inherits", "default") or "default")}"',
        f'description = "{esc(meta.get("description", "Custom FaberCE UI & HUD theme pack."))}"',
    ]
    ui_map_val = str(meta.get("ui_map", "") or "").strip()
    ui_style_val = str(meta.get("ui_style", "") or "").strip()
    if ui_map_val:
        lines.append(f'ui_map = "{esc(ui_map_val)}"')
    if ui_style_val:
        lines.append(f'ui_style = "{esc(ui_style_val)}"')
    lines.extend([
        "",
        "[colors]",
    ])
    colors = meta.get("colors") or {}
    for slot in ("accent", "panel_fill", "panel_bottom", "text", "selected", "border"):
        val = (colors.get(slot) or "").strip()
        if val:
            lines.append(f'{slot} = "{esc(val)}"')
        else:
            lines.append(f'# {slot} = ""')
    sections = meta.get("sections") or {}
    for sec_name, entries in sections.items():
        if not sec_name or sec_name == "colors" or not isinstance(entries, dict):
            continue
        lines.append("")
        lines.append(f"[{sec_name}]")
        for ek, ev in entries.items():
            lines.append(f'{fmt_key(str(ek))} = "{esc(ev)}"')
    return "\n".join(lines) + "\n"


def read_config_ui_theme(data_root: Path) -> tuple[str, bool]:
    cfg = data_root / "config.toml"
    active = "default"
    hud_force = False
    if cfg.is_file():
        for raw in cfg.read_text(encoding="utf-8", errors="ignore").splitlines():
            s = raw.strip()
            if s.startswith("ui_theme ") or s.startswith("ui_theme="):
                v = s.split("=", 1)[1].split("#", 1)[0].strip().strip('"').strip("'")
                if v:
                    active = v
            elif s.startswith("ui_theme_hud_force"):
                v = s.split("=", 1)[1].split("#", 1)[0].strip().lower()
                hud_force = (v == "true")
    return active, hud_force


def write_config_ui_theme(data_root: Path, theme_id: str) -> None:
    cfg = data_root / "config.toml"
    if not cfg.is_file():
        cfg.write_text(f'[display]\nui_theme = "{theme_id}"\n', encoding="utf-8")
        return
    lines = cfg.read_text(encoding="utf-8", errors="ignore").splitlines()
    out = []
    in_display = False
    replaced = False
    for line in lines:
        s = line.strip()
        if s.startswith("[") and s.endswith("]"):
            if in_display and not replaced:
                out.append(f'ui_theme = "{theme_id}"')
                replaced = True
            in_display = (s[1:-1].strip().lower() == "display")
            out.append(line)
            continue
        if in_display and (s.startswith("ui_theme ") or s.startswith("ui_theme=")):
            out.append(f'ui_theme = "{theme_id}"')
            replaced = True
        else:
            out.append(line)
    if not replaced:
        if in_display:
            out.append(f'ui_theme = "{theme_id}"')
        else:
            out.extend(["", "[display]", f'ui_theme = "{theme_id}"'])
    cfg.write_text("\n".join(out) + "\n", encoding="utf-8")


class ThemeStudioService:
    def __init__(self, data_root: Path, assets_root: Path | None):
        self.data_root = data_root
        self.assets_root = assets_root
        self.themes_root = data_root / "Faber_data/themes"
        self.themes_root.mkdir(parents=True, exist_ok=True)

    def touch_reload_trigger(self) -> float:
        trig = self.themes_root / ".reload_trigger"
        ts = time.time()
        trig.write_text(f"{ts:.6f}\n", encoding="utf-8")
        return ts

    def list_themes(self) -> dict:
        active, hud_force = read_config_ui_theme(self.data_root)
        items = [{
            "id": "default",
            "name": "DEFAULT (FABERCE)",
            "author": "FaberCE",
            "version": "1.0",
            "inherits": "",
            "description": "Built-in FaberCE PC menus, high-res HUD redraws, and Overpass fonts.",
            "colors": {"accent": "#FF2896FF", "panel_fill": "#BF0A2649", "panel_bottom": "#BF050D1C"},
            "builtin": True,
        }]
        if self.themes_root.is_dir():
            for child in sorted(self.themes_root.iterdir(), key=lambda p: p.name.lower()):
                if not child.is_dir() or child.name.startswith(".") or child.name.lower() == "default":
                    continue
                if not SAFE_ID_RE.match(child.name):
                    continue
                meta = {"id": child.name, "name": child.name, "author": "User", "version": "1.0",
                        "inherits": "default", "description": "Custom UI/HUD theme pack.", "colors": {}}
                toml_file = child / "theme.toml"
                if toml_file.is_file():
                    parsed = parse_simple_toml(toml_file.read_text(encoding="utf-8", errors="ignore"))
                    for k, v in parsed.items():
                        if k == "colors":
                            meta["colors"] = v
                        elif v:
                            meta[k] = v
                meta["id"] = child.name
                meta["builtin"] = False
                items.append(meta)
        return {"active": active, "hud_force": hud_force, "themes_root": str(self.themes_root), "themes": items}

    def theme_dir(self, tid: str) -> Path:
        clean = safe_theme_id(tid)
        return self.themes_root / clean

    def create_theme(self, tid: str, name: str = "", author: str = "Player", inherits: str = "default", description: str = "") -> dict:
        clean = safe_theme_id(tid)
        if clean.lower() == "default":
            raise ValueError("Cannot overwrite built-in default theme")
        tdir = self.themes_root / clean
        if tdir.exists():
            raise ValueError(f"Theme '{clean}' already exists")
        for sub in ("menus", "menus/custom", "hud/images", "overlays", "social", "forge", "fonts", "cursor",
                    "03_menu_screens_and_maps/map_cards", "backup_last_good"):
            (tdir / sub).mkdir(parents=True, exist_ok=True)
        meta = {
            "id": clean,
            "name": name or clean,
            "author": author or "Player",
            "version": "1.0",
            "inherits": inherits or "default",
            "description": description or "Custom UI & HUD theme created with FaberCE Studio.",
            "colors": {},
        }
        (tdir / "theme.toml").write_text(format_theme_toml(meta), encoding="utf-8")
        (tdir / "map_cards.toml").write_text(format_map_cards_toml({}), encoding="utf-8")
        (tdir / "THEMING_GUIDE.md").write_text(THEMING_GUIDE_TEXT, encoding="utf-8")
        (tdir / "menus/overrides.xml").write_text('<?xml version="1.0" encoding="UTF-8"?>\n<menus>\n</menus>\n', encoding="utf-8")
        (tdir / "hud/hud_layout.xml").write_text('<?xml version="1.0" encoding="UTF-8"?>\n<hud_layout>\n</hud_layout>\n', encoding="utf-8")
        (tdir / "overlays/overlays.xml").write_text('<?xml version="1.0" encoding="UTF-8"?>\n<overlays>\n</overlays>\n', encoding="utf-8")
        (tdir / "fonts/fonts.json").write_text('{\n  "fonts": []\n}\n', encoding="utf-8")
        return meta

    def clone_theme(self, source_id: str, new_id: str, name: str = "") -> dict:
        clean_src = safe_theme_id(source_id)
        clean_dst = safe_theme_id(new_id)
        if clean_dst.lower() == "default":
            raise ValueError("Cannot overwrite built-in default theme")
        dst_dir = self.themes_root / clean_dst
        if dst_dir.exists():
            raise ValueError(f"Theme '{clean_dst}' already exists")
        if clean_src.lower() == "default":
            meta = self.create_theme(clean_dst, name=name or clean_dst, inherits="default",
                                     description="Cloned from FaberCE default UI & HUD templates.")
            return meta
        src_dir = self.themes_root / clean_src
        if not src_dir.is_dir():
            raise ValueError(f"Source theme '{clean_src}' not found")
        shutil.copytree(src_dir, dst_dir)
        meta = parse_simple_toml((dst_dir / "theme.toml").read_text(encoding="utf-8", errors="ignore")) if (dst_dir / "theme.toml").is_file() else {}
        meta["id"] = clean_dst
        meta["name"] = name or f"{meta.get('name', clean_src)} (Copy)"
        (dst_dir / "theme.toml").write_text(format_theme_toml(meta), encoding="utf-8")
        return meta

    def get_manifest(self, tid: str) -> dict:
        if tid.lower() == "default":
            base = dict(self.list_themes()["themes"][0])
            base["menu_layouts"] = normalize_menu_layouts(None)
            return base
        tdir = self.theme_dir(tid)
        if not tdir.is_dir():
            raise ValueError(f"Theme '{tid}' not found")
        meta = {"id": tid, "name": tid, "author": "User", "version": "1.0", "inherits": "default", "description": "", "ui_map": "", "ui_style": "", "colors": {}, "sections": {}}
        tf = tdir / "theme.toml"
        if tf.is_file():
            meta.update(parse_simple_toml(tf.read_text(encoding="utf-8", errors="ignore")))
        meta["id"] = tid
        meta["menu_layouts"] = normalize_menu_layouts(meta.get("sections", {}).get("menu_layouts"))
        ui_map_spec = str(meta.get("ui_map", "") or "").strip()
        bundled_path, is_stock = self._resolve_linked_ui_map_disk_path(tid, ui_map_spec) if ui_map_spec else (None, False)
        meta["ui_map_bundled"] = bool(
            bundled_path is not None and not is_stock and bundled_path.resolve().is_relative_to(tdir.resolve())
        )
        meta["ui_map_size_bytes"] = int(bundled_path.stat().st_size) if (bundled_path and bundled_path.is_file() and not is_stock) else 0
        return meta

    def save_manifest(self, tid: str, payload: dict) -> dict:
        if tid.lower() == "default":
            raise ValueError("Built-in default theme cannot be modified; create or clone a theme first")
        self.snapshot_backup(tid)
        tdir = self.theme_dir(tid)
        tdir.mkdir(parents=True, exist_ok=True)
        tf = tdir / "theme.toml"
        existing_meta = parse_simple_toml(tf.read_text(encoding="utf-8", errors="ignore")) if tf.is_file() else {}
        existing_sections = {}
        if "sections" in payload and isinstance(payload["sections"], dict):
            existing_sections = dict(payload["sections"])
        elif tf.is_file():
            existing_sections = existing_meta.get("sections", {})
        if "menu_layouts" in payload and isinstance(payload["menu_layouts"], dict):
            existing_sections["menu_layouts"] = normalize_menu_layouts(payload["menu_layouts"])
        elif "menu_layouts" in existing_sections and isinstance(existing_sections["menu_layouts"], dict):
            existing_sections["menu_layouts"] = normalize_menu_layouts(existing_sections["menu_layouts"])
        ui_map_val = payload.get("ui_map", existing_meta.get("ui_map", ""))
        ui_style_val = payload.get("ui_style", existing_meta.get("ui_style", ""))
        meta = {
            "id": tid,
            "name": payload.get("name", tid),
            "author": payload.get("author", "User"),
            "version": payload.get("version", "1.0"),
            "inherits": payload.get("inherits", "default"),
            "description": payload.get("description", ""),
            "ui_map": str(ui_map_val or "").strip(),
            "ui_style": str(ui_style_val or "").strip(),
            "colors": payload.get("colors", {}),
            "sections": existing_sections,
        }
        tf.write_text(format_theme_toml(meta), encoding="utf-8")
        meta["menu_layouts"] = normalize_menu_layouts(existing_sections.get("menu_layouts"))
        bundled_path, is_stock = self._resolve_linked_ui_map_disk_path(tid, meta["ui_map"]) if meta["ui_map"] else (None, False)
        meta["ui_map_bundled"] = bool(
            bundled_path is not None and not is_stock and bundled_path.resolve().is_relative_to(tdir.resolve())
        )
        meta["ui_map_size_bytes"] = int(bundled_path.stat().st_size) if (bundled_path and bundled_path.is_file() and not is_stock) else 0
        self.touch_reload_trigger()
        return meta

    def _resolve_linked_ui_map_disk_path(self, tid: str, ui_map_spec: str) -> tuple[Path | None, bool]:
        spec = str(ui_map_spec or "").replace("\\", "/").strip()
        if not spec:
            return None, True
        if spec.startswith("/") or ":" in spec or any(p == ".." for p in spec.split("/")):
            return None, False
        stripped = spec
        for prefix in ("custom_maps/", "maps/"):
            if stripped.lower().startswith(prefix):
                stripped = stripped[len(prefix):]
                break
        leaf_stem = stripped[:-4] if stripped.lower().endswith(".map") else stripped
        if leaf_stem.lower() == "ui" and not spec.lower().startswith("custom_maps/"):
            stock_path = self.data_root / "maps/ui.map"
            return (stock_path if stock_path.is_file() else None), True

        candidates: list[Path] = []
        if tid and tid.lower() != "default":
            tdir = self.themes_root / safe_theme_id(tid)
            candidates.extend([
                tdir / spec,
                tdir / f"{spec}.map",
                tdir / "maps" / spec,
                tdir / "maps" / f"{spec}.map",
                tdir / "maps" / stripped,
                tdir / "maps" / f"{stripped}.map",
                tdir / stripped,
                tdir / f"{stripped}.map",
            ])
        candidates.extend([
            self.data_root / "custom_maps" / stripped,
            self.data_root / "custom_maps" / f"{stripped}.map",
            self.data_root / "maps" / stripped,
            self.data_root / "maps" / f"{stripped}.map",
            self.data_root / spec,
            self.data_root / f"{spec}.map",
        ])
        seen: set[str] = set()
        for cand in candidates:
            key = str(cand).lower()
            if key in seen or cand.suffix.lower() != ".map" or not cand.is_file():
                continue
            seen.add(key)
            info = _identify_ui_map(cand)
            if info:
                return cand, bool(info["is_stock"])
        return None, False

    def list_ui_maps(self, tid: str | None = None) -> dict:
        items: list[dict] = []
        seen_ids: set[str] = set()

        def add_map(path: Path, map_id: str, bundled: bool) -> None:
            info = _identify_ui_map(path)
            if not info or info["is_stock"]:
                return
            key = map_id.lower()
            if key in seen_ids:
                return
            seen_ids.add(key)
            mb = info["size_bytes"] / (1024.0 * 1024.0)
            tag = "BUNDLED" if bundled else info["kind"].upper()
            items.append({
                "id": map_id,
                "label": f"{path.stem} [{tag}, {mb:.1f} MB]",
                "path_rel": f"maps/{path.name}" if bundled else map_id,
                "filename": path.name,
                "kind": info["kind"],
                "size_bytes": info["size_bytes"],
                "is_stock": False,
                "bundled": bundled,
            })

        if tid and tid.lower() != "default":
            tdir = self.themes_root / safe_theme_id(tid)
            for d in (tdir / "maps", tdir):
                if d.is_dir():
                    for p in sorted(d.glob("*.map"), key=lambda x: x.name.lower()):
                        add_map(p, f"maps/{p.name}", True)

        cm_dir = self.data_root / "custom_maps"
        if cm_dir.is_dir():
            for p in sorted(cm_dir.glob("*.map"), key=lambda x: x.name.lower()):
                add_map(p, f"custom_maps/{p.stem}", False)
            for sub in sorted(cm_dir.iterdir(), key=lambda x: x.name.lower()):
                if sub.is_dir():
                    for p in sorted(sub.glob("*.map"), key=lambda x: x.name.lower()):
                        add_map(p, f"custom_maps/{p.stem}", False)

        xm_dir = self.data_root / "maps"
        if xm_dir.is_dir():
            for p in sorted(xm_dir.glob("*.map"), key=lambda x: x.name.lower()):
                if p.name.lower() != "ui.map":
                    add_map(p, f"maps/{p.stem}", False)

        return {"maps": items}

    def bundle_ui_map(self, tid: str, ui_map_spec: str, ui_style: str = "") -> dict:
        if tid.lower() == "default":
            raise ValueError("Built-in default theme cannot be modified")
        tdir = self.theme_dir(tid)
        if not tdir.is_dir():
            raise ValueError(f"Theme '{tid}' not found")
        spec = str(ui_map_spec or "").strip()
        style = str(ui_style or "").strip()
        tf = tdir / "theme.toml"
        meta = parse_simple_toml(tf.read_text(encoding="utf-8", errors="ignore")) if tf.is_file() else {}
        meta["id"] = tid

        if not spec:
            meta["ui_map"] = ""
            if style:
                meta["ui_style"] = style
            tf.write_text(format_theme_toml(meta), encoding="utf-8")
            self.touch_reload_trigger()
            out = self.get_manifest(tid)
            out["bundled"] = False
            out["message"] = "Unlinked custom UI map (reverted to stock ui.map)."
            return out

        src_path, is_stock = self._resolve_linked_ui_map_disk_path(tid, spec)
        if is_stock:
            meta["ui_map"] = ""
            if style:
                meta["ui_style"] = style
            tf.write_text(format_theme_toml(meta), encoding="utf-8")
            self.touch_reload_trigger()
            out = self.get_manifest(tid)
            out["bundled"] = False
            out["message"] = "Stock ui.map is never bundled; unlinked custom UI map."
            return out
        if not src_path or not src_path.is_file():
            raise ValueError(f"UI map '{spec}' was not found or failed main-menu header validation")

        maps_dir = tdir / "maps"
        maps_dir.mkdir(parents=True, exist_ok=True)
        dst_path = maps_dir / src_path.name
        if src_path.resolve() != dst_path.resolve():
            shutil.copy2(src_path, dst_path)

        meta["ui_map"] = f"maps/{src_path.name}"
        if style:
            meta["ui_style"] = style
        tf.write_text(format_theme_toml(meta), encoding="utf-8")
        self.touch_reload_trigger()
        out = self.get_manifest(tid)
        out["bundled"] = True
        out["bundled_file"] = f"maps/{src_path.name}"
        out["bundled_size_bytes"] = int(dst_path.stat().st_size)
        out["message"] = f"Bundled '{src_path.name}' into theme folder!"
        return out

    def _resolve_menus_files(self, tid: str) -> dict[str, Path]:
        files: dict[str, Path] = {}
        if self.assets_root and (self.assets_root / "menus").is_dir():
            for p in sorted((self.assets_root / "menus").rglob("*.xml")):
                rel = p.relative_to(self.assets_root / "menus").as_posix()
                files[rel] = p
        if tid.lower() != "default":
            tdir = self.theme_dir(tid)
            mdir = tdir / "menus"
            if mdir.is_dir():
                for p in sorted(mdir.rglob("*.xml")):
                    rel = p.relative_to(mdir).as_posix()
                    if rel.lower() == "overrides.xml":
                        continue
                    files[rel] = p
        return files

    @staticmethod
    def _categorize_bitmap(name: str) -> str:
        low = name.lower()
        if any(k in low for k in ("gradient", "alert_bkd", "list_field", "desc_bkd", "_border", "semi_transparent", "bitmaps/black", "bitmaps/blue")):
            return "backdrop"
        if any(k in low for k in ("grafix", "options", "_pic", "levels", "unknown", "preview", "halo_logo", "gametype")):
            return "placeholder"
        if "header_" in low:
            return "header"
        if any(k in low for k in ("item", "button", "bkd", "arrow", "spinner")):
            return "button"
        return "other"

    def get_menus(self, tid: str) -> dict:
        files = self._resolve_menus_files(tid)
        widget_overrides: dict[str, dict] = {}
        bitmap_overrides: dict[tuple[str, int], dict] = {}
        ov_raw = ""
        if tid.lower() != "default":
            ov_path = self.theme_dir(tid) / "menus/overrides.xml"
            if ov_path.is_file():
                ov_raw = ov_path.read_text(encoding="utf-8", errors="ignore")
                try:
                    root = ET.fromstring(ov_raw)
                    for el in root.findall("override"):
                        w = el.attrib.get("widget", "")
                        b = el.attrib.get("bitmap", "")
                        if w:
                            widget_overrides[w] = dict(el.attrib)
                        elif el.attrib.get("parent") and el.attrib.get("child"):
                            widget_overrides[f"{el.attrib['parent']}::{el.attrib['child']}"] = dict(el.attrib)
                        elif b:
                            fidx = int(el.attrib.get("frame", "0") or 0)
                            bitmap_overrides[(b, fidx)] = {
                                "bitmap": b,
                                "frame": fidx,
                                "png": el.attrib.get("png", ""),
                            }
                except (ET.ParseError, ValueError):
                    pass

        parsed_roots: list[tuple[str, ET.Element]] = []
        bitmap_catalog: dict[str, dict] = {}
        for rel, path in files.items():
            try:
                root = ET.fromstring(path.read_text(encoding="utf-8", errors="ignore"))
            except ET.ParseError:
                continue
            parsed_roots.append((rel, root))
            for bm in root.findall("bitmap"):
                bname = bm.attrib.get("name", "")
                if not bname:
                    continue
                frames = []
                for idx, fr in enumerate(bm.findall("frame")):
                    ov_fr = bitmap_overrides.get((bname, idx))
                    stock_png = fr.attrib.get("png", "")
                    eff_png = ov_fr["png"] if (ov_fr and ov_fr.get("png")) else stock_png
                    frames.append({
                        "index": idx,
                        "png": eff_png,
                        "stock_png": stock_png,
                        "override_png": ov_fr["png"] if ov_fr else "",
                        "map": fr.attrib.get("map", ""),
                        "width": int(fr.attrib.get("width", 0) or 0),
                        "height": int(fr.attrib.get("height", 0) or 0),
                    })
                bitmap_catalog[bname] = {
                    "name": bname,
                    "category": self._categorize_bitmap(bname),
                    "frames": frames,
                }

        screens = []
        all_widgets_by_name: dict[str, dict] = {}
        for rel, root in parsed_roots:
            widgets_in_file = []
            screen_name = ""
            for w in root.findall("widget"):
                wname = w.attrib.get("name", "")
                if not wname:
                    continue
                if wname.endswith("_screen") or wname.endswith("main_menu"):
                    screen_name = wname
                item = {
                    "name": wname,
                    "type": w.attrib.get("type", "container"),
                    "left": int(w.attrib.get("left", 0) or 0),
                    "top": int(w.attrib.get("top", 0) or 0),
                    "width": int(w.attrib.get("width", 640) or 640),
                    "height": int(w.attrib.get("height", 480) or 480),
                    "bitmap": w.attrib.get("bitmap", ""),
                    "png": w.attrib.get("png", ""),
                    "color": w.attrib.get("color", "#FF2896FF"),
                    "text": w.attrib.get("text", ""),
                    "description": w.attrib.get("description", ""),
                    "hidden": w.attrib.get("hidden", "false").lower() in ("true", "1"),
                    "children": [],
                }
                for ch in w.findall("child"):
                    item["children"].append({
                        "widget": ch.attrib.get("widget", ""),
                        "x": int(ch.attrib.get("x", 0) or 0),
                        "y": int(ch.attrib.get("y", 0) or 0),
                    })
                if wname in widget_overrides:
                    item["overridden"] = True

                ov_png = widget_overrides.get(wname, {}).get("png", "")
                preview_png = ov_png or item["png"]
                if not preview_png and item["bitmap"] in bitmap_catalog:
                    frs = bitmap_catalog[item["bitmap"]]["frames"]
                    if frs and frs[0].get("png"):
                        preview_png = frs[0]["png"]
                item["preview_png"] = preview_png
                all_widgets_by_name[wname] = item
                widgets_in_file.append(item)
            if widgets_in_file:
                if not screen_name:
                    screen_name = widgets_in_file[0]["name"]
                screens.append({
                    "file": rel,
                    "screen": screen_name,
                    "widgets": widgets_in_file,
                })
        map_placeholders = [
            {"tag": "ui\\shell\\bitmaps\\sp_levels", "bitmap": 13, "label": "Unknown / Missing Map Placeholder (SP/UI)"},
            {"tag": "ui\\shell\\bitmaps\\mp_levels", "bitmap": 13, "label": "Unknown / Custom Map Placeholder (MP/Lobby)"},
        ]
        return {
            "screens": screens,
            "all_widgets": all_widgets_by_name,
            "overrides": list(widget_overrides.values()),
            "bitmap_overrides": list(bitmap_overrides.values()),
            "bitmaps": list(bitmap_catalog.values()),
            "map_placeholders": map_placeholders,
            "overrides_xml": ov_raw,
        }

    def save_menu_overrides(self, tid: str, overrides: list[dict], bitmap_overrides: list[dict] | None = None) -> dict:
        if tid.lower() == "default":
            raise ValueError("Built-in default theme cannot be modified")
        self.snapshot_backup(tid)
        tdir = self.theme_dir(tid)
        ov_path = tdir / "menus/overrides.xml"
        ov_path.parent.mkdir(parents=True, exist_ok=True)
        lines = ['<?xml version="1.0" encoding="UTF-8"?>', '<!-- Generated by FaberCE UI Theme Studio -->', "<menus>"]
        saved = 0
        for ov in overrides:
            w = (ov.get("widget") or "").strip()
            p = (ov.get("parent") or "").strip()
            c = (ov.get("child") or "").strip()
            attrs = []
            if w:
                attrs.append(f'widget="{html.escape(w, quote=True)}"')
            elif p and c:
                attrs.append(f'parent="{html.escape(p, quote=True)}"')
                attrs.append(f'child="{html.escape(c, quote=True)}"')
            else:
                continue
            for k in ("x", "y", "left", "top", "width", "height", "color", "align", "bitmap", "png", "hidden"):
                if k in ov and ov[k] != "" and ov[k] is not None:
                    val = str(ov[k]).lower() if k == "hidden" and isinstance(ov[k], bool) else str(ov[k])
                    attrs.append(f'{k}="{html.escape(val, quote=True)}"')
            lines.append("  <override " + " ".join(attrs) + "/>")
            saved += 1
        for bov in (bitmap_overrides or []):
            b = (bov.get("bitmap") or "").strip()
            png = (bov.get("png") or "").strip()
            if not b or not png:
                continue
            frame = int(bov.get("frame", 0) or 0)
            lines.append(
                f'  <override bitmap="{html.escape(b, quote=True)}" '
                f'frame="{frame}" png="{html.escape(png, quote=True)}"/>'
            )
            saved += 1
        lines.append("</menus>")
        xml_str = "\n".join(lines) + "\n"
        ov_path.write_text(xml_str, encoding="utf-8")
        self.touch_reload_trigger()
        return {"saved": saved, "xml": xml_str}

    def get_hud(self, tid: str) -> dict:
        by_id = {e["id"]: dict(e) for e in DEFAULT_HUD_ELEMENTS}
        textures = []
        raw_xml = ""
        if tid.lower() != "default":
            tdir = self.theme_dir(tid)
            hp = tdir / "05_hud/hud_layout.xml"
            if not hp.is_file():
                hp = tdir / "hud/hud_layout.xml"
            if hp.is_file():
                raw_xml = hp.read_text(encoding="utf-8", errors="ignore")
                try:
                    root = ET.fromstring(raw_xml)
                    for el in root.findall("element"):
                        eid = el.attrib.get("id", "")
                        if not eid:
                            continue
                        cur = by_id.setdefault(eid, {"id": eid, "anchor": "top_left", "offset_x": 0, "offset_y": 0, "scale": 1.0, "tint": "", "visible": True, "default_rect": [40, 40, 120, 40]})
                        if "anchor" in el.attrib: cur["anchor"] = el.attrib["anchor"]
                        if "offset_x" in el.attrib: cur["offset_x"] = int(el.attrib["offset_x"])
                        if "offset_y" in el.attrib: cur["offset_y"] = int(el.attrib["offset_y"])
                        if "scale" in el.attrib: cur["scale"] = float(el.attrib["scale"])
                        if "tint" in el.attrib: cur["tint"] = el.attrib["tint"]
                        if "visible" in el.attrib: cur["visible"] = el.attrib["visible"].lower() not in ("false", "0")
                        if "png" in el.attrib: cur["png"] = el.attrib["png"]
                    for tx in root.findall("texture"):
                        textures.append({
                            "tag": tx.attrib.get("tag", ""),
                            "bitmap": int(tx.attrib.get("bitmap", 0) or 0),
                            "png": tx.attrib.get("png", ""),
                            "match_stock_only": tx.attrib.get("match_stock_only", "false").lower() in ("true", "1"),
                        })
                except ET.ParseError:
                    pass
        return {"elements": list(by_id.values()), "textures": textures, "xml": raw_xml}

    def save_hud(self, tid: str, payload: dict) -> dict:
        if tid.lower() == "default":
            raise ValueError("Built-in default theme cannot be modified")
        self.snapshot_backup(tid)
        tdir = self.theme_dir(tid)
        hp = (tdir / "05_hud/hud_layout.xml") if (tdir / "05_hud").is_dir() else (tdir / "hud/hud_layout.xml")
        hp.parent.mkdir(parents=True, exist_ok=True)
        lines = ['<?xml version="1.0" encoding="UTF-8"?>', "<hud_layout>"]
        for el in payload.get("elements", []):
            eid = (el.get("id") or "").strip()
            if not eid:
                continue
            attrs = [f'id="{html.escape(eid, quote=True)}"']
            if el.get("anchor"): attrs.append(f'anchor="{html.escape(el["anchor"], quote=True)}"')
            if "offset_x" in el: attrs.append(f'offset_x="{int(el["offset_x"])}"')
            if "offset_y" in el: attrs.append(f'offset_y="{int(el["offset_y"])}"')
            if "scale" in el: attrs.append(f'scale="{float(el["scale"]):.2f}"')
            if el.get("tint"): attrs.append(f'tint="{html.escape(el["tint"], quote=True)}"')
            if not el.get("visible", True): attrs.append('visible="false"')
            if el.get("png"): attrs.append(f'png="{html.escape(el["png"], quote=True)}"')
            lines.append("  <element " + " ".join(attrs) + "/>")
        for tx in payload.get("textures", []):
            tag = (tx.get("tag") or "").strip()
            png = (tx.get("png") or "").strip()
            if not tag or not png:
                continue
            mso = "true" if tx.get("match_stock_only") else "false"
            lines.append(f'  <texture tag="{html.escape(tag, quote=True)}" bitmap="{int(tx.get("bitmap", 0))}" png="{html.escape(png, quote=True)}" match_stock_only="{mso}"/>')
        lines.append("</hud_layout>")
        xml_str = "\n".join(lines) + "\n"
        hp.write_text(xml_str, encoding="utf-8")
        self.touch_reload_trigger()
        return {"xml": xml_str}


    def get_overlays(self, tid: str) -> dict:
        by_id = {e["id"]: dict(e) for e in DEFAULT_OVERLAY_ELEMENTS}
        raw_xml = ""
        if tid.lower() != "default":
            op = self.theme_dir(tid) / "overlays/overlays.xml"
            if op.is_file():
                raw_xml = op.read_text(encoding="utf-8", errors="ignore")
                try:
                    root = ET.fromstring(raw_xml)
                    for el in root.findall("element"):
                        oid = el.attrib.get("id", "")
                        if not oid:
                            continue
                        cur = by_id.setdefault(oid, {"id": oid, "anchor": "top_left", "x": 20, "y": 20, "width": 160, "height": 60, "scale": 1.0, "side": "", "bg_color": "", "border_color": "", "text_color": "", "visible": True})
                        for a in ("anchor", "side", "bg_color", "border_color", "text_color", "png"):
                            if a in el.attrib: cur[a] = el.attrib[a]
                        for ia in ("x", "y", "width", "height"):
                            if ia in el.attrib: cur[ia] = int(el.attrib[ia])
                        if "scale" in el.attrib: cur["scale"] = float(el.attrib["scale"])
                        if "visible" in el.attrib: cur["visible"] = el.attrib["visible"].lower() not in ("false", "0")
                except ET.ParseError:
                    pass
        return {"elements": list(by_id.values()), "xml": raw_xml}

    def save_overlays(self, tid: str, payload: dict) -> dict:
        if tid.lower() == "default":
            raise ValueError("Built-in default theme cannot be modified")
        self.snapshot_backup(tid)
        op = self.theme_dir(tid) / "overlays/overlays.xml"
        op.parent.mkdir(parents=True, exist_ok=True)
        lines = ['<?xml version="1.0" encoding="UTF-8"?>', "<overlays>"]
        for el in payload.get("elements", []):
            oid = (el.get("id") or "").strip()
            if not oid:
                continue
            attrs = [f'id="{html.escape(oid, quote=True)}"']
            for a in ("anchor", "side", "bg_color", "border_color", "text_color", "png"):
                if el.get(a): attrs.append(f'{a}="{html.escape(str(el[a]), quote=True)}"')
            for ia in ("x", "y", "width", "height"):
                if ia in el and el[ia] is not None: attrs.append(f'{ia}="{int(el[ia])}"')
            if "scale" in el and el["scale"] is not None: attrs.append(f'scale="{float(el["scale"]):.2f}"')
            if not el.get("visible", True): attrs.append('visible="false"')
            lines.append("  <element " + " ".join(attrs) + "/>")
        lines.append("</overlays>")
        xml_str = "\n".join(lines) + "\n"
        op.write_text(xml_str, encoding="utf-8")
        self.touch_reload_trigger()
        return {"xml": xml_str}


    def get_forge(self, tid: str) -> dict:
        areas = {aid: {"id": aid, "font": "large", "size": 1.0, "title_color": "#FFFFFFFF", "text_color": "#FF2896FF",
                       "selected_color": "#FFFFFFFF", "bg_color": "#E805132C", "border_color": "#FF2896FF",
                       "background": png, "use_image": png != "none", "visible": True,
                       "x": rect[0], "y": rect[1], "width": rect[2], "height": rect[3]}
                 for aid, png, rect in FORGE_AREAS}
        xml_candidates = []
        if tid.lower() != "default":
            xml_candidates.append(self.theme_dir(tid) / "forge/forge_ui.xml")
        xml_candidates.append(self.data_root / "Faber_data/ui/forge_ui.xml")
        xml_candidates.append(self.data_root / "port/forge/assets/ui/forge_ui.xml")
        raw_xml = ""
        for cand in xml_candidates:
            if cand.is_file():
                raw_xml = cand.read_text(encoding="utf-8", errors="ignore")
                try:
                    root = ET.fromstring(raw_xml)
                    for aid, _, _ in FORGE_AREAS:
                        el = root.find(aid)
                        if el is not None:
                            for k in ("font", "title_color", "text_color", "selected_color", "bg_color", "border_color", "background"):
                                if k in el.attrib: areas[aid][k] = el.attrib[k]
                            if "size" in el.attrib: areas[aid]["size"] = float(el.attrib["size"])
                            if "use_image" in el.attrib: areas[aid]["use_image"] = el.attrib["use_image"].lower() in ("true", "1")
                            if "visible" in el.attrib: areas[aid]["visible"] = el.attrib["visible"].lower() not in ("false", "0")
                            for ik in ("x", "y", "width", "height"):
                                if ik in el.attrib: areas[aid][ik] = int(el.attrib[ik])
                except ET.ParseError:
                    pass
                break
        return {"areas": list(areas.values()), "xml": raw_xml}

    def save_forge(self, tid: str, payload: dict) -> dict:
        if tid.lower() == "default":
            raise ValueError("Built-in default theme cannot be modified")
        self.snapshot_backup(tid)
        fp = self.theme_dir(tid) / "forge/forge_ui.xml"
        fp.parent.mkdir(parents=True, exist_ok=True)
        lines = ['<?xml version="1.0" encoding="UTF-8"?>', "<forge_ui>"]
        for a in payload.get("areas", []):
            aid = safe_theme_id(a.get("id", ""))
            lines.append(
                f'  <{aid} font="{html.escape(str(a.get("font", "large")), quote=True)}" '
                f'size="{float(a.get("size", 1.0)):.2f}" '
                f'title_color="{html.escape(str(a.get("title_color", "#FFFFFFFF")), quote=True)}" '
                f'text_color="{html.escape(str(a.get("text_color", "#FF2896FF")), quote=True)}" '
                f'selected_color="{html.escape(str(a.get("selected_color", "#FFFFFFFF")), quote=True)}" '
                f'bg_color="{html.escape(str(a.get("bg_color", "#E805132C")), quote=True)}" '
                f'border_color="{html.escape(str(a.get("border_color", "#FF2896FF")), quote=True)}" '
                f'background="{html.escape(str(a.get("background", "none")), quote=True)}" '
                f'use_image="{"true" if a.get("use_image") else "false"}" '
                f'visible="{"true" if a.get("visible", True) else "false"}" '
                f'x="{int(a.get("x", 0))}" y="{int(a.get("y", 0))}" '
                f'width="{int(a.get("width", 200))}" height="{int(a.get("height", 120))}" />'
            )
        lines.append("</forge_ui>")
        xml_str = "\n".join(lines) + "\n"
        fp.write_text(xml_str, encoding="utf-8")
        self.touch_reload_trigger()
        return {"xml": xml_str}

    def snapshot_backup(self, tid: str) -> None:
        if tid.lower() == "default":
            return
        tdir = self.theme_dir(tid)
        if not tdir.is_dir():
            return
        bdir = tdir / "backup_last_good"
        bdir.mkdir(parents=True, exist_ok=True)
        for rel_src, bname in BACKUP_FILE_MAP:
            src = tdir / rel_src
            if src.is_file():
                shutil.copy2(src, bdir / bname)

    def has_backup(self, tid: str) -> bool:
        if tid.lower() == "default":
            return False
        bdir = self.theme_dir(tid) / "backup_last_good"
        if not bdir.is_dir():
            return False
        return any((bdir / bname).is_file() for _, bname in BACKUP_FILE_MAP)

    def restore_backup(self, tid: str) -> dict:
        if tid.lower() == "default":
            raise ValueError("Built-in default theme has no editable backup")
        tdir = self.theme_dir(tid)
        bdir = tdir / "backup_last_good"
        if not self.has_backup(tid):
            raise ValueError("No backup_last_good snapshot found for this theme")
        restored = []
        for rel_dst, bname in BACKUP_FILE_MAP:
            src = bdir / bname
            if src.is_file():
                dst = tdir / rel_dst
                dst.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(src, dst)
                restored.append(rel_dst)
        ts = self.touch_reload_trigger()
        return {"restored": restored, "trigger": ts}

    def _discover_custom_map_ids(self) -> list[str]:
        seen: dict[str, None] = {}
        stock_ids = {m[0] for m in STOCK_CAMPAIGN_MAPS} | {m[0] for m in STOCK_MP_MAPS}
        for folder in (
            self.data_root / "custom_maps",
            self.data_root / "GAME MAPS" / "custom_maps",
            self.data_root / "maps",
        ):
            if folder.is_dir():
                for mf in sorted(folder.rglob("*.map")):
                    try:
                        cid = canonical_map_id(mf.stem)
                    except ValueError:
                        continue
                    if cid not in stock_ids:
                        seen[cid] = None
        return list(seen.keys())

    def get_map_cards(self, tid: str) -> dict:
        overrides: dict[str, dict] = {}
        if tid.lower() != "default":
            mc_path = self.theme_dir(tid) / "map_cards.toml"
            if mc_path.is_file():
                overrides = parse_map_cards_toml(mc_path.read_text(encoding="utf-8", errors="ignore"))
        cards = []
        seen_ids: set[str] = set()
        for mid, dname, ddesc in STOCK_CAMPAIGN_MAPS:
            seen_ids.add(mid)
            ov = overrides.get(mid, {})
            cards.append({
                "map_id": mid,
                "category": "campaign",
                "default_name": dname,
                "default_description": ddesc,
                "name": ov.get("name", ""),
                "description": ov.get("description", ""),
                "image": ov.get("image", ""),
                "customized": bool(ov.get("name") or ov.get("description") or ov.get("image")),
            })
        for mid, dname, ddesc in STOCK_MP_MAPS:
            seen_ids.add(mid)
            ov = overrides.get(mid, {})
            cards.append({
                "map_id": mid,
                "category": "multiplayer",
                "default_name": dname,
                "default_description": ddesc,
                "name": ov.get("name", ""),
                "description": ov.get("description", ""),
                "image": ov.get("image", ""),
                "customized": bool(ov.get("name") or ov.get("description") or ov.get("image")),
            })
        custom_ids = sorted(set(self._discover_custom_map_ids()) | (set(overrides.keys()) - seen_ids))
        for mid in custom_ids:
            ov = overrides.get(mid, {})
            cards.append({
                "map_id": mid,
                "category": "custom",
                "default_name": mid.replace("_", " ").title(),
                "default_description": "Halo Custom Edition map",
                "name": ov.get("name", ""),
                "description": ov.get("description", ""),
                "image": ov.get("image", ""),
                "customized": bool(ov.get("name") or ov.get("description") or ov.get("image")),
            })
        return {"theme_id": tid, "has_backup": self.has_backup(tid), "cards": cards}

    def save_map_card(self, tid: str, raw_map_id: str, payload: dict) -> dict:
        if tid.lower() == "default":
            raise ValueError("Built-in default theme cannot be modified")
        mid = canonical_map_id(raw_map_id)
        tdir = self.theme_dir(tid)
        tdir.mkdir(parents=True, exist_ok=True)
        self.snapshot_backup(tid)
        mc_path = tdir / "map_cards.toml"
        cards = parse_map_cards_toml(mc_path.read_text(encoding="utf-8", errors="ignore")) if mc_path.is_file() else {}
        cur = cards.get(mid, {"name": "", "description": "", "image": ""})
        if "name" in payload:
            cur["name"] = str(payload.get("name") or "").strip()[:95]
        if "description" in payload:
            cur["description"] = str(payload.get("description") or "").strip()[:383]
        if "image" in payload:
            img_val = str(payload.get("image") or "").strip()[:159]
            cur["image"] = safe_rel_path(img_val) if img_val else ""
        if cur["name"] or cur["description"] or cur["image"]:
            cards[mid] = cur
        else:
            cards.pop(mid, None)
        mc_path.write_text(format_map_cards_toml(cards), encoding="utf-8")
        ts = self.touch_reload_trigger()
        return {"map_id": mid, "card": cards.get(mid, {"name": "", "description": "", "image": ""}), "trigger": ts}

    def upload_map_card_image(self, tid: str, raw_map_id: str, data_b64: str) -> dict:
        if tid.lower() == "default":
            raise ValueError("Built-in default theme cannot be modified")
        mid = canonical_map_id(raw_map_id)
        res = self.upload_asset(tid, "03_menu_screens_and_maps/map_cards", f"{mid}.png", data_b64)
        saved = self.save_map_card(tid, mid, {"image": res["rel_path"]})
        return {**res, **saved}

    def delete_map_card(self, tid: str, raw_map_id: str) -> dict:
        if tid.lower() == "default":
            raise ValueError("Built-in default theme cannot be modified")
        mid = canonical_map_id(raw_map_id)
        tdir = self.theme_dir(tid)
        mc_path = tdir / "map_cards.toml"
        self.snapshot_backup(tid)
        cards = parse_map_cards_toml(mc_path.read_text(encoding="utf-8", errors="ignore")) if mc_path.is_file() else {}
        cards.pop(mid, None)
        mc_path.write_text(format_map_cards_toml(cards), encoding="utf-8")
        ts = self.touch_reload_trigger()
        return {"map_id": mid, "removed": True, "trigger": ts}

    def export_theme_zip(self, tid: str) -> bytes:
        if tid.lower() == "default":
            raise ValueError("Built-in default theme cannot be exported")
        tdir = self.theme_dir(tid)
        if not tdir.is_dir():
            raise ValueError(f"Theme '{tid}' not found")
        tf = tdir / "theme.toml"
        meta = parse_simple_toml(tf.read_text(encoding="utf-8", errors="ignore")) if tf.is_file() else {}
        ui_map_spec = str(meta.get("ui_map", "") or "").strip()
        extra_map_src: Path | None = None
        extra_map_arc = ""
        normalized_toml: str | None = None
        if ui_map_spec:
            src_map, is_stock = self._resolve_linked_ui_map_disk_path(tid, ui_map_spec)
            if src_map and not is_stock:
                arc_name = f"maps/{src_map.name}"
                already_inside = src_map.resolve().is_relative_to(tdir.resolve())
                if not already_inside:
                    extra_map_src = src_map
                    extra_map_arc = arc_name
                if meta.get("ui_map") != arc_name:
                    meta["id"] = tid
                    meta["ui_map"] = arc_name
                    normalized_toml = format_theme_toml(meta)

        buf = io.BytesIO()
        written_rels: set[str] = set()
        with zipfile.ZipFile(buf, "w", compression=zipfile.ZIP_DEFLATED) as zf:
            for item in sorted(tdir.rglob("*")):
                if not item.is_file():
                    continue
                rel = item.relative_to(tdir).as_posix()
                if rel.startswith("backup_last_good/"):
                    continue
                if normalized_toml is not None and rel.lower() == "theme.toml":
                    zf.writestr("theme.toml", normalized_toml.encode("utf-8"))
                else:
                    zf.write(item, rel)
                written_rels.add(rel.lower())
            if extra_map_src is not None and extra_map_arc.lower() not in written_rels:
                zf.write(extra_map_src, extra_map_arc)
        return buf.getvalue()

    def import_theme_zip(self, tid_hint: str, data_b64: str) -> dict:
        raw = base64.b64decode(data_b64, validate=True)
        if len(raw) > (128 << 20):
            raise ValueError("ZIP archive exceeds 128MB limit")
        clean_id = safe_theme_id(re.sub(r"[^A-Za-z0-9_-]+", "_", (tid_hint or "imported_theme").strip()).strip("_") or "imported_theme")
        if clean_id.lower() == "default":
            clean_id = "imported_default_custom"
        dst_dir = self.themes_root / clean_id
        idx = 2
        while dst_dir.exists() and idx < 99:
            dst_dir = self.themes_root / f"{clean_id[:52]}_{idx}"
            idx += 1
        if dst_dir.exists():
            raise ValueError("Target theme directory already exists")
        final_id = dst_dir.name
        buf = io.BytesIO(raw)
        dst_resolved = dst_dir.resolve()
        total_uncompressed = 0
        max_total_bytes = 256 << 20
        max_entries = 2000
        bundled_ui_maps: list[str] = []
        try:
            with zipfile.ZipFile(buf, "r") as zf:
                infos = zf.infolist()
                if len(infos) > max_entries:
                    raise ValueError("ZIP archive exceeds maximum entry count (2000)")
                # Detect optional single top-level wrapper folder
                non_dir = [i.filename.replace("\\", "/") for i in infos if not i.is_dir()]
                strip_prefix = ""
                if non_dir and all("/" in n for n in non_dir):
                    first_segs = {n.split("/", 1)[0] for n in non_dir}
                    if len(first_segs) == 1 and f"{next(iter(first_segs))}/theme.toml" in non_dir:
                        strip_prefix = next(iter(first_segs)) + "/"
                for info in infos:
                    if info.is_dir():
                        continue
                    name = info.filename.replace("\\", "/")
                    if strip_prefix and name.startswith(strip_prefix):
                        name = name[len(strip_prefix):]
                    rel = safe_rel_path(name)
                    if rel.startswith("backup_last_good/"):
                        continue
                    target = (dst_dir / rel).resolve()
                    if not target.is_relative_to(dst_resolved):
                        raise ValueError("Archive path escapes theme folder")
                    if info.file_size > max_total_bytes or total_uncompressed + info.file_size > max_total_bytes:
                        raise ValueError("ZIP archive uncompressed content exceeds 256MB limit")
                    data = zf.read(info)
                    total_uncompressed += len(data)
                    if total_uncompressed > max_total_bytes:
                        raise ValueError("ZIP archive uncompressed content exceeds 256MB limit")
                    target.parent.mkdir(parents=True, exist_ok=True)
                    target.write_bytes(data)
                    if rel.lower().endswith(".map"):
                        bundled_ui_maps.append(rel)
        except (zipfile.BadZipFile, zlib.error) as exc:
            shutil.rmtree(dst_dir, ignore_errors=True)
            raise ValueError("Invalid or corrupt ZIP archive") from exc
        except Exception:
            shutil.rmtree(dst_dir, ignore_errors=True)
            raise
        if not (dst_dir / "theme.toml").is_file():
            self.save_manifest(final_id, {"name": final_id, "author": "Imported", "version": "1.0", "inherits": "default"})
        out = self.get_manifest(final_id)
        out["bundled_ui_maps"] = bundled_ui_maps
        return out

    def get_fonts(self, tid: str) -> dict:
        tdir = self.theme_dir(tid) if tid.lower() != "default" else None
        fonts_list = []
        ttfs = []
        fjson = None
        if tdir:
            cand = tdir / "08_fonts_and_cursor/fonts.json"
            fjson = cand if cand.is_file() else (tdir / "fonts/fonts.json")
        elif self.assets_root:
            fjson = self.assets_root / "fonts/fonts.json"
        if fjson and fjson.is_file():
            try:
                fonts_list = json.loads(fjson.read_text(encoding="utf-8")).get("fonts", [])
            except Exception:
                pass
        if tdir:
            for sub in ("08_fonts_and_cursor", "fonts"):
                if (tdir / sub).is_dir():
                    for p in sorted((tdir / sub).glob("*.ttf")):
                        if p.name not in ttfs:
                            ttfs.append(p.name)
        if self.assets_root and (self.assets_root / "fonts").is_dir():
            for p in sorted((self.assets_root / "fonts").glob("*.ttf")):
                if p.name not in ttfs:
                    ttfs.append(p.name)
        return {"fonts": fonts_list, "available_ttf": ttfs}

    def save_fonts(self, tid: str, payload: dict) -> dict:
        if tid.lower() == "default":
            raise ValueError("Built-in default theme cannot be modified")
        fp = self.theme_dir(tid) / "fonts/fonts.json"
        fp.parent.mkdir(parents=True, exist_ok=True)
        out = {"fonts": payload.get("fonts", [])}
        fp.write_text(json.dumps(out, indent=2) + "\n", encoding="utf-8")
        self.touch_reload_trigger()
        return out

    def list_assets(self, tid: str) -> dict:
        res = {"theme_pngs": [], "stock_pngs": []}
        if tid.lower() != "default":
            tdir = self.theme_dir(tid)
            if tdir.is_dir():
                for p in sorted(tdir.rglob("*.png")):
                    res["theme_pngs"].append(p.relative_to(tdir).as_posix())
        if self.assets_root and self.assets_root.is_dir():
            for p in sorted(self.assets_root.rglob("*.png")):
                res["stock_pngs"].append(p.relative_to(self.assets_root).as_posix())
        return res

    def upload_asset(self, tid: str, category: str, filename: str, data_b64: str) -> dict:
        if tid.lower() == "default":
            raise ValueError("Built-in default theme cannot be modified")
        cat = category.replace("\\", "/").strip("/")
        if cat not in VALID_UPLOAD_CATEGORIES:
            raise ValueError(f"Invalid category '{category}'")
        fname = Path(filename).name
        if not fname.lower().endswith(".png") or "/" in fname or "\\" in fname or ".." in fname:
            raise ValueError("Filename must be a single .png file")
        raw = base64.b64decode(data_b64, validate=True)
        if not raw.startswith(b"\x89PNG\r\n\x1a\n"):
            raise ValueError("Uploaded data is not a valid PNG file")
        dst = self.theme_dir(tid) / cat / fname
        dst.parent.mkdir(parents=True, exist_ok=True)
        dst.write_bytes(raw)
        self.touch_reload_trigger()
        return {"rel_path": f"{cat}/{fname}", "bytes": len(raw)}

    def resolve_asset_bytes(self, tid: str, rel_path: str) -> bytes | None:
        clean = safe_rel_path(rel_path)
        if tid.lower() != "default":
            cand = self.theme_dir(tid) / clean
            if cand.is_file():
                return cand.read_bytes()
        for prefix in ("", "menus/", "hud/", "forge/"):
            p_str = clean[len(prefix):] if prefix and clean.startswith(prefix) else clean
            if self.assets_root:
                for root_sub in (self.assets_root, self.assets_root / "menus", self.assets_root / "hud"):
                    c = root_sub / p_str
                    if c.is_file():
                        return c.read_bytes()
            ui_c = self.data_root / "Faber_data/ui" / p_str
            if ui_c.is_file():
                return ui_c.read_bytes()
        return None


def make_handler(service: ThemeStudioService):
    class Handler(http.server.BaseHTTPRequestHandler):
        def log_message(self, format, *args):
            return

        def _send_json(self, code: int, obj: dict | list) -> None:
            raw = json.dumps(obj).encode("utf-8")
            self.send_response(code)
            self.send_header("Content-Type", "application/json; charset=utf-8")
            self.send_header("Content-Length", str(len(raw)))
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            self.wfile.write(raw)

        def _send_file(self, path: Path, ctype: str) -> None:
            raw = path.read_bytes()
            self.send_response(200)
            self.send_header("Content-Type", ctype)
            self.send_header("Content-Length", str(len(raw)))
            self.end_headers()
            self.wfile.write(raw)

        def _read_json_body(self) -> dict:
            length = int(self.headers.get("Content-Length", "0") or "0")
            if length <= 0 or length > (180 << 20):
                raise ValueError("Invalid request body length")
            return json.loads(self.rfile.read(length).decode("utf-8"))

        def do_GET(self):
            parsed = urllib.parse.urlparse(self.path)
            path = urllib.parse.unquote(parsed.path)
            qs = urllib.parse.parse_qs(parsed.query)
            try:
                if path in ("/", "/index.html"):
                    return self._send_file(STUDIO_DIR / "index.html", "text/html; charset=utf-8")
                if path == "/style.css":
                    return self._send_file(STUDIO_DIR / "style.css", "text/css; charset=utf-8")
                if path == "/app.js":
                    return self._send_file(STUDIO_DIR / "app.js", "application/javascript; charset=utf-8")
                if path == "/api/themes":
                    return self._send_json(200, service.list_themes())
                if path == "/api/ui-maps":
                    t_param = (qs.get("theme") or [""])[0].strip() or None
                    if t_param:
                        t_param = safe_theme_id(t_param)
                    return self._send_json(200, service.list_ui_maps(t_param))
                if path.startswith("/api/theme/"):
                    parts = path.split("/", 4)
                    if len(parts) < 5:
                        return self._send_json(404, {"error": "Not found"})
                    tid = safe_theme_id(parts[3])
                    sub = parts[4]
                    if sub == "manifest":
                        return self._send_json(200, service.get_manifest(tid))
                    if sub == "menus":
                        return self._send_json(200, service.get_menus(tid))
                    if sub == "hud":
                        return self._send_json(200, service.get_hud(tid))
                    if sub == "overlays":
                        return self._send_json(200, service.get_overlays(tid))
                    if sub == "forge":
                        return self._send_json(200, service.get_forge(tid))
                    if sub == "fonts":
                        return self._send_json(200, service.get_fonts(tid))
                    if sub == "map-cards":
                        return self._send_json(200, service.get_map_cards(tid))
                    if sub == "guide":
                        return self._send_json(200, {"markdown": THEMING_GUIDE_TEXT})
                    if sub == "export-zip":
                        zbytes = service.export_theme_zip(tid)
                        self.send_response(200)
                        self.send_header("Content-Type", "application/zip")
                        self.send_header("Content-Disposition", f'attachment; filename="{tid}.zip"')
                        self.send_header("Content-Length", str(len(zbytes)))
                        self.end_headers()
                        self.wfile.write(zbytes)
                        return
                    if sub == "assets":
                        return self._send_json(200, service.list_assets(tid))
                if path.startswith("/api/asset/"):
                    rest = path[len("/api/asset/"):]
                    tid, _, rel = rest.partition("/")
                    tid = safe_theme_id(tid)
                    data = service.resolve_asset_bytes(tid, rel)
                    if data is None:
                        return self._send_json(404, {"error": "Asset not found"})
                    self.send_response(200)
                    self.send_header("Content-Type", "image/png")
                    self.send_header("Content-Length", str(len(data)))
                    self.end_headers()
                    self.wfile.write(data)
                    return
                return self._send_json(404, {"error": "Unknown route"})
            except ValueError as e:
                return self._send_json(400, {"error": str(e)})
            except Exception as e:
                return self._send_json(500, {"error": str(e)})

        def do_POST(self):
            parsed = urllib.parse.urlparse(self.path)
            path = urllib.parse.unquote(parsed.path)
            try:
                body = self._read_json_body() if int(self.headers.get("Content-Length", "0") or "0") > 0 else {}
                if path == "/api/themes/create":
                    return self._send_json(200, service.create_theme(
                        body.get("id", ""), body.get("name", ""), body.get("author", "Player"),
                        body.get("inherits", "default"), body.get("description", "")))
                if path == "/api/themes/clone":
                    return self._send_json(200, service.clone_theme(
                        body.get("source_id", "default"), body.get("new_id", ""), body.get("name", "")))
                if path == "/api/themes/activate":
                    tid = safe_theme_id(body.get("id", "default"))
                    write_config_ui_theme(service.data_root, tid)
                    ts = service.touch_reload_trigger()
                    return self._send_json(200, {"active": tid, "trigger": ts})
                if path == "/api/reload":
                    return self._send_json(200, {"trigger": service.touch_reload_trigger()})
                if path.startswith("/api/theme/") and path.endswith("/restore-backup"):
                    parts = path.split("/")
                    tid = safe_theme_id(parts[3])
                    return self._send_json(200, service.restore_backup(tid))
                if path.startswith("/api/theme/") and path.endswith("/bundle-ui-map"):
                    parts = path.split("/")
                    tid = safe_theme_id(parts[3])
                    return self._send_json(200, service.bundle_ui_map(
                        tid,
                        body.get("ui_map", ""),
                        body.get("ui_style", "")))
                if path == "/api/themes/import-zip":
                    return self._send_json(200, service.import_theme_zip(
                        body.get("theme_id", body.get("filename", "imported_theme")),
                        body.get("data_base64", "")))
                if path.startswith("/api/theme/") and "/map-cards/" in path and path.endswith("/image"):
                    parts = path.split("/")
                    if len(parts) >= 7:
                        tid = safe_theme_id(parts[3])
                        mid = parts[5]
                        return self._send_json(200, service.upload_map_card_image(tid, mid, body.get("data_base64", "")))
                if path.startswith("/api/theme/") and path.endswith("/assets/upload"):
                    parts = path.split("/")
                    tid = safe_theme_id(parts[3])
                    return self._send_json(200, service.upload_asset(
                        tid, body.get("category", "menus/custom"),
                        body.get("filename", ""), body.get("data_base64", "")))
                return self._send_json(404, {"error": "Unknown route"})
            except ValueError as e:
                return self._send_json(400, {"error": str(e)})
            except Exception as e:
                return self._send_json(500, {"error": str(e)})

        def do_PUT(self):
            parsed = urllib.parse.urlparse(self.path)
            path = urllib.parse.unquote(parsed.path)
            try:
                body = self._read_json_body()
                if path.startswith("/api/theme/"):
                    parts = path.split("/", 4)
                    tid = safe_theme_id(parts[3])
                    sub = parts[4]
                    if sub == "manifest":
                        return self._send_json(200, service.save_manifest(tid, body))
                    if sub == "menus/overrides":
                        return self._send_json(200, service.save_menu_overrides(
                            tid, body.get("overrides", []), body.get("bitmap_overrides", [])))
                    if sub == "hud":
                        return self._send_json(200, service.save_hud(tid, body))
                    if sub == "overlays":
                        return self._send_json(200, service.save_overlays(tid, body))
                    if sub == "forge":
                        return self._send_json(200, service.save_forge(tid, body))
                    if sub == "fonts":
                        return self._send_json(200, service.save_fonts(tid, body))
                    if sub.startswith("map-cards/"):
                        mid = sub.split("/", 1)[1]
                        return self._send_json(200, service.save_map_card(tid, mid, body))
                return self._send_json(404, {"error": "Unknown route"})
            except ValueError as e:
                return self._send_json(400, {"error": str(e)})
            except Exception as e:
                return self._send_json(500, {"error": str(e)})

        def do_DELETE(self):
            parsed = urllib.parse.urlparse(self.path)
            path = urllib.parse.unquote(parsed.path)
            try:
                if path.startswith("/api/theme/"):
                    parts = path.split("/", 4)
                    if len(parts) >= 5 and parts[4].startswith("map-cards/"):
                        tid = safe_theme_id(parts[3])
                        mid = parts[4].split("/", 1)[1]
                        return self._send_json(200, service.delete_map_card(tid, mid))
                return self._send_json(404, {"error": "Unknown route"})
            except ValueError as e:
                return self._send_json(400, {"error": str(e)})
            except Exception as e:
                return self._send_json(500, {"error": str(e)})

    return Handler


def pick_port(preferred: int) -> int:
    for p in range(preferred, preferred + 32):
        with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as s:
            try:
                s.bind(("127.0.0.1", p))
                return p
            except OSError:
                continue
    return 0


def main() -> None:
    parser = argparse.ArgumentParser(description="FaberCE Visual UI & HUD Theme Studio")
    parser.add_argument("--port", type=int, default=8765)
    parser.add_argument("--data-root", type=str, default=None)
    parser.add_argument("--no-browser", action="store_true")
    args = parser.parse_args()

    data_root, assets_root = discover_roots(args.data_root)
    service = ThemeStudioService(data_root, assets_root)
    port = pick_port(args.port)
    httpd = http.server.ThreadingHTTPServer(("127.0.0.1", port), make_handler(service))
    actual_port = httpd.server_address[1]
    url = f"http://127.0.0.1:{actual_port}/"
    print(f"FaberCE UI Theme Studio listening on {url}")
    print(f"Themes folder: {service.themes_root}")
    if not args.no_browser:
        threading.Timer(0.35, lambda: webbrowser.open(url)).start()
    try:
        httpd.serve_forever()
    except KeyboardInterrupt:
        print("\nShutting down UI Theme Studio.")
    finally:
        httpd.server_close()


if __name__ == "__main__":
    main()
