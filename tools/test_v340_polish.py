"""Regression and invariant tests for FaberCE v3.4.0 polish & theme compatibility."""

from __future__ import annotations

import html
import json
import re
import struct
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parent.parent


def _read(rel: str) -> str:
    return (ROOT / rel).read_text(encoding="utf-8")


def _png_size(path: Path) -> tuple[int, int]:
    raw = path.read_bytes()
    assert raw[:8] == b"\x89PNG\r\n\x1a\n", f"Invalid PNG signature: {path}"
    return struct.unpack(">II", raw[16:24])


def test_settings_profile_options_icons_and_frames() -> None:
    base = ROOT / "port/assets/menus/ce/shell/main_menu/settings_select/player_setup/player_profile_edit"
    expected_frames = (1, 3, 4, 5, 6, 8, 9, 10, 11)
    for idx in expected_frames:
        p = base / f"profile_options__{idx}.png"
        assert p.is_file(), f"Missing Settings preview PNG: {p}"
        w, h = _png_size(p)
        assert (w, h) == (1024, 512), f"Unexpected canvas for {p.name}: {(w, h)}"
        with Image.open(p) as im:
            bbox = im.convert("RGBA").getbbox()
            assert bbox is not None, f"Empty transparent PNG: {p.name}"
            # Halo crops top-left 558x404 (2x of 279x202)
            assert bbox[2] <= 558 and bbox[3] <= 404, f"{p.name} overflows Halo crop bbox={bbox}"

    bitmaps_xml = _read("port/assets/menus/ce/bitmaps.xml")
    assert 'ce/shell/main_menu/settings_select/player_setup/player_profile_edit/profile_options__11.png' in bitmaps_xml

    manifest = json.loads(_read("port/assets/menus/menus.json"))
    files = set(manifest["files"])
    for idx in (9, 10, 11):
        assert (
            f"ce/shell/main_menu/settings_select/player_setup/player_profile_edit/profile_options__{idx}.png"
            in files
        )

    gdi_c = _read("source/interface/ui_widget_game_data_input_functions.c")
    assert '"gameplay_profile_item") ? 9 :' in gdi_c
    assert '"ui_profile_item") ? 10 :' in gdi_c
    assert '"social_profile_item") ? 11 :' in gdi_c


def test_option_b_skulls_variants_and_ui_wiring() -> None:
    sk_dir = ROOT / "port/assets/menus/ce/port/skulls"
    manifest = json.loads(_read("port/assets/menus/menus.json"))
    files = set(manifest["files"])

    for idx in range(40):
        for prefix, dims in (("icons_on", (96, 96)), ("large", (256, 256)), ("large_on", (256, 256))):
            rel = f"ce/port/skulls/{prefix}__{idx}.png"
            p = ROOT / "port/assets/menus" / rel
            assert p.is_file(), f"Missing skull variant: {p}"
            assert _png_size(p) == dims, f"Unexpected size for {p.name}"
            assert rel in files, f"Missing {rel} from menus.json"

    bitmaps_xml = _read("port/assets/menus/ce/bitmaps.xml")
    ce_menus_py = _read("tools/ce_menus.py")
    skulls_c = _read("port/linux/game/skulls.c")
    menu_fn_c = _read("port/linux/game/menu_functions.c")

    for name in ("skulls/icons_on", "skulls/large", "skulls/large_on"):
        assert f'name="{name}"' in bitmaps_xml
        assert name in ce_menus_py
    assert '"pc\\\\skulls\\\\icons_on"' in skulls_c
    assert '"pc\\\\skulls\\\\large_on"' in menu_fn_c
    assert '"pc\\\\skulls\\\\large"' in menu_fn_c


def test_elite_energy_sword_transparent_geometry_flush() -> None:
    chief_c = _read("port/linux/game/menu_chief.c")
    for tok in (
        "rasterizer_transparent_geometry_begin();",
        "rasterizer_transparent_geometry_draw(TRUE);",
        "rasterizer_transparent_geometry_draw(FALSE);",
        "rasterizer_transparent_geometry_stop();",
    ):
        assert tok in chief_c, f"Missing {tok} in menu_chief.c"


