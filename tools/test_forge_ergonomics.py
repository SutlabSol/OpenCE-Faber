"""Forge Ergonomics, Physics, Weld Groups, Undo/Redo, FLG1 v2, and MP Security verification."""

from __future__ import annotations

import os
import re
import shutil
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def _read(rel: str) -> str:
    return (ROOT / rel).read_text(encoding="utf-8")


def _extract_c_block(src: str, start_marker: str, end_marker: str) -> str:
    s_idx = src.find(start_marker)
    assert s_idx != -1, f"Missing start marker: {start_marker}"
    if end_marker:
        e_idx = src.find(end_marker, s_idx)
        assert e_idx != -1, f"Missing end marker: {end_marker}"
        return src[s_idx:e_idx]
    return src[s_idx:]


def _find_clang() -> str | None:
    found = shutil.which("clang")
    if found:
        return found
    candidate = Path(r"C:\Program Files\LLVM\bin\clang.exe")
    return str(candidate) if candidate.is_file() else None


def test_version_and_protocol_isolation():
    eng_h = _read("port/forge/include/forge_engine.h")
    from faberce_bump import read_forge_version
    assert f'#define FORGE_VERSION_STRING "{read_forge_version()}"' in eng_h
    assert "#define FORGE_NETWORK_VERSION 0x4631" in eng_h

    net_c = _read("port/forge/src/forge_network.c")
    assert '"!FP:%s"' in net_c and 'strncmp(text, "!FP:", 4)' in net_c
    assert '"!FOP:%X:%d:%X:%u:%d:%u"' in net_c and 'strncmp(text, "!FOP:", 5)' in net_c
    assert '/* !FF* packets belong to Firefight' in net_c


def test_preservations_intact():
    mode_c = _read("port/forge/src/forge_3d_mode.c")
    tags_c = _read("port/forge/src/forge_runtime_tags.c")
    cb_c = _read("port/forge/src/forge_cache_builder.c")

    # 3D Magnetic Snap Points preserved & bypassed only inside active Nudge
    assert "forge_snap_points_" in mode_c
    assert "g_forge.nudge_mode_active" in mode_c

    # Contextual Nudge V/B strictly gated inside nudge_mode_active
    assert re.search(r"if\s*\(\s*g_forge\.nudge_mode_active\s*\)", mode_c)
    assert "VK_TAB" in mode_c
    assert "nudge_use_camera_axes" in mode_c
    assert "nudge_rot_step_index" in mode_c

    # Held facing defaults to World Locked (0)
    assert re.search(r"g_forge\.held_facing_mode\s*=\s*0\s*;", mode_c)

    # Firefight spawns, config, triggers & AI squads preserved
    assert "'ffsp'" in mode_c and "'ffsp'" in tags_c
    assert "FF_SPAWN|" in cb_c and "FF_CONFIG|" in cb_c and "FF_TRIGGER|" in cb_c
    assert "AI|" in cb_c and "AI|" in tags_c

    # Xbox Pack preserved
    assert "forge_xbox_pack" in tags_c

    # v3.8.1 bug-sweep regressions:
    radial_fn = _extract_c_block(mode_c, "static int forge_radial_hold_is_down(", "static char const *forge_radial_prompt_str(")
    assert "g_forge.nudge_mode_active" in radial_fn
    assert "!cur_rot && !ctrl_down" in mode_c
    assert "_modal_none && !ctrl_down" in mode_c
    assert "!cur_undo && !cur_redo && !cur_weld" in mode_c
    clear_fn = _extract_c_block(mode_c, "void forge_clear_all_stock_objects(", "static real_point3d s_last_valid_spartan_pos")
    assert "forge_undo_clear();" in clear_fn
    assert "int const clear_row = is_host_or_local ? 7 : -1;" in mode_c
    unload_fn = _extract_c_block(tags_c, "void forge_runtime_on_map_unload(", "static void build_hw_part_from_arrays(")
    assert "g_forge.edit_state.clear_stock_objects = 0;" in unload_fn
    assert "g_forge.nudge_mode_active = 0;" in unload_fn
    assert "if (edits->clear_stock_objects)" in cb_c
    fx_c = _read("port/linux/game/firefight_hud.c")
    fx_fn = _extract_c_block(fx_c, "void firefight_hud_draw_armor_fx(", "void firefight_cosmetics_set_fp_hands_draw(")
    assert "cinematic_in_progress()" in fx_fn


