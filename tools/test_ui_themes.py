#!/usr/bin/env python3
"""
Tests for FaberCE UI & HUD Theme Customization, Live UI Forge [F7],
build staging, and the Companion Visual Theme Studio HTTP API.
"""

from __future__ import annotations

import base64
import importlib.util
import json
import socket
import struct
import tempfile
import threading
import urllib.error
import urllib.request
import xml.etree.ElementTree as ET
import zlib
from pathlib import Path
import http.server
import shutil
import subprocess
import sys

import pytest

ROOT = Path(__file__).resolve().parent.parent


def _load_studio_server():
    path = ROOT / "tools/ui_theme_studio/server.py"
    spec = importlib.util.spec_from_file_location("ui_theme_studio_server", path)
    mod = importlib.util.module_from_spec(spec)
    assert spec and spec.loader
    spec.loader.exec_module(mod)
    return mod


def _make_minimal_png(width: int = 2, height: int = 2) -> bytes:
    def chunk(tag: bytes, data: bytes) -> bytes:
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)

    ihdr = struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)
    raw_rows = b"".join(b"\x00" + (b"\x28\x96\xff\xff" * width) for _ in range(height))
    idat = zlib.compress(raw_rows)
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", idat) + chunk(b"IEND", b"")


def _http_request(url: str, method: str = "GET", payload: dict | None = None) -> tuple[int, dict | bytes]:
    data = None
    headers = {}
    if payload is not None:
        data = json.dumps(payload).encode("utf-8")
        headers["Content-Type"] = "application/json"
    req = urllib.request.Request(url, data=data, headers=headers, method=method)
    try:
        with urllib.request.urlopen(req, timeout=5) as resp:
            raw = resp.read()
            ctype = resp.headers.get("Content-Type", "")
            if "application/json" in ctype:
                return resp.status, json.loads(raw.decode("utf-8"))
            return resp.status, raw
    except urllib.error.HTTPError as e:
        raw = e.read()
        try:
            return e.code, json.loads(raw.decode("utf-8"))
        except Exception:
            return e.code, raw


def test_source_invariants_and_version_bump():
    eng_h = (ROOT / "port/forge/include/forge_engine.h").read_text(encoding="utf-8")
    from faberce_bump import read_forge_version
    assert f'#define FORGE_VERSION_STRING "{read_forge_version()}"' in eng_h
    assert "#define FORGE_NETWORK_VERSION 0x4631" in eng_h

    stats_c = (ROOT / "port/linux/game/firefight_stats.c").read_text(encoding="utf-8")
    from faberce_bump import read_forge_version
    _fv = read_forge_version()
    assert f'\\"client_version\\": \\"{_fv}\\"' in stats_c or f'"client_version": "{_fv}"' in stats_c

    png_h = (ROOT / "port/linux/src/png_decode.h").read_text(encoding="utf-8")
    png_c = (ROOT / "port/linux/src/png_decode.c").read_text(encoding="utf-8")
    assert "png_decode_rgba_flexible" in png_h
    assert "png_decode_rgba_flexible" in png_c
    assert "color_type == 3" in png_c

    upd_c = (ROOT / "port/linux/src/updater.c").read_text(encoding="utf-8")
    assert "Faber_data/themes/" in upd_c

    cfg_c = (ROOT / "port/linux/src/port_config.c").read_text(encoding="utf-8")
    assert "ui_theme" in cfg_c
    assert "ui_theme_hud_force" in cfg_c

    ps_py = (ROOT / "tools/port_settings.py").read_text(encoding="utf-8")
    for label in ("UI THEME:", "FORCE HUD THEME:", "LIVE UI EDIT MODE [F7]", "EXPORT STARTER THEME PACK", "RELOAD ACTIVE THEME [F8]"):
        assert label in ps_py

    hs_c = (ROOT / "source/hs/hs.c").read_text(encoding="utf-8")
    for cmd in ("ui_theme_reload", "ui_theme_export", "ui_edit"):
        assert cmd in hs_c

    hud_h = (ROOT / "port/linux/src/hud_hires.h").read_text(encoding="utf-8")
    hud_c = (ROOT / "port/linux/src/hud_hires.c").read_text(encoding="utf-8")
    assert "MAXIMUM_TEXTURES 512" in hud_c
    assert "hud_hires_reload_theme" in hud_h

    live_h = (ROOT / "port/linux/game/ui_live_editor.h").read_text(encoding="utf-8")
    live_c = (ROOT / "port/linux/game/ui_live_editor.c").read_text(encoding="utf-8")
    for fn in ("ui_live_editor_toggle", "ui_live_editor_active", "ui_live_editor_poll_hotkeys", "ui_live_editor_pointer", "ui_live_editor_draw"):
        assert fn in live_h
        assert fn in live_c
    assert "ui_theme_menu_edits_save_xml" in live_c
    assert "ui_theme_hud_save_xml" in live_c
    assert "ui_theme_overlays_save_xml" in live_c
    assert "platform_ui_editor_poll_keys" in live_c
    assert "ed_hit_corner_handle" in live_c

    sdl_c = (ROOT / "port/linux/src/sdl_platform.c").read_text(encoding="utf-8")
    assert "platform_ui_editor_poll_keys" in sdl_c
    assert "SDL_SCANCODE_F7" in sdl_c

    xin_c = (ROOT / "port/linux/src/xinput_sdl.c").read_text(encoding="utf-8")
    assert "ui_live_editor_active" in xin_c

    mf_c = (ROOT / "port/linux/src/menu_files.c").read_text(encoding="utf-8")
    mt_c = (ROOT / "port/linux/game/menu_tags.c").read_text(encoding="utf-8")
    uiw_c = (ROOT / "source/interface/ui_widget.c").read_text(encoding="utf-8")
    assert "fit_bounds" in mf_c
    assert "ui_widget_fit_bounds_mark" in mt_c
    assert "ui_widget_fit_bounds_mark" in uiw_c
    assert "ui_widget_fit_bounds_enabled" in uiw_c

    wb_py = (ROOT / "tools/windows_build.py").read_text(encoding="utf-8")
    assert "ui_theme_studio" in wb_py
    assert "Launch_UI_Studio.bat" in wb_py


