"""Tests for map_cards.toml persistence, canonical ID stability, backup restore, and Companion Studio API."""

from __future__ import annotations

import base64
import http.server
import importlib.util
import io
import json
import struct
import threading
import urllib.request
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
_spec = importlib.util.spec_from_file_location("studio_server", ROOT / "tools/ui_theme_studio/server.py")
studio_server = importlib.util.module_from_spec(_spec)
assert _spec and _spec.loader
_spec.loader.exec_module(studio_server)


def _tiny_png_bytes(w: int = 4, h: int = 4) -> bytes:
    import zlib

    def chunk(tag: bytes, data: bytes) -> bytes:
        crc = zlib.crc32(tag + data) & 0xFFFFFFFF
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", crc)

    raw_rows = b"".join(b"\x00" + (b"\x28\x96\xff\xff" * w) for _ in range(h))
    ihdr = struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)
    return (
        b"\x89PNG\r\n\x1a\n"
        + chunk(b"IHDR", ihdr)
        + chunk(b"IDAT", zlib.compress(raw_rows))
        + chunk(b"IEND", b"")
    )


def _req(url: str, method: str = "GET", payload: dict | None = None) -> tuple[int, dict | bytes]:
    data = json.dumps(payload).encode("utf-8") if payload is not None else None
    req = urllib.request.Request(url, data=data, method=method)
    req.add_header("Content-Type", "application/json")
    with urllib.request.urlopen(req, timeout=10) as resp:
        raw = resp.read()
        ctype = resp.headers.get("Content-Type", "")
        if "application/json" in ctype:
            return resp.status, json.loads(raw.decode("utf-8"))
        return resp.status, raw


def test_map_cards_toml_roundtrip_and_canonical_ids() -> None:
    assert studio_server.canonical_map_id("levels\\test\\bloodgulch\\bloodgulch") == "bloodgulch"
    assert studio_server.canonical_map_id("custom_maps\\My Cool Map!.map") == "my_cool_map"
    cards = {
        "a10": {"name": "Custom Autumn", "description": "Line 1\nLine 2", "image": "03_menu_screens_and_maps/map_cards/a10.png"},
        "custom_arena": {"name": "Arena X", "description": "Competitive 4v4.", "image": ""},
    }
    toml_txt = studio_server.format_map_cards_toml(cards)
    assert '[map."a10"]' in toml_txt
    parsed = studio_server.parse_map_cards_toml(toml_txt)
    assert parsed["a10"]["name"] == "Custom Autumn"
    assert parsed["custom_arena"]["name"] == "Arena X"


def test_c_engine_map_card_wiring_and_live_editor_present() -> None:
    ui_theme_h = (ROOT / "port/linux/include/halo_ui_theme.h").read_text(encoding="utf-8")
    ui_theme_c = (ROOT / "port/linux/src/ui_theme.c").read_text(encoding="utf-8")
    menu_c = (ROOT / "port/linux/game/menu_functions.c").read_text(encoding="utf-8")
    ed_c = (ROOT / "port/linux/game/ui_live_editor.c").read_text(encoding="utf-8")
    ui_w = (ROOT / "source/interface/ui_widget.c").read_text(encoding="utf-8")

    assert "ui_theme_map_cards_save_toml" in ui_theme_h
    assert "ui_theme_restore_last_backup" in ui_theme_h
    assert "THEMING_GUIDE.md" in ui_theme_c
    assert "solo_level_select\\\\map_data" in menu_c
    assert "menu_functions_get_selected_map_card_context" in menu_c
    assert "menu_functions_invalidate_map_card_cache" in menu_c
    assert "menu_functions_map_card_widget_text" in ui_w
    assert "MAP CARD [" in ed_c
    assert "_ed_act_hidden_next" in ed_c
    assert "_ed_act_revert_backup" in ed_c


