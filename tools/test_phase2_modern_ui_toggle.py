"""Phase 2 Modern UI Dual-Layout Toggle, Per-Menu Overrides & Theme Editor tests (v3.21.0)."""
import importlib.util
import re
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def _load_theme_studio_server():
    path = ROOT / "tools" / "ui_theme_studio" / "server.py"
    spec = importlib.util.spec_from_file_location("ui_theme_studio_server", path)
    mod = importlib.util.module_from_spec(spec)
    sys.modules["ui_theme_studio_server"] = mod
    spec.loader.exec_module(mod)
    return mod


def test_global_ui_layout_defaults_to_classic():
    cfg = (ROOT / "port/linux/src/port_config.c").read_text(encoding="utf-8")
    assert '"display.ui_layout", _config_string, "\\"classic\\""' in cfg
    assert '{ "display.ui_layout", { "classic", "modern", NULL }, NULL }' in cfg
    assert '"display.map_selection_layout", _config_string, "\\"original\\""' in cfg
    assert '"display.map_thumbnail_style", _config_string, "\\"default\\""' in cfg


def test_symmetric_layout_routing():
    tags_c = (ROOT / "port/linux/game/menu_tags.c").read_text(encoding="utf-8")
    ui_c = (ROOT / "source/interface/ui_widget.c").read_text(encoding="utf-8")
    for tok in (
        "UI_THEME_LAYOUT_SERVER_BROWSER",
        "UI_THEME_LAYOUT_LOBBY",
        "UI_THEME_LAYOUT_MAP_VOTE",
        "UI_THEME_LAYOUT_VIDEO_SETTINGS",
        "match_classic",
        "match_modern",
        "ui_theme_menu_uses_modern",
    ):
        assert tok in tags_c
    assert "pc_menus_route_layout_tag(tag_index)" in ui_c
    assert "ui_widget_port_reopen_active_screen" in ui_c


def test_menu_layouts_toml_and_theme_studio_roundtrip(tmp_path):
    srv = _load_theme_studio_server()
    store = srv.ThemeStudioService(tmp_path / "data", assets_root=ROOT / "port/assets")
    store.create_theme("dual_test", name="Dual Test", inherits="default")
    saved = store.save_manifest(
        "dual_test",
        {
            "name": "Dual Test",
            "author": "QA",
            "version": "1.0",
            "inherits": "default",
            "colors": {"accent": "#FF2896FF"},
            "menu_layouts": {
                "server_browser": "modern",
                "lobby": "classic",
                "map_vote": "modern",
                "map_selection": "modern",
                "video_settings": "classic",
                "map_selection_layout": "filmstrip",
                "map_thumbnail_style": "original",
            },
        },
    )
    assert saved["menu_layouts"]["server_browser"] == "modern"
    assert saved["menu_layouts"]["map_selection_layout"] == "filmstrip"

    toml_text = (tmp_path / "data" / "Faber_data" / "themes" / "dual_test" / "theme.toml").read_text(encoding="utf-8")
    parsed = srv.parse_simple_toml(toml_text)
    assert parsed["sections"]["menu_layouts"]["map_vote"] == "modern"
    assert parsed["sections"]["menu_layouts"]["map_thumbnail_style"] == "original"

    loaded = store.get_manifest("dual_test")
    assert loaded["menu_layouts"]["lobby"] == "classic"
    assert loaded["menu_layouts"]["map_selection"] == "modern"

    # Invalid values clamp back to inherit
    assert srv.normalize_menu_layouts({"server_browser": "bogus"})["server_browser"] == "inherit"
    assert store.get_manifest("default")["menu_layouts"]["server_browser"] == "inherit"

    theme_c = (ROOT / "port/linux/src/ui_theme.c").read_text(encoding="utf-8")
    assert 'toml_get(res.toptab, "menu_layouts")' in theme_c
    assert "ui_theme_menu_layouts_save_toml" in theme_c