def test_v3220_main_menu_editor_uaf_forge_mp_only_and_theme_ui_map():
    ed_c = (ROOT / "port/linux/game/ui_live_editor.c").read_text(encoding="utf-8")
    assert "static int ed_is_main_menu_context(void)" in ed_c
    assert "_ed_act_link_ui_map" in ed_c
    assert '"LINK MAP"' in ed_c
    assert "ui_theme_link_and_bundle_ui_map(" in ed_c
    assert "if (!ed_is_main_menu_context())" in ed_c

    iface_c = (ROOT / "source/interface/interface.c").read_text(encoding="utf-8")
    assert "ui_live_editor_draw();" not in iface_c

    th_c = (ROOT / "port/linux/src/text_hires.c").read_text(encoding="utf-8")
    assert "text_hires_font_valid(" in th_c
    assert "memset(fonts, 0, sizeof(fonts[0]) * MAXIMUM_TAG_FONTS);" in th_c

    rt_c = (ROOT / "source/rasterizer/rasterizer_text.c").read_text(encoding="utf-8")
    assert "rasterizer_text_invalidate_hires_fonts(" in rt_c

    main_c = (ROOT / "source/main/main.c").read_text(encoding="utf-8")
    assert "rasterizer_text_invalidate_hires_fonts();" in main_c
    assert "if (s_menus_reload_deferred)" in main_c
    defer_blk = main_c.split("if (s_menus_reload_deferred)", 1)[1].split("halo_menus_reload();", 1)[0]
    assert "game_unload();" in defer_blk

    hh_c = (ROOT / "port/linux/src/hud_hires.c").read_text(encoding="utf-8")
    assert "xgpu_gl_texture_deleted((unsigned int)tex);" in hh_c

    mf_c = (ROOT / "port/linux/game/menu_functions.c").read_text(encoding="utf-8")
    assert "extern int g_forge_session_enabled;" in mf_c
    assert "map_kind_shown(list, !g_forge_session_enabled, level_list.kind)" in mf_c
    assert "view.solo = solo || g_forge_session_enabled;" in mf_c

    theme_h = (ROOT / "port/linux/include/halo_ui_theme.h").read_text(encoding="utf-8")
    theme_c = (ROOT / "port/linux/src/ui_theme.c").read_text(encoding="utf-8")
    for fn in ("ui_theme_linked_ui_map", "ui_theme_linked_ui_style", "ui_theme_resolve_ui_map_file", "ui_theme_set_linked_ui_map"):
        assert fn in theme_h
        assert fn in theme_c


def test_studio_files_exist():
    studio = ROOT / "tools/ui_theme_studio"
    for name in ("server.py", "Launch_UI_Studio.bat", "index.html", "style.css", "app.js"):
        assert (studio / name).is_file(), f"Missing studio file: {name}"