def test_engine_hooks_and_fallbacks_present():
    objects_h = _read("source/objects/objects.h")
    collisions_h = _read("source/physics/collisions.h")
    collisions_c = _read("source/physics/collisions.c")
    physics_c = _read("source/physics/physics.c")
    units_c = _read("source/units/units.c")
    game_c = _read("source/game/game.c")
    objects_c = _read("source/objects/objects.c")
    ge_c = _read("source/game/game_engine.c")
    fp_c = _read("source/interface/first_person_weapons.c")
    cam_c = _read("source/camera/following_camera.c")
    veh_c = _read("source/units/vehicles.c")
    fallbacks_c = _read("port/linux/game/forge_fallbacks.c")
    scmd_c = _read("port/linux/game/server_commands.c")

    assert "_object_forge_phased_bit," in objects_h
    assert "_collision_test_forge_phased_objects_bit," in collisions_h
    assert "_collision_test_forge_phased_objects_bit" in collisions_c
    assert "_object_no_collisions_bit" in physics_c
    assert "_item_belongs_to_player_bit" in units_c
    assert '"ar"' in units_c
    assert "forge_prespawn_prepare_map" in game_c and "forge_prespawn_dispose_map" in game_c
    assert "forge_should_skip_scenario_object" in objects_c
    assert "forge_should_skip_netgame_equipment_spawn" in ge_c
    assert "matched_count > 0" in fp_c
    assert "forge_flyable_camera_scale" in cam_c
    assert "forge_flyable_lift" in veh_c and "forge_flyable_sweep" in veh_c
    assert "sv_forge_perm" in scmd_c

    for sym in (
        "forge_prespawn_prepare_map",
        "forge_prespawn_dispose_map",
        "forge_should_skip_scenario_object",
        "forge_should_skip_netgame_equipment_spawn",
        "forge_flyable_camera_scale",
        "forge_flyable_lift",
        "forge_flyable_sweep",
        "forge_server_get_edit_permission",
        "forge_server_set_edit_permission",
    ):
        assert sym in fallbacks_c, f"Missing non-Windows fallback stub for {sym}"