def test_f7_editor_overrides_and_theme_sync_hardening() -> None:
    ui_widget_c = _read("source/interface/ui_widget.c")
    menu_files_c = _read("port/linux/src/menu_files.c")
    ui_theme_h = _read("port/linux/include/halo_ui_theme.h")
    ui_theme_c = _read("port/linux/src/ui_theme.c")
    live_c = _read("port/linux/game/ui_live_editor.c")
    ui_xml = _read("port/assets/menus/ce/main_menu.settings_select.player_setup.player_profile_edit.ui.xml")
    menu_fn_c = _read("port/linux/game/menu_functions.c")

    assert "ui_widget_live_set_theme_hidden" in ui_widget_c
    assert "ui_widget_live_is_theme_hidden" in ui_widget_c
    assert "ui_widget_live_clear_all_theme_hidden" in ui_widget_c
    assert "ui_widget_live_shift_children" in ui_widget_c
    live_apply_body = ui_widget_c.split("void ui_widget_live_apply(", 1)[1].split("void ui_widget_live_set_theme_hidden(", 1)[0]
    assert "ui_widget_theme_hidden_set" not in live_apply_body

    assert "reader->soft_errors = 1;" in menu_files_c
    assert "clamp_override_coord" in menu_files_c
    assert "clamp_override_size" in menu_files_c

    assert "ui_theme_menu_edits_clear_hidden" in ui_theme_h
    assert "ui_theme_sync_repair_active" in ui_theme_h
    assert "xml_buf_append_escaped" in ui_theme_c
    assert "SKULL_LIST.txt" in ui_theme_c
    assert "ui_theme_sync_repair_active" in ui_theme_c

    for tok in ("ed_is_user_hidden", "ed_draw_text_scaled", "_ed_act_unhide_all", "_ed_act_sync_theme"):
        assert tok in live_c, f"Missing {tok} in ui_live_editor.c"

    assert 'run="port ui theme sync"' in ui_xml
    assert "SYNC / REPAIR ACTIVE THEME" in ui_xml
    assert '"port ui theme sync"' in menu_fn_c


def test_hologram_v4_smooth_morph_and_sequential_bsp() -> None:
    holo_h = _read("port/linux/include/loading_hologram.h")
    holo_c = _read("port/linux/game/loading_hologram.c")
    holo_gl = _read("port/linux/src/loading_hologram_gl.c")

    assert "loading_hologram_gl_set_bsp_count" in holo_h
    assert "#define HOLO_FILE_VERSION          4u" in holo_c
    assert "render_start_ms" in holo_c
    assert "phase_start_ms" in holo_c
    assert "active_slices > 1" in holo_c
    assert "loading_hologram_gl_set_bsp_count" in holo_gl
    assert "morphDim" in holo_gl
    assert "wWidth" in holo_gl


def test_v341_hologram_morph_completion_lock() -> None:
    holo_gl = _read("port/linux/src/loading_hologram_gl.c")
    assert "int morph_completed;" in holo_gl
    assert "s_holo.morph_completed = 0;" in holo_gl
    assert "s_holo.morph_completed = 1;" in holo_gl
    assert "else if (s_holo.morph_completed)" in holo_gl


def test_v341_live_editor_undo_child_shift_and_status_ellipsis() -> None:
    live_c = _read("port/linux/game/ui_live_editor.c")
    undo_body = live_c.split("if (u.kind == _ed_undo_menu_widget)", 1)[1].split("snprintf(msg, sizeof(msg), \"UNDID", 1)[0]
    assert "short prev_x = s_widgets[i].x_off;" in undo_body
    assert "ui_widget_live_shift_children(s_widgets[i].inst," in undo_body

    scaled_body = live_c.split("static void ed_draw_text_scaled(", 1)[1].split("static void ed_draw_text(", 1)[0]
    assert "0.54f" in scaled_body
    assert "wide[len - 3] = L'.';" in scaled_body
    assert "+ 24" not in scaled_body