def test_companion_studio_http_api():
    mod = _load_studio_server()
    with tempfile.TemporaryDirectory() as tmp:
        data_root = Path(tmp)
        (data_root / "Faber_data/themes").mkdir(parents=True, exist_ok=True)
        (data_root / "config.toml").write_text('[display]\nui_theme = "default"\n', encoding="utf-8")

        service = mod.ThemeStudioService(data_root, ROOT / "port/assets")
        httpd = http.server.ThreadingHTTPServer(("127.0.0.1", 0), mod.make_handler(service))
        port = httpd.server_address[1]
        t = threading.Thread(target=httpd.serve_forever, daemon=True)
        t.start()
        base = f"http://127.0.0.1:{port}"
        try:
            # 1. List themes
            st, body = _http_request(f"{base}/api/themes")
            assert st == 200
            assert body["active"] == "default"
            assert any(x["id"] == "default" for x in body["themes"])

            # 2. Create custom theme
            st, created = _http_request(
                f"{base}/api/themes/create",
                "POST",
                {"id": "neon_hud", "name": "Neon HUD", "author": "Tester", "inherits": "default"},
            )
            assert st == 200
            assert created["id"] == "neon_hud"
            assert (data_root / "Faber_data/themes/neon_hud/theme.toml").is_file()

            # 3. Clone custom theme
            st, cloned = _http_request(
                f"{base}/api/themes/clone",
                "POST",
                {"source_id": "neon_hud", "new_id": "neon_clone", "name": "Neon Clone"},
            )
            assert st == 200
            assert cloned["id"] == "neon_clone"

            # 4. Activate theme & verify config.toml + .reload_trigger
            st, act = _http_request(f"{base}/api/themes/activate", "POST", {"id": "neon_hud"})
            assert st == 200
            assert act["active"] == "neon_hud"
            assert 'ui_theme = "neon_hud"' in (data_root / "config.toml").read_text(encoding="utf-8")
            assert (data_root / "Faber_data/themes/.reload_trigger").is_file()

            # 5. Inspect all parsed CE menus (80+) & bitmap catalog (backdrops/placeholders)
            st, menus = _http_request(f"{base}/api/theme/neon_hud/menus")
            assert st == 200
            assert len(menus["screens"]) >= 80
            assert len(menus["bitmaps"]) >= 100
            assert any(b["name"] == "bitmaps/gradient" and b["category"] == "backdrop" for b in menus["bitmaps"])
            assert any("mp_levels" in mp["tag"] for mp in menus["map_placeholders"])
            mp_sc = next(s for s in menus["screens"] if s["file"].endswith("main_menu.multiplayer_type_select.xml"))
            opt_pic = next(w for w in mp_sc["widgets"] if w["name"].endswith("multiplayer_options_pic"))
            assert opt_pic["preview_png"]

            # 6. Save menu widget + bitmap backdrop overrides XML & verify round-trip
            st, ov_res = _http_request(
                f"{base}/api/theme/neon_hud/menus/overrides",
                "PUT",
                {
                    "overrides": [
                        {
                            "widget": "ui\\shell\\main_menu\\main_menu_list",
                            "x": 64,
                            "y": 140,
                            "width": 250,
                            "height": 220,
                            "color": "#FF00E5FF",
                            "png": "menus/custom/neon_panel.png",
                        }
                    ],
                    "bitmap_overrides": [
                        {
                            "bitmap": "bitmaps/gradient",
                            "frame": 0,
                            "png": "custom/neon_backdrop.png",
                        }
                    ],
                },
            )
            assert st == 200
            ov_xml = data_root / "Faber_data/themes/neon_hud/menus/overrides.xml"
            assert ov_xml.is_file()
            root = ET.fromstring(ov_xml.read_text(encoding="utf-8"))
            ovs = root.findall("override")
            assert ovs[0].attrib["x"] == "64"
            assert any(o.attrib.get("bitmap") == "bitmaps/gradient" and o.attrib.get("png") == "custom/neon_backdrop.png" for o in ovs)
            st, menus2 = _http_request(f"{base}/api/theme/neon_hud/menus")
            assert st == 200
            assert any(b["bitmap"] == "bitmaps/gradient" and b["png"] == "custom/neon_backdrop.png" for b in menus2["bitmap_overrides"])

            # 7. Save HUD layout XML
            st, hud_res = _http_request(
                f"{base}/api/theme/neon_hud/hud",
                "PUT",
                {
                    "elements": [
                        {"id": "shield_panel", "anchor": "top_left", "offset_x": 32, "offset_y": 24, "scale": 1.15, "tint": "#FF22EEFF", "visible": True}
                    ],
                    "textures": [
                        {"tag": "ui\\hud\\bitmaps\\hud_shield_bar", "bitmap": 0, "png": "hud/images/shield_bar.png", "match_stock_only": False}
                    ],
                },
            )
            assert st == 200
            hud_xml = data_root / "Faber_data/themes/neon_hud/hud/hud_layout.xml"
            assert hud_xml.is_file()
            assert ET.fromstring(hud_xml.read_text(encoding="utf-8")).find("element").attrib["offset_x"] == "32"

            # 8. Save Overlays XML
            st, ovl_res = _http_request(
                f"{base}/api/theme/neon_hud/overlays",
                "PUT",
                {"elements": [{"id": "social_tab", "anchor": "top_left", "side": "left", "x": 0, "y": 40, "width": 28, "height": 152, "scale": 1.0, "visible": True}]},
            )
            assert st == 200
            ovl_xml = data_root / "Faber_data/themes/neon_hud/overlays/overlays.xml"
            assert ovl_xml.is_file()
            assert ET.fromstring(ovl_xml.read_text(encoding="utf-8")).find("element").attrib["side"] == "left"

            # 9. Save Forge UI XML
            st, fg_res = _http_request(
                f"{base}/api/theme/neon_hud/forge",
                "PUT",
                {"areas": [{"id": "spawn_menu", "font": "large", "size": 1.0, "x": 30, "y": 50, "width": 210, "height": 260, "visible": True}]},
            )
            assert st == 200
            fg_xml = data_root / "Faber_data/themes/neon_hud/forge/forge_ui.xml"
            assert fg_xml.is_file()
            assert ET.fromstring(fg_xml.read_text(encoding="utf-8")).find("spawn_menu").attrib["x"] == "30"

            # 10. Upload valid PNG & reject invalid bytes
            png_bytes = _make_minimal_png()
            st, up_ok = _http_request(
                f"{base}/api/theme/neon_hud/assets/upload",
                "POST",
                {"category": "menus/custom", "filename": "neon_panel.png", "data_base64": base64.b64encode(png_bytes).decode("ascii")},
            )
            assert st == 200
            assert up_ok["rel_path"] == "menus/custom/neon_panel.png"
            st, got_png = _http_request(f"{base}/api/asset/neon_hud/menus/custom/neon_panel.png")
            assert st == 200
            assert got_png == png_bytes

            st, up_bad = _http_request(
                f"{base}/api/theme/neon_hud/assets/upload",
                "POST",
                {"category": "menus/custom", "filename": "fake.png", "data_base64": base64.b64encode(b"NOT_A_PNG").decode("ascii")},
            )
            assert st == 400

            # 11. Reject path traversal
            st, trav_1 = _http_request(f"{base}/api/asset/neon_hud/../../config.toml")
            assert st == 400
            st, trav_2 = _http_request(f"{base}/api/themes/create", "POST", {"id": "../evil", "name": "Evil"})
            assert st == 400
        finally:
            httpd.shutdown()
            httpd.server_close()


def _make_png_color_type(color_type: int, scanline_bytes: bytes, extra_chunks: list[tuple[bytes, bytes]] | None = None) -> bytes:
    def chunk(tag: bytes, data: bytes) -> bytes:
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)

    ihdr = struct.pack(">IIBBBBB", 1, 1, 8, color_type, 0, 0, 0)
    parts = [b"\x89PNG\r\n\x1a\n", chunk(b"IHDR", ihdr)]
    for tag, data in (extra_chunks or []):
        parts.append(chunk(tag, data))
    parts.append(chunk(b"IDAT", zlib.compress(b"\x00" + scanline_bytes)))
    parts.append(chunk(b"IEND", b""))
    return b"".join(parts)


