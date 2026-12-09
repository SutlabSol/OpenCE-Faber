"""Regression invariants for FaberCE v2.26.1 integrated 3-card Launchpad,
OpenSauce (.yelo), Lua 5.4.9, and SPV3 co-op/settings integration.

Run:
    python -m pytest -v tools/test_faber_launcher.py
"""

from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def _read(rel: str) -> str:
    return (ROOT / rel).read_text(encoding="utf-8")


def test_launchpad_card_order_and_faberce_branding():
    art_c = _read("port/linux/src/launchpad_art.c")
    pre_c = _read("port/linux/src/launchpad_pre.c")

    assert "LP_CARD_XBOX = 0" in art_c
    assert "LP_CARD_OPENCE = 1" in art_c
    assert "LP_CARD_SPV3 = 2" in art_c
    assert '"ORIGINAL XBOX"' in art_c
    assert '(card == LP_CARD_OPENCE ? "FABERCE" : "HALO SPV3")' in art_c
    assert 'lp_build_chrome_wordmark(font_disp, "FABERCE"' in art_c
    assert 'const char *title = "FABERCE";' in art_c
    assert '(card == LP_CARD_OPENCE ? "OPEN COMMUNITY EDITION" :' not in art_c
    assert '"OPEN COMMUNITY EDITION"' not in art_c
    assert "FABERCE CONTENT SETUP & IMPORTER" in pre_c


def test_return_to_launchpad_f6_and_f9_guide_isolation():
    art_c = _read("port/linux/src/launchpad_art.c")
    sdl_c = _read("port/linux/src/sdl_platform.c")
    guide_c = _read("port/linux/game/faber_guide.c")
    mode_c = _read("port/linux/game/launchpad_mode.c")

    assert "F6  Return Here Anytime" in art_c
    assert "F9  Return Here" not in art_c
    assert "SDL_SCANCODE_F6" in sdl_c
    assert "launchpad_request_return()" in sdl_c
    assert "faber_guide_close()" in mode_c
    assert "faber_guide_toggle" in guide_c


def test_startup_screen_config_supports_faberce_and_legacy_alias():
    mode_c = _read("port/linux/game/launchpad_mode.c")
    cfg_c = _read("port/linux/src/port_config.c")

    assert '"faberce"' in mode_c
    assert '"opence"' in mode_c
    assert '"xbox"' in mode_c
    assert '"spv3"' in mode_c
    assert "lp_at_screen = TRUE" in mode_c
    assert "display.startup_screen" in cfg_c
    assert '\\"launchpad\\"' in cfg_c


def test_launcher_modules_and_version_isolation_present():
    eng_h = _read("port/forge/include/forge_engine.h")
    net_h = _read("port/linux/game/network_distributed.h")

    assert '#define FORGE_VERSION_STRING "2.29.0"' in eng_h
    assert "#define FORGE_NETWORK_VERSION 0x4631" in eng_h

    for rel in (
        "port/linux/game/yelo_maps.c",
        "port/linux/game/opensauce_hs.c",
        "port/linux/game/ce_lua.c",
        "port/linux/game/ce_lua_vmem.c",
        "port/third_party/lua54/LICENSE",
        "port/linux/game/spv3_coop.c",
        "port/linux/game/spv3_maps.c",
        "port/linux/include/xgpu_spv3_post.h",
    ):
        assert (ROOT / rel).is_file(), f"Missing integrated launcher file: {rel}"

    assert "_distributed_message_vehicle_riding_map" in net_h
    assert "_distributed_message_skulls_state" in net_h
    assert "_distributed_message_spv3_coop" in net_h
    assert "_distributed_message_spv3_coop_request" in net_h


def test_xbox_launch_does_not_auto_swap_to_faberce():
    ms_c = _read("port/linux/game/menu_switch.c")
    assert "menu_switch.pc_chosen = menu_tags_pc_chosen();" in ms_c
    assert "boolean prev_chosen = menu_switch.pc_chosen;" in ms_c
    assert "if (chosen != prev_chosen && chosen != menu_switch.pc_menus)" in ms_c


def test_spv3_pickup_icon_vertical_centering():
    hud_msg_c = _read("source/interface/hud_messaging.c")
    assert "boolean halved_interface = FALSE;" in hud_msg_c
    assert "halved_interface = TRUE;" in hud_msg_c
    assert "point.y -= (short)(bitmap->height * bitmap_scale * 0.5f + 0.5f);" in hud_msg_c


def test_spv3_cheat_all_weapons_and_dead_camera_guards():
    cheats_c = _read("source/game/cheats.c")
    for tok in (
        "spv3_cheat_weapon_skip",
        "custom_edition_cache_spv3_loaded()",
        '"cheat_all_weapons"',
        '"empty_weapon_"',
        '"a_crash"',
        r'"\\crash"',
        '"_sprint"',
    ):
        assert tok in cheats_c, f"Missing {tok} in source/game/cheats.c"

    dead_c = _read("source/camera/dead_camera.c")
    for tok in ("dead_camera_point_valid", "dead_camera_sanitize_point"):
        assert tok in dead_c, f"Missing {tok} in source/camera/dead_camera.c"

    cfg_c = _read("port/linux/src/port_config.c")
    assert '"debug.show_resolution"' in cfg_c
