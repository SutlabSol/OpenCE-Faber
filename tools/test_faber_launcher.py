"""Regression invariants for FaberCE v3.0.0 standalone direct-boot architecture,
retained OpenSauce (.yelo), Lua 5.4.9, and SPV3 co-op settings integration.

Run:
    python -m pytest -v tools/test_faber_launcher.py
"""

from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def _read(rel: str) -> str:
    return (ROOT / rel).read_text(encoding="utf-8")


def test_direct_boot_without_three_card_launchpad():
    mode_c = _read("port/linux/game/launchpad_mode.c")
    pre_c = _read("port/linux/src/launchpad_pre.c")
    mt_c = _read("port/linux/game/menu_tags.c")
    cfg_c = _read("port/linux/src/port_config.c")

    assert "lp_active = _launchpad_title_opence;" in mode_c
    assert "lp_at_screen = FALSE;" in mode_c
    assert "HALO_EXTERNAL_LAUNCHPAD" in mode_c
    assert '"faberce"' in cfg_c
    assert "display.startup_screen" in cfg_c
    assert "HALO_EXTERNAL_LAUNCHPAD" in pre_c
    assert "spv3_extractor" not in pre_c
    assert "INSTALL SPV3" not in pre_c
    assert not (ROOT / "port/assets/menus/ce/main_menu.launchpad.xml").exists()
    assert not (ROOT / "port/linux/src/spv3_extractor.c").exists()
    assert not (ROOT / "port/linux/src/spv3_extractor.h").exists()
    assert "menu_tags_main_menu_name" in mt_c


def test_external_launchpad_f9_and_f10_screenshot_reservation():
    sdl_c = _read("port/linux/src/sdl_platform.c")
    guide_c = _read("port/linux/game/faber_guide.c")
    ms_c = _read("port/linux/game/menu_switch.c")
    soc_c = _read("port/linux/game/faber_social.c")

    assert "HALO_EXTERNAL_LAUNCHPAD" in ms_c
    assert "F9: FABERONLINE" in ms_c
    assert "SDL_SCANCODE_F10" not in soc_c
    assert "fl_loader_open_guide" in guide_c
    assert "PLATFORM_UI_ED_KEY_ALT_F1" in sdl_c


def test_launcher_modules_and_version_isolation_present():
    eng_h = _read("port/forge/include/forge_engine.h")
    net_h = _read("port/linux/game/network_distributed.h")

    assert '#define FORGE_VERSION_STRING "3.10.0"' in eng_h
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
        assert (ROOT / rel).is_file(), f"Missing retained .yelo/SPV3-coop file: {rel}"

    assert "_distributed_message_vehicle_riding_map" in net_h
    assert "_distributed_message_skulls_state" in net_h
    assert "_distributed_message_spv3_coop" in net_h
    assert "_distributed_message_spv3_coop_request" in net_h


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