def test_png_decode_rgba_flexible_c_runtime(tmp_path):
    cc = shutil.which("clang")
    if not cc:
        pytest.skip("clang required")

    driver = r'''
#include "png_decode.h"
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv) {
    FILE *f;
    long len;
    unsigned char *buf, *rgba;
    unsigned long w = 0, h = 0;
    if (argc != 2) return 2;
    f = fopen(argv[1], "rb");
    if (!f || fseek(f, 0, SEEK_END) || (len = ftell(f)) <= 0 || fseek(f, 0, SEEK_SET)) return 3;
    buf = (unsigned char *)malloc((size_t)len);
    if (!buf || fread(buf, 1, (size_t)len, f) != (size_t)len) return 4;
    fclose(f);
    rgba = png_decode_rgba_flexible(buf, (unsigned long)len, 0, 4096, 0, &w, &h);
    free(buf);
    if (!rgba) return 5;
    printf("%lu %lu %02x%02x%02x%02x\n", w, h, rgba[0], rgba[1], rgba[2], rgba[3]);
    free(rgba);
    return 0;
}
'''
    (tmp_path / "driver.c").write_text(driver, encoding="utf-8")
    src = ROOT / "port/linux/src"
    zlib_dir = ROOT / "port/third_party/zlib"
    exe = tmp_path / ("png_flex.exe" if sys.platform == "win32" else "png_flex")
    flags = ["--target=i686-pc-windows-msvc", "-fuse-ld=lld", "-D_CRT_SECURE_NO_WARNINGS"] if sys.platform == "win32" else ["-D_GNU_SOURCE"]
    sources = [tmp_path / "driver.c", src / "png_decode.c", *sorted(zlib_dir.glob("*.c"))]
    res = subprocess.run(
        [cc, *flags, "-std=gnu11", "-DZ_PREFIX", "-I", str(src), "-I", str(zlib_dir), *map(str, sources), "-o", str(exe)],
        capture_output=True,
        text=True,
    )
    assert res.returncode == 0, res.stderr

    cases = [
        ("gray", _make_png_color_type(0, b"\x40"), "1 1 404040ff"),
        ("rgb", _make_png_color_type(2, b"\x11\x22\x33"), "1 1 112233ff"),
        ("indexed", _make_png_color_type(3, b"\x01", [(b"PLTE", b"\x00\x00\x00\xaa\xbb\xcc"), (b"tRNS", b"\xff\x80")]), "1 1 aabbcc80"),
        ("gray_alpha", _make_png_color_type(4, b"\x7f\x99"), "1 1 7f7f7f99"),
        ("rgba", _make_png_color_type(6, b"\xde\xad\xbe\xef"), "1 1 deadbeef"),
    ]
    for name, data, expected in cases:
        p = tmp_path / f"{name}.png"
        p.write_bytes(data)
        out = subprocess.run([str(exe), str(p)], capture_output=True, text=True)
        assert out.returncode == 0, f"{name} failed: rc={out.returncode} stderr={out.stderr}"
        assert out.stdout.strip() == expected, f"{name}: got {out.stdout.strip()!r}, expected {expected!r}"


def test_v2240_png_host_open_and_movable_menu_overlays():
    live_c = (ROOT / "port/linux/game/ui_live_editor.c").read_text(encoding="utf-8")
    assert "platform_fopen_host(" in live_c
    assert "hud_hires_decode_png_rgba(" in live_c
    assert "menu_nameplate" in live_c
    assert "faber_logo" in live_c

    mf_c = (ROOT / "port/linux/game/menu_functions.c").read_text(encoding="utf-8")
    assert 'ui_theme_overlay_get("menu_nameplate")' in mf_c
    assert 'ui_theme_overlay_get("faber_logo")' in mf_c


def test_v2245_theme_reset_new_and_safe_reload_guards():
    th_h = (ROOT / "port/linux/include/halo_ui_theme.h").read_text(encoding="utf-8")
    th_c = (ROOT / "port/linux/src/ui_theme.c").read_text(encoding="utf-8")
    assert "ui_theme_reset_to_default" in th_h and "ui_theme_reset_to_default" in th_c
    assert "ui_theme_create_new" in th_h and "ui_theme_create_new" in th_c

    live_h = (ROOT / "port/linux/game/ui_live_editor.h").read_text(encoding="utf-8")
    live_c = (ROOT / "port/linux/game/ui_live_editor.c").read_text(encoding="utf-8")
    assert "ui_live_editor_reset_widgets" in live_h and "ui_live_editor_reset_widgets" in live_c
    assert '"NEW THEME"' in live_c
    assert '"DEFAULT UI"' in live_c

    ui_w = (ROOT / "source/interface/ui_widget.c").read_text(encoding="utf-8")
    assert "ui_mouse_clear_targets" in ui_w
    assert "ui_mouse_forget_widget" in ui_w
    scroll_fn = ui_w.split("static boolean ui_mouse_scroll_row(", 1)[1].split("\n}", 1)[0]
    assert "return FALSE;" in scroll_fn

    main_c = (ROOT / "source/main/main.c").read_text(encoding="utf-8")
    assert "s_menus_reload_deferred" in main_c
    reload_blk = main_c.split("if (ui_theme_consume_reload_requested())", 1)[1].split("hud_hires_reload_theme();", 1)[0]
    assert reload_blk.index("main_menu_unload()") < reload_blk.index("halo_menus_reload()")

    hs_c = (ROOT / "source/hs/hs.c").read_text(encoding="utf-8")
    assert '"ui_theme_reset"' in hs_c and '"ui_theme_new"' in hs_c

    ui_xml = (ROOT / "port/assets/menus/ce/main_menu.settings_select.player_setup.player_profile_edit.ui.xml").read_text(encoding="utf-8")
    assert "CREATE NEW THEME" in ui_xml
    assert "RESET UI TO DEFAULT" in ui_xml


