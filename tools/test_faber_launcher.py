"""Regression invariants for FaberCE v3.0.0 standalone direct-boot architecture,
retained OpenSauce (.yelo), Lua 5.4.9, and SPV3 co-op settings integration.

Run:
    python -m pytest -v tools/test_faber_launcher.py
"""

import os
import shutil
import subprocess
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
    assert "return FALSE;" in mode_c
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
    hud_c = _read("port/linux/game/firefight_hud.c")
    stats_c = _read("port/linux/game/firefight_stats.c")

    assert "HALO_EXTERNAL_LAUNCHPAD" in ms_c
    assert "HALO_FABERLIVE_OVERLAY" in ms_c
    assert "menu_switch_line_shown(" in ms_c
    assert "return FALSE;" in ms_c.split("static boolean menu_switch_line_shown(", 1)[1].split("}", 1)[0]
    assert "SDL_SCANCODE_F10" not in soc_c
    assert "fl_loader_open_guide" in guide_c
    assert "PLATFORM_UI_ED_KEY_ALT_F1" in sdl_c

    # F9 toggles the built-in Guide Blade unless BOTH HALO_EXTERNAL_LAUNCHPAD=1
    # AND HALO_FABERLIVE_OVERLAY=1 are set; F6 returns directly to FaberOnline
    # whenever HALO_EXTERNAL_LAUNCHPAD=1.
    assert '!(sdl_env_is_one("HALO_EXTERNAL_LAUNCHPAD") && sdl_env_is_one("HALO_FABERLIVE_OVERLAY"))' in sdl_c
    ret_blk = sdl_c.split("/* F9 returns to external FaberOnline hub", 1)[1].split("break;", 1)[0]
    assert "SDL_SCANCODE_F9" in ret_blk
    assert 'sdl_env_is_one("HALO_EXTERNAL_LAUNCHPAD")' in ret_blk
    assert 'sdl_env_is_one("HALO_FABERLIVE_OVERLAY")' in ret_blk
    assert "SDL_SCANCODE_F6" in ret_blk
    assert "launchpad_request_return();" in ret_blk

    # Cosmetics cache misses in HALO_FABER_COSMETICS_DIR fall back to FaberOnlineLite.dll
    # when standalone built-in overlays are active (HALO_FABERLIVE_OVERLAY unset).
    np_blk = hud_c.split("static boolean ff_resolve_cosmetic_nameplate_png(", 1)[1].split("\n}\n", 1)[0]
    assert "return FALSE;\n\t}" not in np_blk
    assert "fl_loader_get_cosmetic_png(" in np_blk
    atlas_blk = hud_c.split("static void ff_ensure_emblem_atlases_loaded(", 1)[1].split("\n}\n", 1)[0]
    assert "(!s_fg_atlas_rgba || !s_bg_atlas_rgba)" in atlas_blk
    assert "fl_loader_get_emblem_atlases(" in atlas_blk

    # Existing valid HALO_FABER_IDENTITY_FILE is adopted without overwriting.
    id_blk = stats_c.split("static boolean derive_device_linked_identity(", 1)[1].split(
        "p2p_hardware_id(", 1
    )[0]
    assert 'getenv("HALO_FABER_IDENTITY_FILE")' in id_blk