def test_v341_theme_sync_toml_header_and_compaction() -> None:
    ui_theme_c = _read("port/linux/src/ui_theme.c")
    assert "find_toml_section_header" in ui_theme_c
    assert "menu_widget_edit_has_payload" in ui_theme_c
    sync_body = ui_theme_c.split("int ui_theme_sync_repair_active(", 1)[1]
    assert 'find_toml_section_header(tstr, "[bitmaps]")' in sync_body
    assert 'strstr(tstr, "[bitmaps]")' not in sync_body
    assert "ui_theme_menu_edits_reload();" in sync_body
    assert "menu_widget_edit_has_payload(&s_menu_edits[i])" in sync_body


def test_v341_skulls_showcase_scaled_centered_title() -> None:
    menu_fn_c = _read("port/linux/game/menu_functions.c")
    assert "static void menu_draw_unicode_text_scaled_centered(" in menu_fn_c
    assert "menu_draw_unicode_text_scaled_centered(378, 596, 194.5f, large_font, 0.80f, &white_col, hero_name);" in menu_fn_c


def test_all_menu_xml_event_and_input_functions_registered() -> None:
    mt_c = _read("port/linux/game/menu_tags.c")
    ev_c = _read("source/interface/ui_widget_event_handler_functions.c")

    m_port_fn = re.search(r"port_function_names\[\]\s*=\s*\{(.*?)\};", mt_c, re.S)
    assert m_port_fn
    port_fns = set(re.findall(r'"([^"]+)"', m_port_fn.group(1)))
    assert "port ui theme sync" in port_fns

    m_stock_ev = re.search(
        r"event_handler_function_list\s*=\s*\{\s*\{.*?\},\s*\{(.*?)\}\s*\};",
        ev_c,
        re.S,
    )
    assert m_stock_ev
    stock_fns = set(re.findall(r'"([^"]+)"', m_stock_ev.group(1)))

    m_port_gdi = re.search(r"port_game_data_input_names\[\]\s*=\s*\{(.*?)\};", mt_c, re.S)
    m_stock_gdi = re.search(r"game_data_input_names\[\]\s*=\s*\{(.*?)\};", mt_c, re.S)
    assert m_port_gdi and m_stock_gdi
    valid_inputs = set(re.findall(r'"([^"]+)"', m_port_gdi.group(1))) | set(
        re.findall(r'"([^"]+)"', m_stock_gdi.group(1))
    )
    valid_runs = port_fns | stock_fns

    missing_runs: list[str] = []
    missing_inputs: list[str] = []
    for xml_path in sorted((ROOT / "port/assets/menus/ce").rglob("*.xml")):
        text = xml_path.read_text(encoding="utf-8")
        for line_no, line in enumerate(text.splitlines(), 1):
            for raw_run in re.findall(r'\brun="([^"]+)"', line):
                fn = html.unescape(raw_run)
                if not fn.startswith("unwired ") and fn not in valid_runs:
                    missing_runs.append(f"{xml_path.relative_to(ROOT)}:{line_no} -> {fn}")
            for raw_inp in re.findall(r'\binput="([^"]+)"', line):
                fn = html.unescape(raw_inp)
                if not fn.startswith("unwired ") and fn not in valid_inputs:
                    missing_inputs.append(f"{xml_path.relative_to(ROOT)}:{line_no} -> {fn}")

    assert not missing_runs, f"Unregistered menu XML run= handlers: {missing_runs}"
    assert not missing_inputs, f"Unregistered menu XML input= functions: {missing_inputs}"