def test_v2270_social_settings_native_chat_model_toggle_and_font_unescape():
    cfg_c = (ROOT / "port/linux/src/port_config.c").read_text(encoding="utf-8")
    assert '"social.enabled"' in cfg_c
    assert '"social.main_menu_ui"' in cfg_c

    soc_xml = (ROOT / "port/assets/menus/ce/main_menu.settings_select.player_setup.player_profile_edit.social.xml").read_text(encoding="utf-8")
    for key in (
        "social.enabled",
        "stats.web_sync",
        "social.global_chat",
        "social.main_menu_ui",
        "display.nameplate_enabled",
        "display.nameplate_corner",
        "social.show_presence",
        "social.profanity_filter",
    ):
        assert f'setting="{key}"' in soc_xml

    assert (ROOT / "port/assets/menus/ce/port/main_menu/settings_select/player_setup/player_profile_edit/social/header_social.png").is_file()
    menus_json = (ROOT / "port/assets/menus/menus.json").read_text(encoding="utf-8")
    assert "main_menu.settings_select.player_setup.player_profile_edit.social.xml" in menus_json

    soc_c = (ROOT / "port/linux/game/faber_social.c").read_text(encoding="utf-8")
    assert "(_key_t)" not in soc_c
    assert '"[T] CHAT"' not in soc_c
    assert '"CHAT"' in soc_c
    assert 'faber_social_is_enabled()' in soc_c
    assert 'faber_social_chat_available()' in soc_c
    assert 'network_chat_push_social(' in soc_c

    chat_h = (ROOT / "port/linux/game/network_chat.h").read_text(encoding="utf-8")
    chat_c = (ROOT / "port/linux/game/network_chat.c").read_text(encoding="utf-8")
    assert "network_chat_push_social" in chat_h and "network_chat_push_social" in chat_c
    assert 'L"[G] "' in chat_c and 'L"[C] "' in chat_c and 'L"[F] "' in chat_c
    assert "faber_social_send_from_ingame(" in chat_c

    chief_c = (ROOT / "port/linux/game/menu_chief.c").read_text(encoding="utf-8")
    assert "colors[index] = primary_rgb;" in chief_c
    assert "faber_armor_get_loadout(pid, &lo);" in chief_c

    armor_c = (ROOT / "port/linux/game/faber_armor.c").read_text(encoding="utf-8")
    assert "game_engine_has_teams()" in armor_c
    assert "out_color_scratch[0] = player_profile_get_rgb_color((long)lo.primary_color);" in armor_c
    assert "out_color_scratch[1] = player_profile_get_rgb_color((long)lo.secondary_color);" in armor_c
    assert "out_color_scratch[2] = player_profile_get_rgb_color((long)lo.visor_color);" in armor_c

    mf_c = (ROOT / "port/linux/game/menu_functions.c").read_text(encoding="utf-8")
    assert 'L"Model: Elite Major"' in mf_c and 'L"Model: Spartan"' in mf_c
    assert "profile_toggle_species(" in mf_c
    assert 'L"Nameplate: %s%s >"' in mf_c
    assert 'L"Nameplate Display:' not in mf_c
    assert 'L"Nameplate Corner:' not in mf_c

    txt_c = (ROOT / "port/linux/src/text_hires.c").read_text(encoding="utf-8")
    assert "unescape_json_string(" in txt_c


def test_v2280_categorized_theme_pack_fallback_live_align_undo_and_ui_label(tmp_path):
    # 1. Settings UI -> USER INTERFACE rename + header banner
    ui_xml = (ROOT / "port/assets/menus/ce/main_menu.settings_select.player_setup.player_profile_edit.ui.xml").read_text(encoding="utf-8")
    assert 'text="USER INTERFACE"' in ui_xml
    port_settings_py = (ROOT / "tools/port_settings.py").read_text(encoding="utf-8")
    assert '"USER INTERFACE"' in port_settings_py
    assert (ROOT / "port/assets/menus/ce/port/main_menu/settings_select/player_setup/player_profile_edit/ui/header_ui.png").is_file()

    # 2. Asset sections header + categorized starter pack exporter (zero raw ce/*.xml dumps)
    theme_h = (ROOT / "port/linux/include/halo_ui_theme.h").read_text(encoding="utf-8")
    for sec in (
        "UI_THEME_SECTION_BITMAPS",
        "UI_THEME_SECTION_TITLES",
        "UI_THEME_SECTION_HUD",
        "UI_THEME_SECTION_SOCIAL",
        "UI_THEME_SECTION_FORGE",
        "UI_THEME_SECTION_FONTS",
        "UI_THEME_SECTION_CURSOR",
    ):
        assert sec in theme_h

    theme_c = (ROOT / "port/linux/src/ui_theme.c").read_text(encoding="utf-8")
    assert "ui_theme_populate_full_pack(" in theme_c
    for cat in (
        "01_logos_and_headers",
        "02_buttons_and_panels",
        "03_menu_screens_and_maps",
        "04_medals_skulls_and_icons",
        "05_hud",
        "06_social_drawer",
        "07_forge_ui",
        "08_fonts_and_cursor",
    ):
        assert cat in theme_c
    pack_fn = theme_c.split("static long ui_theme_populate_full_pack(", 1)[1].split("int ui_theme_export_starter(", 1)[0]
    assert 'menus/ce/' not in pack_fn

    # 3. Legacy theme safety & multi-stage fallback
    menu_files_c = (ROOT / "port/linux/src/menu_files.c").read_text(encoding="utf-8")
    assert "halo_menus_load_safe_fallback" in menu_files_c
    assert "is_mergeable_xml" in menu_files_c
    disk_ov_fn = menu_files_c.split("int halo_menus_art_is_disk_override(", 1)[1].split("\n}", 1)[0]
    assert disk_ov_fn.index("file_find(png)") < disk_ov_fn.index("ui_theme_asset_map_lookup")

    menu_tags_c = (ROOT / "port/linux/game/menu_tags.c").read_text(encoding="utf-8")
    assert "halo_menus_load_safe_fallback(" in menu_tags_c
    assert "for (attempt = 0; attempt < 3; attempt++)" in menu_tags_c

    # 4. [F7] Live UI editor ALIGN, SNAP, UNDO, and widget justification persistence
    live_c = (ROOT / "port/linux/game/ui_live_editor.c").read_text(encoding="utf-8")
    for sym in ("ED_MAX_UNDO", "ed_undo_pop", "_ed_act_align", "_ed_act_snap", "PLATFORM_UI_ED_KEY_Z"):
        assert sym in live_c
    ui_w = (ROOT / "source/interface/ui_widget.c").read_text(encoding="utf-8")
    assert "ui_widget_live_get_justification" in ui_w
    assert "ui_widget_live_set_justification" in ui_w
    assert "has_align" in theme_c and (
        'align=\\"%s\\"' in theme_c or 'xml_buf_append_attr_escaped(buf, cap, &off, "align", e->align)' in theme_c
    )

    # 5. Theme Studio server preserves theme.toml asset maps & supports 01_..08_ categories
    spec = importlib.util.spec_from_file_location("ui_theme_studio_server", ROOT / "tools/ui_theme_studio/server.py")
    assert spec and spec.loader
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)

    svc = mod.ThemeStudioService(tmp_path, ROOT / "port/assets")
    tdir = svc.themes_root / "custom_kit"
    tdir.mkdir(parents=True, exist_ok=True)
    (tdir / "theme.toml").write_text(
        'name = "Custom Kit"\n'
        'id = "custom_kit"\n'
        'author = "Player"\n'
        'version = "1.0"\n'
        'inherits = "default"\n'
        'description = "Test pack"\n\n'
        '[colors]\naccent = "#FF2896FF"\n\n'
        '[bitmaps]\n"ce/port/halo_logo.png" = "01_logos_and_headers/halo_logo.png"\n\n'
        '[hud]\n"hud/images/shield_bar.png" = "05_hud/shield_bar.png"\n\n'
        '[fonts]\n"ui/large_ui" = "08_fonts_and_cursor/Overpass-Bold.ttf"\n\n'
        '[cursor]\n"cursor.png" = "08_fonts_and_cursor/menu_cursor.png"\n',
        encoding="utf-8",
    )
    svc.save_manifest("custom_kit", {
        "name": "Custom Kit Renamed",
        "author": "Tester",
        "version": "1.1",
        "inherits": "default",
        "description": "Updated",
        "colors": {"accent": "#FFFFAA00"},
    })
    saved_toml = (tdir / "theme.toml").read_text(encoding="utf-8")
    for expected in (
        'name = "Custom Kit Renamed"',
        "[bitmaps]",
        '"ce/port/halo_logo.png" = "01_logos_and_headers/halo_logo.png"',
        "[hud]",
        '"hud/images/shield_bar.png" = "05_hud/shield_bar.png"',
        "[fonts]",
        '"ui/large_ui" = "08_fonts_and_cursor/Overpass-Bold.ttf"',
        "[cursor]",
        '"cursor.png" = "08_fonts_and_cursor/menu_cursor.png"',
    ):
        assert expected in saved_toml

    def _chunk(tag: bytes, payload: bytes) -> bytes:
        return struct.pack(">I", len(payload)) + tag + payload + struct.pack(">I", zlib.crc32(tag + payload) & 0xFFFFFFFF)

    tiny_png = (
        b"\x89PNG\r\n\x1a\n"
        + _chunk(b"IHDR", struct.pack(">IIBBBBB", 1, 1, 8, 6, 0, 0, 0))
        + _chunk(b"IDAT", zlib.compress(b"\x00\xff\xff\xff\xff"))
        + _chunk(b"IEND", b"")
    )
    up = svc.upload_asset("custom_kit", "01_logos_and_headers", "logo_test.png", base64.b64encode(tiny_png).decode("ascii"))
    assert up["rel_path"] == "01_logos_and_headers/logo_test.png"
    assert (tdir / "01_logos_and_headers/logo_test.png").is_file()