def test_companion_studio_map_cards_backup_and_zip_endpoints(tmp_path: Path) -> None:
    (tmp_path / "custom_maps").mkdir()
    (tmp_path / "custom_maps/z_alpha.map").write_bytes(b"")
    (tmp_path / "custom_maps/a_omega.map").write_bytes(b"")

    svc = studio_server.ThemeStudioService(tmp_path, ROOT / "port/assets")
    httpd = http.server.ThreadingHTTPServer(("127.0.0.1", 0), studio_server.make_handler(svc))
    port = httpd.server_address[1]
    t = threading.Thread(target=httpd.serve_forever, daemon=True)
    t.start()
    base = f"http://127.0.0.1:{port}"
    try:
        st, created = _req(f"{base}/api/themes/create", "POST", {"id": "studio_test", "name": "Studio Test"})
        assert st == 200 and created["id"] == "studio_test"
        assert (tmp_path / "Faber_data/themes/studio_test/THEMING_GUIDE.md").is_file()

        # Put custom map card override on a10 and z_alpha
        _req(f"{base}/api/theme/studio_test/map-cards/a10", "PUT", {
            "name": "Dawn of Halo", "description": "Remade intro mission.", "image": ""
        })
        png_b64 = base64.b64encode(_tiny_png_bytes()).decode("ascii")
        _req(f"{base}/api/theme/studio_test/map-cards/z_alpha/image", "POST", {"data_base64": png_b64})

        # Even if custom_maps adds a map earlier alphabetically (reordering list indices), z_alpha stays bound!
        (tmp_path / "custom_maps/00_new_first.map").write_bytes(b"")
        _, mc_data = _req(f"{base}/api/theme/studio_test/map-cards")
        by_id = {c["map_id"]: c for c in mc_data["cards"]}
        assert by_id["a10"]["name"] == "Dawn of Halo"
        assert by_id["z_alpha"]["image"] == "03_menu_screens_and_maps/map_cards/z_alpha.png"
        assert "00_new_first" in by_id

        # Overwrite a10 then restore backup_last_good
        _req(f"{base}/api/theme/studio_test/map-cards/a10", "PUT", {"name": "Broken Title", "description": "Temp"})
        _, mc_mid = _req(f"{base}/api/theme/studio_test/map-cards")
        assert {c["map_id"]: c for c in mc_mid["cards"]}["a10"]["name"] == "Broken Title"
        _req(f"{base}/api/theme/studio_test/restore-backup", "POST", {})
        _, mc_restored = _req(f"{base}/api/theme/studio_test/map-cards")
        assert {c["map_id"]: c for c in mc_restored["cards"]}["a10"]["name"] == "Dawn of Halo"

        # Export ZIP and re-import as a new theme
        st_z, zip_bytes = _req(f"{base}/api/theme/studio_test/export-zip")
        assert st_z == 200 and isinstance(zip_bytes, bytes)
        with zipfile.ZipFile(io.BytesIO(zip_bytes), "r") as zf:
            names = set(zf.namelist())
            assert "map_cards.toml" in names
            assert "03_menu_screens_and_maps/map_cards/z_alpha.png" in names
            assert not any(n.startswith("backup_last_good/") for n in names)

        _, imported = _req(f"{base}/api/themes/import-zip", "POST", {
            "theme_id": "imported_pack",
            "data_base64": base64.b64encode(zip_bytes).decode("ascii"),
        })
        assert imported["id"] == "imported_pack"
        _, imp_cards = _req(f"{base}/api/theme/imported_pack/map-cards")
        assert {c["map_id"]: c for c in imp_cards["cards"]}["a10"]["name"] == "Dawn of Halo"

        # Delete reverts back cleanly
        _req(f"{base}/api/theme/studio_test/map-cards/a10", "DELETE")
        _, mc_del = _req(f"{base}/api/theme/studio_test/map-cards")
        assert {c["map_id"]: c for c in mc_del["cards"]}["a10"]["name"] == ""

        # Reject corrupt ZIP cleanly with HTTP 400 and leave no partial directory
        bad_b64 = base64.b64encode(b"not a real zip archive").decode("ascii")
        try:
            _req(f"{base}/api/themes/import-zip", "POST", {
                "theme_id": "bad_corrupt_pack",
                "data_base64": bad_b64,
            })
            assert False, "Expected HTTP 400 on corrupt ZIP"
        except urllib.error.HTTPError as exc:
            assert exc.code == 400
        assert not (svc.themes_root / "bad_corrupt_pack").exists()

        # Reject path-traversal ZIP cleanly and roll back partial directory
        trav_buf = io.BytesIO()
        with zipfile.ZipFile(trav_buf, "w") as zf:
            zf.writestr("theme.toml", 'name = "ok"\n')
            zf.writestr("../escape.txt", "pwned")
        try:
            _req(f"{base}/api/themes/import-zip", "POST", {
                "theme_id": "bad_trav_pack",
                "data_base64": base64.b64encode(trav_buf.getvalue()).decode("ascii"),
            })
            assert False, "Expected HTTP 400 on path traversal ZIP"
        except urllib.error.HTTPError as exc:
            assert exc.code == 400
        assert not (svc.themes_root / "bad_trav_pack").exists()
        assert not (svc.themes_root / "escape.txt").exists()
    finally:
        httpd.shutdown()
        httpd.server_close()

    # Check ui_theme.c safety & TOML control-char escaping hardening
    ui_theme_c = (ROOT / "port/linux/src/ui_theme.c").read_text(encoding="utf-8")
    assert "xml_buf_appendf(" in ui_theme_c
    assert 'else if (ch == \'\\t\') sb_appendf(sb, "\\\\t");' in ui_theme_c
    assert 'sb_appendf(sb, "\\\\u%04X"' in ui_theme_c
    assert 'theme_snapshot_active_file("map_cards.toml", "map_cards.toml");' in ui_theme_c
    assert "is_relative_to(" in (ROOT / "tools/ui_theme_studio/server.py").read_text(encoding="utf-8")