def test_fs_bridge_faberonline_standalone_overlays_probe(tmp_path):
    clang = shutil.which("clang") or (
        r"C:\Program Files\LLVM\bin\clang.exe"
        if Path(r"C:\Program Files\LLVM\bin\clang.exe").is_file()
        else None
    )
    assert clang is not None, "clang compiler not found for 32-bit FS_BRIDGE_FABERONLINE probe"

    dll_src = ROOT / "build/windows/FaberOnlineLite.dll"
    if not dll_src.is_file():
        dll_src = ROOT / "port/faberlite_sdk/bin/x86/FaberOnlineLite.dll"
    assert dll_src.is_file(), "Missing FaberOnlineLite.dll"
    shutil.copy2(dll_src, tmp_path / "FaberOnlineLite.dll")

    id_file = tmp_path / "device_identity.txt"
    id_file.write_text("0123456789ABCDEF:0123456789ABCDEF0123456789ABCDEF\n", encoding="utf-8")

    cos_dir = tmp_path / "cosmetics_cache"
    cos_dir.mkdir(parents=True, exist_ok=True)
    cos_file = tmp_path / "cosmetics.txt"
    cos_file.write_text(
        "EMBLEM:12:4:1:11:0:3:157\n"
        "ARMOR:0:0:2:5:12:7:0:1:0:0:0:0:0:0\n"
        "VISOR_STYLE:7\n"
        "FX_ID:13\n"
        "WSKIN_ID:11\n"
        "ASKIN_ID:14\n"
        "VISOR_ENABLED:1\n"
        "FX_ENABLED:1\n"
        "WSKIN_ENABLED:1\n"
        "ASKIN_ENABLED:1\n",
        encoding="utf-8",
    )

    probe_c = r"""
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "faber_lite_loader.h"

static void on_toast(const char *msg) { (void)msg; }
static void on_cos(void) {}

int main(void) {
    struct fl_host_callbacks cb = { on_toast, on_cos };
    if (fl_loader_init(&cb, "faberce", "3.0.0") != 1) return 10;
    if (fl_loader_is_hub_managed() != 0) return 11;
    if (fl_loader_is_ready() != 1) return 12;

    const char *keys[] = { "visor_style", "armor_fx", "weapon_skin", "armor_skin" };
    const char *expect[] = { "7", "13", "11", "14" };
    for (int i = 0; i < 4; i++) {
        char buf[64] = "";
        if (!fl_loader_get_extra_cosmetic(keys[i], buf, sizeof(buf))) {
            fprintf(stderr, "missing %s\n", keys[i]);
            fl_loader_shutdown();
            return 20 + i;
        }
        if (strcmp(buf, expect[i]) != 0) {
            fprintf(stderr, "mismatch %s=%s expect=%s\n", keys[i], buf, expect[i]);
            fl_loader_shutdown();
            return 30 + i;
        }
    }
    fl_loader_shutdown();
    return 0;
}
"""
    src_probe = tmp_path / "probe_fs_bridge.c"
    exe_probe = tmp_path / "probe_fs_bridge.exe"
    src_probe.write_text(probe_c, encoding="utf-8")

    sdk_dir = ROOT / "port/faberlite_sdk"
    comp = subprocess.run(
        [
            clang,
            "--target=i686-pc-windows-msvc",
            "-O1",
            f"-I{sdk_dir}",
            str(src_probe),
            str(sdk_dir / "faber_lite_loader.c"),
            "-o",
            str(exe_probe),
        ],
        capture_output=True,
        text=True,
    )
    assert comp.returncode == 0, f"clang probe failed:\n{comp.stdout}\n{comp.stderr}"

    env = os.environ.copy()
    env["LOCALAPPDATA"] = str(tmp_path)
    env["HALO_EXTERNAL_LAUNCHPAD"] = "1"
    env["HALO_FABER_IDENTITY_FILE"] = str(id_file)
    env["HALO_FABER_COSMETICS_FILE"] = str(cos_file)
    env["HALO_FABER_COSMETICS_DIR"] = str(cos_dir)
    env["HALO_UPDATE_AUTO"] = "false"
    env["HALO_DISABLE_SELF_UPDATE"] = "1"
    env.pop("HALO_FABERLIVE_OVERLAY", None)
    env.pop("HALO_NAMEPLATE_ENABLED", None)

    run = subprocess.run([str(exe_probe)], cwd=str(tmp_path), env=env, capture_output=True, text=True)
    assert run.returncode == 0, f"probe failed rc={run.returncode}:\n{run.stdout}\n{run.stderr}"


def test_launcher_modules_and_version_isolation_present():
    eng_h = _read("port/forge/include/forge_engine.h")
    net_h = _read("port/linux/game/network_distributed.h")

    from faberce_bump import read_forge_version
    ver = read_forge_version()
    assert f'#define FORGE_VERSION_STRING "{ver}"' in eng_h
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