def test_v2281_live_png_preview_import_export_unsaved_warning_and_widescreen_edit():
    menus_h = (ROOT / "port/linux/include/halo_menus.h").read_text(encoding="utf-8")
    menu_files_c = (ROOT / "port/linux/src/menu_files.c").read_text(encoding="utf-8")
    for sym in (
        "halo_menus_art_register_bytes",
        "halo_menus_art_unregister",
        "halo_menus_art_copy_png_bytes",
    ):
        assert sym in menus_h and sym in menu_files_c
    assert "menu_frame_ensure_png_dims(" in menu_files_c

    plat_h = (ROOT / "port/linux/src/platform.h").read_text(encoding="utf-8")
    sdl_c = (ROOT / "port/linux/src/sdl_platform.c").read_text(encoding="utf-8")
    assert "platform_save_png_file(" in plat_h
    assert "SDL_ShowSaveFileDialog(" in sdl_c

    ui_w = (ROOT / "source/interface/ui_widget.c").read_text(encoding="utf-8")
    for sym in (
        "ui_widget_live_set_preview_png",
        "ui_widget_live_clear_preview_png",
        "ui_widget_live_clear_all_previews",
        "ui_widget_live_extended_description",
        "ui_widget_live_get_bitmap_texture",
        "bounds.x0 = (short)(-ui_extra);",
    ):
        assert sym in ui_w

    live_c = (ROOT / "port/linux/game/ui_live_editor.c").read_text(encoding="utf-8")
    for marker in (
        '"IMPORT PNG"',
        '"EXPORT PNG"',
        '"UNSAVED UI CHANGES"',
        '"SAVE & EXIT"',
        '"DISCARD"',
        '"CANCEL"',
        "ed_is_dirty(",
        "ed_discard_all(",
        "ui_widget_live_extended_description(",
        "is_root_screen",
    ):
        assert marker in live_c

    mf_c = (ROOT / "port/linux/game/menu_functions.c").read_text(encoding="utf-8")
    assert "ui_live_editor_faber_logo_preview" in mf_c


def test_v2282_hidden_menu_widgets_persist_and_unhide_cleanly():
    menus_h = (ROOT / "port/linux/include/halo_menus.h").read_text(encoding="utf-8")
    assert "int hidden;" in menus_h

    menu_files_c = (ROOT / "port/linux/src/menu_files.c").read_text(encoding="utf-8")
    assert "w->hidden = 1;" in menu_files_c
    assert "w->left = -2000" not in menu_files_c

    menu_tags_c = (ROOT / "port/linux/game/menu_tags.c").read_text(encoding="utf-8")
    assert "ui_widget_theme_hidden_mark(" in menu_tags_c

    ui_w = (ROOT / "source/interface/ui_widget.c").read_text(encoding="utf-8")
    assert "ui_widget_theme_hidden_mark(" in ui_w
    assert "ui_widget_theme_hidden_enabled(" in ui_w
    assert "ui_widget_theme_hidden_set(" in ui_w

    live_c = (ROOT / "port/linux/game/ui_live_editor.c").read_text(encoding="utf-8")
    assert '"[HIDDEN]"' in live_c
    assert '"SHOW ITEM"' in live_c
    assert '"HIDE ITEM"' in live_c