def test_v330_studio_extended_desc_all_widgets_and_relative_overlays(tmp_path: Path) -> None:
    svc = studio_server.ThemeStudioService(tmp_path, ROOT / "port/assets")
    default_menus = svc.get_menus("default")
    all_widgets = default_menus["all_widgets"]
    assert "main_menu/solo_level_select/solo_level_extended_desc" in all_widgets
    assert "main_menu/solo_level_select/replay_level_right_pic" in all_widgets
    sel_list = all_widgets["main_menu/solo_level_select/solo_level_select_list"]
    assert sel_list["description"] == "main_menu/solo_level_select/solo_level_extended_desc"

    base_pic = dict(all_widgets["main_menu/solo_level_select/replay_level_right_pic"])
    svc.create_theme("studio_v330", "Studio v330")
    svc.save_menu_overrides("studio_v330", [
        {
            "widget": "main_menu/solo_level_select/replay_level_right_pic",
            "x": 24,
            "y": 16,
            "width": 180,
            "height": 140,
        }
    ])
    custom_menus = svc.get_menus("studio_v330")
    after_pic = custom_menus["all_widgets"]["main_menu/solo_level_select/replay_level_right_pic"]
    assert (after_pic["left"], after_pic["top"], after_pic["width"], after_pic["height"]) == (
        base_pic["left"], base_pic["top"], base_pic["width"], base_pic["height"]
    )
    ov_by_w = {o["widget"]: o for o in custom_menus["overrides"] if o.get("widget")}
    assert ov_by_w["main_menu/solo_level_select/replay_level_right_pic"]["x"] == "24"
    assert ov_by_w["main_menu/solo_level_select/replay_level_right_pic"]["width"] == "180"

    overlays = svc.get_overlays("default")["elements"]
    ov_by_id = {e["id"]: e for e in overlays}
    for oid in ("menu_nameplate", "faber_logo", "profile_edit_header"):
        assert oid in ov_by_id
        assert ov_by_id[oid].get("relative_offset") is True
        assert isinstance(ov_by_id[oid].get("default_rect"), list)
        assert len(ov_by_id[oid]["default_rect"]) == 4