def test_firefight_coop_bot_crash_and_lag_fixes() -> None:
    units_c = _read("source/units/units.c")
    cam_fn = units_c.split("void unit_get_camera_position(", 1)[1][:700]
    assert "object_try_and_get_and_verify_type(unit_index, _object_mask_unit)" in cam_fn
    assert "*global_origin3d" in cam_fn

    nav_c = _read("source/interface/hud_nav_points.c")
    assert "player_try_and_get(" in nav_c
    assert "object_try_and_get_and_verify_type(u_idx, _object_mask_unit)" in nav_c
    assert "render.camera.position" in nav_c

    nsm_c = _read("source/networking/network_server_manager.c")
    evict_fn = nsm_c.split("network_game_server_evict_one_bot(", 1)[1][:1800]
    assert "object_try_and_get" in evict_fn

    ff_hud_c = _read("port/linux/game/firefight_hud.c")
    assert "ff_find_cached_ce_bitmap_tag" in ff_hud_c
    assert "s_straggler_los_cache" in ff_hud_c

    ff_net_c = _read("port/linux/game/firefight_network.c")
    for tok in ("FIREFIGHT_NET_V2_MAGIC", "ff_quantize_down_ticks", "ff_sync_countdown_ticks"):
        assert tok in ff_net_c

    dist_h = _read("port/linux/game/network_distributed.h")
    act_c = _read("port/linux/game/network_actors.c")
    obj_c = _read("port/linux/game/network_objects.c")
    for txt in (dist_h, act_c, obj_c):
        assert "network_actors_host_drives_biped" in txt
    assert "host_actor_noted_unit" in act_c

    players_c = _read("source/game/players.c")
    attach_fn = players_c.split("network_player_attach_unit(", 1)[1][:700]
    assert "!firefight_active()" in attach_fn

    ff_c = _read("port/linux/game/firefight.c")
    upd_fn = ff_c.split("void firefight_update(", 1)[1][:700]
    assert upd_fn.index("firefight_apply_tick_player_traits()") < upd_fn.index("network_game_distributed_client()")

    bots_c = _read("port/linux/game/bots.c")
    for tok in ("last_sync_search_tick", "quit_out_of_game", "los_checks"):
        assert tok in bots_c


def test_v344_forge_controls_init_and_session_scoping() -> None:
    eng_h = _read("port/forge/include/forge_engine.h")
    state_struct = eng_h.split("struct forge_runtime_state", 1)[1].split("};", 1)[0]
    assert "int controls_loaded;" in state_struct

    mode_c = _read("port/forge/src/forge_3d_mode.c")
    assert "s_controls_loaded" not in mode_c
    assert "g_forge.controls_loaded" in mode_c
    assert "if (!any_bound)" in mode_c

    rt_c = _read("port/forge/src/forge_runtime_tags.c")
    rt_init = rt_c.split("void forge_runtime_init(", 1)[1].split("\n}", 1)[0]
    assert "forge_controls_load();" in rt_init

    hooks_c = _read("port/forge/src/forge_hooks.c")
    sync_fn = hooks_c.split("static void forge_sync_session_from_variant(", 1)[1].split("\n}", 1)[0]
    assert "game_variant_global" in sync_fn
    assert "game_engine_running()" in sync_fn
    assert "g_forge_session_enabled = 0;" in sync_fn
    assert 'strcmp(fn_name, "gamemode select theater") == 0' in hooks_c
    assert 'strcmp(w_name, "gamemode_select_list") == 0' in hooks_c
    assert "if (!forge_dev_commands_allowed())" in hooks_c.split('_stricmp(s, "forge")', 1)[1][:150]


def test_v345_bug_sweep_and_build_number_fixes() -> None:
    import sys

    mode_c = _read("port/forge/src/forge_3d_mode.c")
    assert "short p_idx = local_player_get_player_index" not in mode_c
    assert "long p_idx = local_player_get_player_index(0);" in mode_c
    assert "player_try_and_get(p_idx)" in mode_c

    net_c = _read("port/forge/src/forge_network.c")
    assert "object_get(" not in net_c
    cfg_fn = net_c.split("static void forge_client_configure_linked_object(", 1)[1].split("\n}", 1)[0]
    assert cfg_fn.index("object_try_and_get(obj_idx)") < cfg_fn.index("object_set_automatic_deactivation(")

    sys.path.insert(0, str(ROOT / "tools"))
    import embed_assets  # noqa: E402
    eng_h = _read("port/forge/include/forge_engine.h")
    m = re.search(r'#define\s+FORGE_VERSION_STRING\s+"(\d+)\.(\d+)\.(\d+)"', eng_h)
    assert m is not None
    expected_build = str(int(m.group(1)) * 10000 + int(m.group(2)) * 100 + int(m.group(3)))
    assert embed_assets._default_faber_build_number() == expected_build
    assert any(p.name == "forge_engine.h" for p in embed_assets.hud_configure_inputs())

    comm_c = _read("port/linux/game/community.c")
    assert "news_parse_release_build(" in comm_c

    bots_c = _read("port/linux/game/bots.c")
    assert "extern boolean main_menu_is_active(void);" in bots_c