def test_v2283_edit_profile_ok_commits_and_exits():
    mf_c = (ROOT / "port/linux/game/menu_functions.c").read_text(encoding="utf-8")
    choose_blk = mf_c.split("static boolean profile_choose(", 1)[1]
    edit_blk = choose_blk.split("if (profile_list.step == PROFILE_STEP_EDIT_MENU)", 1)[1].split(
        "if (profile_list.step == PROFILE_STEP_EMBLEM)", 1)[0]
    assert "short row = list ? focused_row(list) : NONE;" in edit_blk
    assert "row = profile_list.edit_row;" not in edit_blk
    ok_blk = edit_blk.split("if (row == NONE)", 1)[1].split("if (row == 0)", 1)[0]
    for expected in (
        "player_profile_save_synchronous(pid, chosen)",
        "player_ui_set_active_player_profile(0, pid, chosen)",
        "firefight_stats_set_emblem(pid, &profile_list.emblem)",
        "faber_armor_set_loadout(pid, &ar)",
        "profile_list_read(TRUE)",
        "profile_list.step = PROFILE_STEP_SELECT;",
    ):
        assert expected in ok_blk


def test_v314_edit_profile_header_dock_hit_test_and_chief_camera():
    chief_c = (ROOT / "port/linux/game/menu_chief.c").read_text(encoding="utf-8")
    assert "look_y = kit->centre.y;" in chief_c
    assert "controlled ? 0.0f : kit->centre.y" not in chief_c

    mf_c = (ROOT / "port/linux/game/menu_functions.c").read_text(encoding="utf-8")
    assert 'ui_theme_overlay_get("profile_edit_header")' in mf_c
    assert 'hud_theme_record_rect("profile_edit_header"' in mf_c
    assert "ui_live_editor_profile_header_preview" in mf_c

    live_c = (ROOT / "port/linux/game/ui_live_editor.c").read_text(encoding="utf-8")
    for tok in (
        '"profile_edit_header"',
        "ui_live_editor_profile_header_preview",
        "_ed_act_toggle_dock",
        "s_toolbar_bottom",
        '"BAR v"',
        '"BAR ^"',
        "e->visible && !u_hidden && !e->is_root_screen",
        "(u_hidden || !e->visible) && !e->is_root_screen",
    ):
        assert tok in live_c, f"Missing v3.1.4 token {tok} in ui_live_editor.c"


def test_v330_menu_faber_logo_init_and_offline_nameplate_cache():
    mf_c = (ROOT / "port/linux/game/menu_functions.c").read_text(encoding="utf-8")
    assert "long faber_tag = NONE;" in mf_c
    assert "struct bitmap_data *faber_bmp = NULL;" in mf_c
    assert "if (on_root_main_menu && faber_bmp)" in mf_c

    hud_c = (ROOT / "port/linux/game/firefight_hud.c").read_text(encoding="utf-8")
    np_blk = hud_c.split("static boolean ff_resolve_cosmetic_nameplate_png(", 1)[1].split(
        "\n}\n", 1)[0]
    assert "if (!fl_loader_is_hub_managed() && fl_loader_is_ready())" in np_blk
    assert "fl_loader_is_signed_in()" not in np_blk


def test_v330_per_frame_sequence_bitmap_and_editor_snapping_fixes():
    menus_h = (ROOT / "port/linux/include/halo_menus.h").read_text(encoding="utf-8")
    menu_files_c = (ROOT / "port/linux/src/menu_files.c").read_text(encoding="utf-8")
    menu_tags_c = (ROOT / "port/linux/game/menu_tags.c").read_text(encoding="utf-8")
    ui_widget_c = (ROOT / "source/interface/ui_widget.c").read_text(encoding="utf-8")
    ui_theme_c = (ROOT / "port/linux/src/ui_theme.c").read_text(encoding="utf-8")
    live_c = (ROOT / "port/linux/game/ui_live_editor.c").read_text(encoding="utf-8")

    assert "int fit_bounds;" in menus_h
    assert "fr->fit_bounds = 1;" in menu_files_c
    assert "ui_widget_fit_bounds_bitmap_mark" in menu_tags_c
    for tok in (
        "ui_widget_fit_bounds_bitmap_mark",
        "ui_widget_live_set_preview_png_frame",
        "ui_widget_live_bitmap_info",
        "ui_widget_live_parent_offset",
    ):
        assert tok in ui_widget_c, f"Missing v3.3.0 symbol {tok} in ui_widget.c"
    assert "ui_theme_menu_bitmap_edit_get_mut" in ui_theme_c
    for tok in (
        "ed_normalize_widget_name(raw_bmp, e->bmp_name",
        "_ed_undo_menu_bitmap_frame",
        "_ed_act_mc_toggle",
        "ed_mc_panel_rect",
        "e->x_off - e->parent_x_off",
    ):
        assert tok in live_c, f"Missing v3.3.0 token {tok} in ui_live_editor.c"


def _write_synthetic_ui_map(path: Path, version: int = 609, scenario_type: int = 2, name: str = "ui") -> bytes:
    buf = bytearray(0x880)
    buf[0:4] = b"daeh"
    struct.pack_into("<i", buf, 0x04, version)
    struct.pack_into("<I", buf, 0x08, len(buf))
    struct.pack_into("<I", buf, 0x10, 0x800)
    struct.pack_into("<I", buf, 0x14, 0x80)
    nb = name.encode("latin-1")[:31]
    buf[0x20 : 0x20 + len(nb)] = nb
    struct.pack_into("<h", buf, 0x60, scenario_type)
    buf[0x7FC:0x800] = b"toof"
    path.parent.mkdir(parents=True, exist_ok=True)
    data = bytes(buf)
    path.write_bytes(data)
    return data