def test_modern_xmls_valid_no_duplicates_and_wired_handlers():
    ce_dir = ROOT / "port/assets/menus/ce"
    expected_xmls = (
        "main_menu.multiplayer_type_select.join_game.port.xml",
        "main_menu.multiplayer_type_select.lobby.modern.xml",
        "main_menu.settings_select.player_setup.player_profile_edit.video_settings.modern.xml",
        "main_menu.settings_select.player_setup.player_profile_edit.video_settings.display.xml",
        "main_menu.settings_select.player_setup.player_profile_edit.video_settings.modern_graphics.xml",
        "main_menu.settings_select.player_setup.player_profile_edit.video_settings.user_interface.xml",
        "main_menu.settings_select.player_setup.player_profile_edit.ui.layouts.xml",
    )
    for rel in expected_xmls:
        assert (ce_dir / rel).is_file(), f"Missing XML: {rel}"

    seen_widgets: dict[str, str] = {}
    port_runs: set[str] = set()
    for p in sorted(ce_dir.glob("*.xml")):
        root = ET.parse(p).getroot()
        for el in root.iter("widget"):
            wname = el.attrib.get("name")
            if wname:
                assert wname not in seen_widgets, f"Duplicate widget {wname} in {p.name} and {seen_widgets[wname]}"
                seen_widgets[wname] = p.name
        for el in root.iter("on"):
            run = el.attrib.get("run", "")
            if run.startswith("port "):
                port_runs.add(run)

    tags_c = (ROOT / "port/linux/game/menu_tags.c").read_text(encoding="utf-8")
    mf_c = (ROOT / "port/linux/game/menu_functions.c").read_text(encoding="utf-8")
    for run in sorted(port_runs):
        assert f'"{run}"' in tags_c, f"Handler missing from menu_tags.c: {run}"

    for new_run in (
        "port browser page",
        "port browser favourite",
        "port lobby page",
        "port lobby setup",
        "port lobby column",
        "port map vote move",
        "port lan direct init",
        "port lan direct submit",
        "port lan direct dispose",
        "port ui layout load",
        "port ui layout save",
    ):
        assert f'"{new_run}"' in mf_c, f"New handler missing from menu_functions.c: {new_run}"


def test_live_editor_layout_strip_and_app_js_wired():
    ed_c = (ROOT / "port/linux/game/ui_live_editor.c").read_text(encoding="utf-8")
    app_js = (ROOT / "tools/ui_theme_studio/app.js").read_text(encoding="utf-8")
    for tok in (
        "ui_live_editor_clear_widget_refs",
        "ed_screen_layout_slot",
        "_ed_act_menu_layout",
        "_ed_act_map_strip",
        "_ed_act_map_thumb",
        "_ed_undo_menu_layout",
        "ui_widget_port_reopen_active_screen",
        "ui_theme_menu_layouts_save_toml",
    ):
        assert tok in ed_c
    for ui_id in ("mlBrowser", "mlLobby", "mlMapVote", "mlMapSel", "mlVideo", "mlStrip", "mlThumb"):
        assert ui_id in app_js


def test_network_and_forge_versions_preserved():
    limits_h = (ROOT / "port/linux/include/halo_port_limits.h").read_text(encoding="utf-8")
    forge_h = (ROOT / "port/forge/include/forge_engine.h").read_text(encoding="utf-8")
    assert re.search(r"#define\s+HALO_PORT_NETWORK_VERSION\s+46\b", limits_h)
    assert re.search(r"#define\s+FORGE_NETWORK_VERSION\s+0x4631\b", forge_h)
    from faberce_bump import read_forge_version
    assert f'#define FORGE_VERSION_STRING "{read_forge_version()}"' in forge_h


def test_live_editor_disabled_on_modern_layout():
    ed_h = (ROOT / "port/linux/game/ui_live_editor.h").read_text(encoding="utf-8")
    ed_c = (ROOT / "port/linux/game/ui_live_editor.c").read_text(encoding="utf-8")
    mf_c = (ROOT / "port/linux/game/menu_functions.c").read_text(encoding="utf-8")

    assert "int ui_live_editor_blocked_by_modern_layout(void);" in ed_h
    assert "int ui_live_editor_blocked_by_modern_layout(void)" in ed_c
    assert "ed_screen_tag_is_modern(" in ed_c
    assert "ui_theme_menu_uses_modern(NONE)" in ed_c

    toggle_fn = ed_c.split("void ui_live_editor_toggle(void)", 1)[1].split("\n}", 1)[0]
    assert "ui_live_editor_blocked_by_modern_layout()" in toggle_fn
    assert "UI EDITOR [F7] REQUIRES CLASSIC UI LAYOUT" in toggle_fn

    hotkeys_fn = ed_c.split("void ui_live_editor_poll_hotkeys(void)", 1)[1].split("if (s_confirm_close)", 1)[0]
    assert "ui_live_editor_blocked_by_modern_layout()" in hotkeys_fn
    assert "MODERN UI LAYOUT IS READ-ONLY" in hotkeys_fn

    # Menu action "port ui edit start" shows feedback instead of entering edit mode
    start_blk = mf_c.split('!strcmp(name, "port ui edit start")', 1)[1].split("return TRUE;", 2)[0]
    assert "ui_live_editor_blocked_by_modern_layout()" in start_blk

    # Existing Modern layout override code stays preserved for future reactivation
    assert "_ed_act_menu_layout" in ed_c
    assert "ed_screen_layout_slot" in ed_c