def test_compiled_32bit_forge_logic(tmp_path: Path):
    clang = _find_clang()
    assert clang is not None, "clang compiler not found for 32-bit Forge logic test"

    tags_c = _read("port/forge/src/forge_runtime_tags.c")
    net_c = _read("port/forge/src/forge_network.c")
    mode_c = _read("port/forge/src/forge_3d_mode.c")

    leaf_fn = _extract_c_block(
        tags_c,
        "int forge_validate_map_leaf(",
        "static uint32_t forge_crc32_skip_cr(",
    )
    crc_fns = _extract_c_block(
        tags_c,
        "static uint32_t forge_crc32_skip_cr(",
        "void forge_snap_to_scenario_placement_origin(",
    )
    fly_fn = _extract_c_block(
        tags_c,
        "static float forge_flyable_lift_compute(",
        "#define FORGE_MAX_FLYABLE_DONORS",
    )
    phys_fn = _extract_c_block(
        mode_c,
        "void forge_apply_physics_mode_flags(",
        "static float forge_clamp_grab_distance(",
    )
    net_fns = _extract_c_block(
        net_c,
        "static int forge_net_client_edit_allowed(",
        "static int forge_instance_has_extended_props(",
    )
    rate_types = _extract_c_block(
        net_c,
        "enum forge_net_rate_kind",
        "static struct forge_machine_rate_bucket",
    )

    harness = f"""
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>

#define FALSE 0
#define TRUE 1
#define FLAG(b) (1UL << (b))
#define TEST_FLAG(flags, bit) (((flags) & FLAG(bit)) != 0)
#define SET_FLAG(flags, bit, val) do {{ if (val) (flags) |= FLAG(bit); else (flags) &= ~FLAG(bit); }} while (0)

#define _object_no_collisions_bit 25
#define _object_forge_phased_bit 26
#define _forge_physics_normal 0
#define _forge_physics_fixed 1
#define _forge_physics_phased 2
#define FORGE_PERM_ALL_PLAYERS 0
#define FORGE_PERM_HOST_ONLY 1

{leaf_fn}
{crc_fns}
{fly_fn}
{phys_fn}
{rate_types}
{net_fns}

static uint32_t test_crc32_of(const char *s) {{
    return forge_crc32_skip_cr(s, strlen(s));
}}

int main(void) {{
    /* 1. Map leaf path-safety validator */
    if (!forge_validate_map_leaf("bloodgulch_forge")) return 1;
    if (!forge_validate_map_leaf("my.custom_map-1")) return 2;
    if (forge_validate_map_leaf("")) return 3;
    if (forge_validate_map_leaf("..")) return 4;
    if (forge_validate_map_leaf("a/../b")) return 5;
    if (forge_validate_map_leaf("dir/map")) return 6;
    if (forge_validate_map_leaf("dir\\\\map")) return 7;
    if (forge_validate_map_leaf("C:map")) return 8;
    if (forge_validate_map_leaf("CON")) return 9;
    if (forge_validate_map_leaf("con.map")) return 10;
    if (forge_validate_map_leaf("COM1")) return 11;
    if (forge_validate_map_leaf("lpt9.txt")) return 12;
    if (forge_validate_map_leaf(" leading")) return 13;
    if (forge_validate_map_leaf("trailing.")) return 14;
    char long64[65];
    memset(long64, 'a', 64);
    long64[64] = '\\0';
    if (forge_validate_map_leaf(long64)) return 15;

    /* 2. CRC32 & Checksum CRLF/LF invariance + corruption rejection + v1 compat */
    const char *body = "[ForgeState]\\nOBJECT|1935893870|0|1|1.0000|2.0000|3.0000|0|0|0|-1|foo\\\\bar\\n";
    const char *body_crlf = "[ForgeState]\\r\\nOBJECT|1935893870|0|1|1.0000|2.0000|3.0000|0|0|0|-1|foo\\\\bar\\r\\n";
    uint32_t crc_lf = test_crc32_of(body);
    uint32_t crc_crlf = test_crc32_of(body_crlf);
    if (crc_lf == 0u || crc_lf != crc_crlf) return 20;

    char v2_buf[512];
    snprintf(v2_buf, sizeof(v2_buf), "FormatVersion=2\\r\\nChecksum=%08x\\r\\n%s", (unsigned)crc_lf, body_crlf);
    if (!forge_sidecar_verify_checksum(v2_buf, strlen(v2_buf))) return 21;

    v2_buf[strlen(v2_buf) - 5] ^= 0x01;
    if (forge_sidecar_verify_checksum(v2_buf, strlen(v2_buf))) return 22;

    const char *v1_buf = "[OpenCE Forge Map]\\n[ForgeState]\\nOBJECT|1|0|0|0|0|0|0|0|0|-1|x\\n";
    if (!forge_sidecar_verify_checksum(v1_buf, strlen(v1_buf))) return 23;

    /* 3. Physics mode flags */
    unsigned long fl = 0;
    forge_apply_physics_mode_flags(&fl, _forge_physics_normal, 0);
    if (TEST_FLAG(fl, _object_no_collisions_bit) || TEST_FLAG(fl, _object_forge_phased_bit)) return 30;
    forge_apply_physics_mode_flags(&fl, _forge_physics_fixed, 1);
    if (!TEST_FLAG(fl, _object_no_collisions_bit) || TEST_FLAG(fl, _object_forge_phased_bit)) return 31;
    forge_apply_physics_mode_flags(&fl, _forge_physics_phased, 0);
    if (!TEST_FLAG(fl, _object_no_collisions_bit) || !TEST_FLAG(fl, _object_forge_phased_bit)) return 32;

    /* 4. Flyable donor lift computation */
    if (forge_flyable_lift_compute(0, 1.0f, 0, 0.75f) != 0.75f) return 40;
    if (forge_flyable_lift_compute(1, 0.0f, 0, 0.75f) != 0.75f) return 41;
    if (forge_flyable_lift_compute(1, 1.0f, FLAG(2), 0.75f) != 0.25f) return 42;
    if (forge_flyable_lift_compute(1, 1.0f, FLAG(3), 0.75f) != 1.15f) return 43;
    if (forge_flyable_lift_compute(1, 1.0f, 0, 0.75f) != 0.77f) return 44;

    /* 5. MP Edit permission & token bucket rate limiter */
    if (!forge_net_client_edit_allowed(FORGE_PERM_ALL_PLAYERS, "!FS:123")) return 50;
    if (forge_net_client_edit_allowed(FORGE_PERM_HOST_ONLY, "!FS:123")) return 51;
    if (forge_net_client_edit_allowed(FORGE_PERM_HOST_ONLY, "!FOP:0:0:0:2:0:0")) return 52;
    if (!forge_net_client_edit_allowed(FORGE_PERM_HOST_ONLY, "!FT:0:1:0:0:0:0:0")) return 53;
    if (!forge_net_client_edit_allowed(FORGE_PERM_HOST_ONLY, "!FQ")) return 54;

    if (forge_net_packet_rate_kind("!FOP:0:0:0:1:0:0") != FORGE_RATE_MUTATION) return 55;
    if (forge_net_packet_rate_kind("!FP:pack1") != -1) return 56;

    struct forge_machine_rate_bucket bucket;
    memset(&bucket, 0, sizeof(bucket));
    for (int i = 0; i < 20; i++) {{
        if (!forge_net_rate_limit_allow(&bucket, 1000u, FORGE_RATE_MUTATION)) return 57;
    }}
    if (forge_net_rate_limit_allow(&bucket, 1000u, FORGE_RATE_MUTATION)) return 58;
    if (!forge_net_rate_limit_allow(&bucket, 2000u, FORGE_RATE_MUTATION)) return 59;

    if (!forge_net_rate_limit_allow(&bucket, 1000u, FORGE_RATE_SYNC_REQ)) return 60;
    if (forge_net_rate_limit_allow(&bucket, 2000u, FORGE_RATE_SYNC_REQ)) return 61;
    if (!forge_net_rate_limit_allow(&bucket, 3100u, FORGE_RATE_SYNC_REQ)) return 62;

    return 0;
}}
"""
    src_path = tmp_path / "forge_ergonomics_harness.c"
    exe_path = tmp_path / "forge_ergonomics_harness.exe"
    src_path.write_text(harness, encoding="utf-8")

    comp = subprocess.run(
        [clang, "--target=i686-pc-windows-msvc", "-O1", str(src_path), "-o", str(exe_path)],
        capture_output=True,
        text=True,
    )
    assert comp.returncode == 0, f"clang harness build failed:\n{comp.stdout}\n{comp.stderr}"
    run = subprocess.run([str(exe_path)], capture_output=True, text=True)
    assert run.returncode == 0, f"32-bit Forge logic harness failed with code {run.returncode}"


def test_forge_hires_downscale_font_quantization() -> None:
    rt_src = (ROOT / "source/rasterizer/rasterizer_text.c").read_text(encoding="utf-8")
    th_src = (ROOT / "port/linux/src/text_hires.c").read_text(encoding="utf-8")
    fj_src = (ROOT / "port/assets/fonts/fonts.json").read_text(encoding="utf-8")
    assert "hires_text_quantize_scale(" in rt_src
    assert "MAXIMUM_HIRES_TEXT_FONTS = 32" in rt_src
    assert "oversample < 0.25f" in th_src
    assert "ui\\\\gamespy" in fj_src
    assert "ui\\\\terminal" in fj_src