def test_v3230_theme_linked_ui_map_bundling_and_zip_roundtrip():
    import zipfile
    import io

    # Static C invariants
    ui_theme_h = (ROOT / "port/linux/include/halo_ui_theme.h").read_text(encoding="utf-8")
    ui_theme_c = (ROOT / "port/linux/src/ui_theme.c").read_text(encoding="utf-8")
    ui_maps_h = (ROOT / "port/linux/game/ui_maps.h").read_text(encoding="utf-8")
    ui_maps_c = (ROOT / "port/linux/game/ui_maps.c").read_text(encoding="utf-8")
    ed_c = (ROOT / "port/linux/game/ui_live_editor.c").read_text(encoding="utf-8")
    assert "ui_theme_link_and_bundle_ui_map" in ui_theme_h
    assert "ui_theme_link_and_bundle_ui_map" in ui_theme_c
    assert 'UI_THEME_STRCASECMP(leaf, "ui.map") != 0' in ui_theme_c
    assert 'UI_THEME_STRNCASECMP(clean, "custom_maps/", 12)' in ui_theme_c
    assert "ui_maps_resolve_disk_path" in ui_maps_h
    assert "ui_maps_resolve_disk_path" in ui_maps_c
    assert "ui_maps_resolve_disk_path(" in ed_c
    assert "ui_theme_link_and_bundle_ui_map(" in ed_c

    # Studio API round-trip: list, bundle, manifest preserve, auto-bundle export (skip stock ui.map), import
    mod = _load_studio_server()
    with tempfile.TemporaryDirectory() as tmp:
        data_root = Path(tmp)
        (data_root / "Faber_data/themes").mkdir(parents=True, exist_ok=True)
        _write_synthetic_ui_map(data_root / "maps/ui.map", version=5, scenario_type=2, name="ui")
        custom_bytes = _write_synthetic_ui_map(data_root / "custom_maps/halo3_ui.map", version=609, scenario_type=2, name="ui")
        _write_synthetic_ui_map(data_root / "custom_maps/bloodgulch.map", version=609, scenario_type=1, name="bloodgulch")

        service = mod.ThemeStudioService(data_root, ROOT / "port/assets")
        httpd = http.server.ThreadingHTTPServer(("127.0.0.1", 0), mod.make_handler(service))
        port = httpd.server_address[1]
        t = threading.Thread(target=httpd.serve_forever, daemon=True)
        t.start()
        base = f"http://127.0.0.1:{port}"
        try:
            st, _ = _http_request(f"{base}/api/themes/create", "POST", {"id": "h3_pack", "name": "H3 Pack"})
            assert st == 200

            # 1. GET /api/ui-maps lists custom UI map only (excludes stock ui.map and MP bloodgulch)
            st, maps_resp = _http_request(f"{base}/api/ui-maps?theme=h3_pack")
            assert st == 200
            ids = [m["id"] for m in maps_resp["maps"]]
            assert "custom_maps/halo3_ui" in ids
            assert not any(m["filename"].lower() == "ui.map" for m in maps_resp["maps"])
            assert not any(m["filename"].lower() == "bloodgulch.map" for m in maps_resp["maps"])

            # 2. Saving manifest preserves ui_map/ui_style even when omitted from payload
            st, b_res = _http_request(
                f"{base}/api/theme/h3_pack/bundle-ui-map",
                "POST",
                {"ui_map": "custom_maps/halo3_ui", "ui_style": "map"},
            )
            assert st == 200
            assert b_res["bundled"] is True
            assert b_res["ui_map"] == "maps/halo3_ui.map"
            assert b_res["ui_style"] == "map"
            assert (data_root / "Faber_data/themes/h3_pack/maps/halo3_ui.map").read_bytes() == custom_bytes

            st, m_saved = _http_request(f"{base}/api/theme/h3_pack/manifest", "PUT", {"name": "H3 Pack v2"})
            assert st == 200
            assert m_saved["ui_map"] == "maps/halo3_ui.map"
            assert m_saved["ui_style"] == "map"

            # 3. Export ZIP includes bundled custom UI map
            st, zraw = _http_request(f"{base}/api/theme/h3_pack/export-zip")
            assert st == 200
            with zipfile.ZipFile(io.BytesIO(zraw), "r") as zf:
                assert "maps/halo3_ui.map" in zf.namelist()
                assert zf.read("maps/halo3_ui.map") == custom_bytes

            # 4. Auto-bundle on Export ZIP even if theme points to custom_maps/<stem> without prior copy
            st, _ = _http_request(f"{base}/api/themes/create", "POST", {"id": "auto_pack", "name": "Auto Pack"})
            assert st == 200
            st, _ = _http_request(
                f"{base}/api/theme/auto_pack/manifest",
                "PUT",
                {"name": "Auto Pack", "ui_map": "custom_maps/halo3_ui", "ui_style": "map"},
            )
            assert st == 200
            st, zauto = _http_request(f"{base}/api/theme/auto_pack/export-zip")
            assert st == 200
            with zipfile.ZipFile(io.BytesIO(zauto), "r") as zf:
                assert "maps/halo3_ui.map" in zf.namelist()
                toml_in_zip = zf.read("theme.toml").decode("utf-8")
                assert 'ui_map = "maps/halo3_ui.map"' in toml_in_zip

            # 5. Stock ui.map is NEVER bundled
            st, stock_res = _http_request(
                f"{base}/api/theme/auto_pack/bundle-ui-map",
                "POST",
                {"ui_map": "maps/ui", "ui_style": ""},
            )
            assert st == 200
            assert stock_res["bundled"] is False
            assert stock_res["ui_map"] == ""
            assert not (data_root / "Faber_data/themes/auto_pack/maps/ui.map").exists()

            # 6. Import ZIP extracts theme + bundled .map and reports bundled_ui_maps
            st, imp = _http_request(
                f"{base}/api/themes/import-zip",
                "POST",
                {"theme_id": "imported_h3", "data_base64": base64.b64encode(zraw).decode("ascii")},
            )
            assert st == 200
            assert "maps/halo3_ui.map" in imp["bundled_ui_maps"]
            assert imp["ui_map"] == "maps/halo3_ui.map"
            assert (data_root / f"Faber_data/themes/{imp['id']}/maps/halo3_ui.map").read_bytes() == custom_bytes
        finally:
            httpd.shutdown()
            httpd.server_close()
