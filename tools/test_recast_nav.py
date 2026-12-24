"""Regression and compiled 32-bit C/C++ tests for Phases C, D & E: Recast & Detour NavMesh + Live Forge Rebake + Locomotion + Off-Mesh Links (v3.21.0)."""

from __future__ import annotations

import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
RECAST_DIR = ROOT / "port/third_party/recastnavigation"

EXPECTED_RECAST_SRCS = [
    "Recast/Source/Recast.cpp",
    "Recast/Source/RecastAlloc.cpp",
    "Recast/Source/RecastArea.cpp",
    "Recast/Source/RecastAssert.cpp",
    "Recast/Source/RecastContour.cpp",
    "Recast/Source/RecastFilter.cpp",
    "Recast/Source/RecastLayers.cpp",
    "Recast/Source/RecastMesh.cpp",
    "Recast/Source/RecastMeshDetail.cpp",
    "Recast/Source/RecastRasterization.cpp",
    "Recast/Source/RecastRegion.cpp",
]
EXPECTED_DETOUR_SRCS = [
    "Detour/Source/DetourAlloc.cpp",
    "Detour/Source/DetourAssert.cpp",
    "Detour/Source/DetourCommon.cpp",
    "Detour/Source/DetourNavMesh.cpp",
    "Detour/Source/DetourNavMeshBuilder.cpp",
    "Detour/Source/DetourNavMeshQuery.cpp",
    "Detour/Source/DetourNode.cpp",
]
EXPECTED_HEADERS = [
    "Recast/Include/Recast.h",
    "Recast/Include/RecastAlloc.h",
    "Recast/Include/RecastAssert.h",
    "Detour/Include/DetourAlloc.h",
    "Detour/Include/DetourAssert.h",
    "Detour/Include/DetourCommon.h",
    "Detour/Include/DetourMath.h",
    "Detour/Include/DetourNavMesh.h",
    "Detour/Include/DetourNavMeshBuilder.h",
    "Detour/Include/DetourNavMeshQuery.h",
    "Detour/Include/DetourNode.h",
    "Detour/Include/DetourStatus.h",
]


def _read(rel: str) -> str:
    return (ROOT / rel).read_text(encoding="utf-8")


def _find_clang() -> str | None:
    return shutil.which("clang") or (
        r"C:\Program Files\LLVM\bin\clang.exe"
        if Path(r"C:\Program Files\LLVM\bin\clang.exe").is_file()
        else None
    )


def test_recast_vendoring_and_attribution() -> None:
    assert (RECAST_DIR / "License.txt").is_file()
    assert (RECAST_DIR / "README.md").is_file()
    assert (RECAST_DIR / "compat/new").is_file()
    for rel in EXPECTED_RECAST_SRCS + EXPECTED_DETOUR_SRCS + EXPECTED_HEADERS:
        assert (RECAST_DIR / rel).is_file(), f"Missing vendored file: {rel}"

    readme = (RECAST_DIR / "README.md").read_text(encoding="utf-8")
    assert "v1.6.0" in readme
    assert "6dc1667f580357e8a2154c28b7867bea7e8ad3a7" in readme

    credits_md = _read("CREDITS.MD")
    credits_c = _read("port/linux/game/faber_credits.c")
    assert "recastnavigation" in credits_md
    assert "recastnavigation" in credits_c


def test_recast_build_settings_menus_and_hooks() -> None:
    for build_script in (
        "tools/linux_build.py",
        "tools/windows_build.py",
        "tools/android_build.py",
        "tools/web_build.py",
    ):
        txt = _read(build_script)
        assert "recast_objects" in txt, f"recast_objects missing in {build_script}"

    win_py = _read("tools/windows_build.py")
    ci_py = _read("tools/ci_build.py")
    assert "recastnavigation-LICENSE.txt" in win_py
    assert "recastnavigation-LICENSE.txt" in ci_py

    cfg_c = _read("port/linux/src/port_config.c")
    for key in (
        "ai.recast.enabled",
        "ai.recast.vehicle_mesh",
        "ai.recast.cache",
        "ai.recast.debug_draw",
    ):
        assert f'"{key}"' in cfg_c

    xml = _read("port/assets/menus/ce/main_menu.settings_select.player_setup.player_profile_edit.gameplay.tactical_ai.xml")
    assert "ai.recast.enabled" in xml
    assert "ai.recast.debug_draw" in xml

    mf_c = _read("port/linux/game/menu_functions.c")
    assert "recast_halo_settings_changed();" in mf_c

    forge_c = _read("port/forge/src/forge_3d_mode.c")
    assert '#include "recast_halo.h"' in forge_c
    assert "RECAST NAVMESH OVERLAY" in forge_c
    assert "REBUILD RECAST NAVMESH" in forge_c

    ai_c = _read("source/ai/ai.c")
    scen_c = _read("source/scenario/scenario.c")
    game_c = _read("source/game/game.c")
    rdbg_c = _read("source/render/render_debug.c")
    assert "recast_halo_initialize_for_new_map();" in ai_c
    assert "recast_halo_dispose_from_old_map();" in ai_c
    assert "recast_halo_structure_bsp_loaded();" in scen_c
    assert "recast_halo_game_tick();" in game_c
    assert "recast_halo_render_debug();" in rdbg_c


def test_recast_phase_d_wiring() -> None:
    actor_moving = _read("source/ai/actor_moving.c")
    assert '#include "recast_halo.h"' in actor_moving
    assert "recast_halo_is_ready(recast_mesh)" in actor_moving
    assert "recast_halo_build_path_result(" in actor_moving
    assert "firefight_active() ||" in actor_moving

    m_move = _read("port/linux/game/mendicant/mendicant_move.c")
    assert '#include "../recast_halo.h"' in m_move
    assert "_collision_test_objects_scenery_bit" in m_move
    assert "_collision_test_objects_machines_bit" in m_move
    assert "recast_halo_point_on_mesh(" in m_move
    assert "recast_halo_plan_go_waypoint(" in m_move
    assert "recast_halo_find_synthetic_cover(" in m_move
    assert "maneuver_slot_used" in m_move

    m_veh = _read("port/linux/game/mendicant/mendicant_vehicles.c")
    assert '#include "../recast_halo.h"' in m_veh
    assert "recast_halo_find_vehicle_waypoint(" in m_veh

    r_halo = _read("port/linux/game/recast_halo.c")
    assert "s_debug_paths" in r_halo
    assert "s_debug_cover" in r_halo
    assert "recast_nav_sample_cover_candidates_halo(" in r_halo


def test_recast_phase_e_wiring() -> None:
    cfg_c = _read("port/linux/src/port_config.c")
    for key in (
        "ai.recast.smart_follow",
        "ai.recast.cliff_guard",
        "ai.recast.offmesh_links",
    ):
        assert f'"{key}"' in cfg_c

    forge_c = _read("port/forge/src/forge_3d_mode.c")
    assert "recast_halo_notify_forge_dirty();" in forge_c

    actor_moving = _read("source/ai/actor_moving.c")
    assert "recast_halo_evasion_vector_safe(" in actor_moving
    assert "recast_halo_actor_should_sprint(" in actor_moving
    assert "recast_halo_guard_actor_step(" in actor_moving

    m_move = _read("port/linux/game/mendicant/mendicant_move.c")
    assert "recast_halo_apply_follow_catchup(" in m_move
    assert "recast_halo_mark_actor_following(" in m_move

    m_veh = _read("port/linux/game/mendicant/mendicant_vehicles.c")
    assert "recast_halo_smart_follow_enabled()" in m_veh

    r_halo = _read("port/linux/game/recast_halo.c")
    for sym in (
        "recast_halo_point_has_walkable_floor",
        "recast_halo_clamp_step_safe",
        "s_tracked_objects",
        "s_stuck_state",
        "extract_teleporter_offmesh_links",
    ):
        assert sym in r_halo


def test_recast_nav_tiled_bsp_forge_base_ramp_bridge_compiled(tmp_path: Path) -> None:
    clang = _find_clang()
    if clang is None:
        pytest.skip("clang compiler not found")

    harness = tmp_path / "test_recast_c.c"
    cache_file = tmp_path / "nav_test_cache.bin"
    exe = tmp_path / "test_recast_c.exe"

    harness.write_text(
        r"""
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "recast_nav.h"

static void add_quad_up(
    struct recast_nav_context *ctx,
    float x0, float y0, float z0,
    float x1, float y1, float z1,
    unsigned char area)
{
    /* Constant-Z horizontal quad, or X-ascending ramp from (x0,z0) to (x1,z1), CCW from +Z */
    float a[3], b[3], c[3], d[3];
    a[0] = x0; a[1] = y0; a[2] = z0;
    b[0] = x1; b[1] = y0; b[2] = z1;
    c[0] = x1; c[1] = y1; c[2] = z1;
    d[0] = x0; d[1] = y1; d[2] = z0;
    recast_nav_add_triangle_halo(ctx, a, b, c, area);
    recast_nav_add_triangle_halo(ctx, a, c, d, area);
}

static void add_box(
    struct recast_nav_context *ctx,
    float x0, float y0, float z0,
    float x1, float y1, float z1,
    unsigned char area)
{
    /* 6-sided axis-aligned solid box with outward normals */
    float p000[3] = {x0, y0, z0}, p100[3] = {x1, y0, z0};
    float p110[3] = {x1, y1, z0}, p010[3] = {x0, y1, z0};
    float p001[3] = {x0, y0, z1}, p101[3] = {x1, y0, z1};
    float p111[3] = {x1, y1, z1}, p011[3] = {x0, y1, z1};

    /* Top (+Z) & Bottom (-Z) */
    recast_nav_add_triangle_halo(ctx, p001, p101, p111, area);
    recast_nav_add_triangle_halo(ctx, p001, p111, p011, area);
    recast_nav_add_triangle_halo(ctx, p000, p110, p100, area);
    recast_nav_add_triangle_halo(ctx, p000, p010, p110, area);
    /* Front (+X) & Back (-X) */
    recast_nav_add_triangle_halo(ctx, p100, p110, p111, area);
    recast_nav_add_triangle_halo(ctx, p100, p111, p101, area);
    recast_nav_add_triangle_halo(ctx, p000, p011, p010, area);
    recast_nav_add_triangle_halo(ctx, p000, p001, p011, area);
    /* Left (+Y) & Right (-Y) */
    recast_nav_add_triangle_halo(ctx, p010, p011, p111, area);
    recast_nav_add_triangle_halo(ctx, p010, p111, p110, area);
    recast_nav_add_triangle_halo(ctx, p000, p100, p101, area);
    recast_nav_add_triangle_halo(ctx, p000, p101, p001, area);
}

struct edge_tally {
    int total;
    int static_edges;
    int forge_edges;
    int offmesh_edges;
};

static void count_edge_cb(
    float const p0[3], float const p1[3],
    unsigned char area, int is_boundary, void *user)
{
    struct edge_tally *t = (struct edge_tally *)user;
    (void)p0; (void)p1; (void)is_boundary;
    t->total++;
    if (area == RECAST_AREA_STATIC_BSP) t->static_edges++;
    if (area == RECAST_AREA_FORGE_SCENERY) t->forge_edges++;
    if (area == RECAST_AREA_OFFMESH) t->offmesh_edges++;
}

static void add_forge_scene_geometry(struct recast_nav_context *ctx, int seal_doorway)
{
    /* 2. Custom Forge walled base enclosing X=[0..10], Y=[-5..+5]:
       Front wall at X=[0.0..0.4] leaves a 1.4u infantry doorway at Y=[-0.7..+0.7] */
    add_box(ctx, 0.0f, -5.0f, 0.0f, 0.4f, -0.7f, 2.5f, RECAST_AREA_FORGE_SCENERY);
    add_box(ctx, 0.0f,  0.7f, 0.0f, 0.4f,  5.0f, 2.5f, RECAST_AREA_FORGE_SCENERY);
    if (seal_doorway)
        add_box(ctx, 0.0f, -0.7f, 0.0f, 0.4f, 0.7f, 2.5f, RECAST_AREA_FORGE_SCENERY);
    /* Side & back walls (leave Y=[-1.5..+1.5] open in back wall for the upper bridge) */
    add_box(ctx, 0.0f, -5.0f, 0.0f, 10.0f, -4.6f, 2.5f, RECAST_AREA_FORGE_SCENERY);
    add_box(ctx, 0.0f,  4.6f, 0.0f, 10.0f,  5.0f, 2.5f, RECAST_AREA_FORGE_SCENERY);
    add_box(ctx, 9.6f, -5.0f, 0.0f, 10.0f, -1.5f, 2.5f, RECAST_AREA_FORGE_SCENERY);
    add_box(ctx, 9.6f,  1.5f, 0.0f, 10.0f,  5.0f, 2.5f, RECAST_AREA_FORGE_SCENERY);

    /* 3. Custom Forge ramp ascending from (X=3.0, Z=0.0) to (X=7.0, Z=2.0), width Y=[-1.5..+1.5] */
    add_quad_up(ctx, 3.0f, -1.5f, 0.0f, 7.0f, 1.5f, 2.0f, RECAST_AREA_FORGE_SCENERY);

    /* 4. Custom Forge elevated 2nd-story bridge over canyon void: X=[7.0..14.0], Y=[-1.5..+1.5], Z=[1.8..2.0] */
    add_box(ctx, 7.0f, -1.5f, 1.8f, 14.0f, 1.5f, 2.0f, RECAST_AREA_FORGE_SCENERY);

    /* 5. Low Forge cover barricade inside courtyard for synthetic cover sampling: X=[2.2..2.6], Y=[-1.2..1.2], Z=[0.0..0.9] */
    add_box(ctx, 2.2f, -1.2f, 0.0f, 2.6f, 1.2f, 0.9f, RECAST_AREA_FORGE_SCENERY);

    /* 6. Zig-zag Forge baffle corridor at Y=[7.0..13.0] producing >4 straight-path corners */
    add_box(ctx, -12.0f, 6.6f, 0.0f, 7.0f, 7.0f, 2.5f, RECAST_AREA_FORGE_SCENERY);
    add_box(ctx, -12.0f, 13.0f, 0.0f, 7.0f, 13.4f, 2.5f, RECAST_AREA_FORGE_SCENERY);
    add_box(ctx, -8.2f, 9.5f, 0.0f, -7.8f, 13.0f, 2.5f, RECAST_AREA_FORGE_SCENERY);
    add_box(ctx, -4.2f, 7.0f, 0.0f, -3.8f, 10.5f, 2.5f, RECAST_AREA_FORGE_SCENERY);
    add_box(ctx, -0.2f, 9.5f, 0.0f, 0.2f, 13.0f, 2.5f, RECAST_AREA_FORGE_SCENERY);
    add_box(ctx, 3.8f, 7.0f, 0.0f, 4.2f, 10.5f, 2.5f, RECAST_AREA_FORGE_SCENERY);

    /* 7. Solid Forge barrier west of base (X=[-6.0..-5.5], Y=[-3.0..3.0]) for Vehicle NavMesh avoidance test */
    add_box(ctx, -6.0f, -3.0f, 0.0f, -5.5f, 3.0f, 2.5f, RECAST_AREA_FORGE_SCENERY);

    /* 8. Isolated elevated Forge balcony over ground (no ramp) for one-way drop-down link test */
    add_box(ctx, -14.0f, -12.0f, 1.10f, -10.0f, -8.0f, 1.25f, RECAST_AREA_FORGE_SCENERY);

    /* 9. Disconnected Forge island across void canyon for paired teleporter off-mesh link test */
    add_box(ctx, 18.0f, -2.0f, 0.0f, 22.0f, 2.0f, 0.2f, RECAST_AREA_FORGE_SCENERY);
}

int main(int argc, char **argv)
{
    struct recast_nav_context *ctx;
    struct recast_nav_stats inf_stats, veh_stats;
    float start_out[3] = {-4.0f, 0.0f, 0.0f};
    float bridge_goal[3] = {12.0f, 0.0f, 2.0f};
    float inside_courtyard[3] = {2.0f, 0.0f, 0.0f};
    float clamp_start[3] = {11.0f, 0.0f, 2.0f};
    float clamp_end[3] = {11.0f, 5.0f, 2.0f};
    float clamp_out[3] = {0.0f, 0.0f, 0.0f};
    float center_origin[3] = {0.0f, 0.0f, 0.0f};
    float path_pts[64 * 3];
    struct recast_cover_candidate cov_cands[48];
    int cov_count = 0;
    int saw_wall_cover = 0;
    int saw_forge_cover = 0;
    float cov_center[3] = {2.5f, 0.0f, 0.0f};
    float zig_start[3] = {-11.0f, 11.5f, 0.0f};
    float zig_goal[3] = {6.0f, 11.5f, 0.0f};
    float veh_start[3] = {-9.0f, 0.0f, 0.0f};
    float veh_goal[3] = {-2.5f, 0.0f, 0.0f};
    int partial = 0;
    int npts = 0;
    int passed_doorway = 0;
    int i;
    struct edge_tally tally;

    if (argc < 2) return 2;

    ctx = recast_nav_create();
    if (!ctx) return 3;
    recast_nav_begin_geometry(ctx);

    /* 1. Static BSP flat canyon ground: X in [-16, 10], Y in [-16, 16], Z = 0
       (Notice X > 10 has NO static ground underneath — void canyon drop!) */
    add_quad_up(ctx, -16.0f, -16.0f, 0.0f, 10.0f, 16.0f, 0.0f, RECAST_AREA_STATIC_BSP);
    recast_nav_mark_static_end(ctx);

    add_forge_scene_geometry(ctx, 0);

    if (!recast_nav_build_init(ctx, 1)) return 4;
    if (recast_nav_build_tiles_step(ctx, 0) != 0) return 5;
    if (!recast_nav_is_ready(ctx, RECAST_MESH_INFANTRY)) return 6;
    if (!recast_nav_is_ready(ctx, RECAST_MESH_VEHICLE)) return 7;

    recast_nav_get_stats(ctx, RECAST_MESH_INFANTRY, &inf_stats);
    recast_nav_get_stats(ctx, RECAST_MESH_VEHICLE, &veh_stats);
    if (inf_stats.poly_count <= 0 || inf_stats.static_poly_count <= 0 || inf_stats.forge_poly_count <= 0) {
        fprintf(stderr, "missing polys: total=%d static=%d forge=%d\n",
                inf_stats.poly_count, inf_stats.static_poly_count, inf_stats.forge_poly_count);
        return 8;
    }

    /* Infantry MUST walk from outside base (-4,0,0), through doorway at x=0, up ramp, onto bridge (12,0,2.0) */
    npts = recast_nav_find_path_halo(ctx, RECAST_MESH_INFANTRY, start_out, bridge_goal, path_pts, 64, &partial);
    if (npts < 2 || partial != 0) {
        fprintf(stderr, "infantry path failed npts=%d partial=%d\n", npts, partial);
        return 9;
    }
    if (fabsf(path_pts[(npts - 1) * 3 + 0] - bridge_goal[0]) > 1.2f ||
        fabsf(path_pts[(npts - 1) * 3 + 2] - bridge_goal[2]) > 0.6f) {
        fprintf(stderr, "infantry path end mismatch: (%.2f, %.2f, %.2f)\n",
                path_pts[(npts - 1) * 3 + 0], path_pts[(npts - 1) * 3 + 1], path_pts[(npts - 1) * 3 + 2]);
        return 10;
    }
    for (i = 0; i < npts - 1; i++) {
        float x0 = path_pts[i * 3 + 0], y0 = path_pts[i * 3 + 1];
        float x1 = path_pts[(i + 1) * 3 + 0], y1 = path_pts[(i + 1) * 3 + 1];
        if ((x0 <= 0.2f && x1 >= 0.2f) || (x0 >= 0.2f && x1 <= 0.2f)) {
            float t = (0.2f - x0) / ((fabsf(x1 - x0) > 1e-5f) ? (x1 - x0) : 1.0f);
            float y_at_door = y0 + (y1 - y0) * t;
            if (fabsf(y_at_door) <= 0.9f)
                passed_doorway = 1;
        }
    }
    if (!passed_doorway) {
        fprintf(stderr, "infantry path did not cross doorway\n");
        return 11;
    }

    /* Vehicle (0.95u radius) must NOT reach inside closed 1.4u doorway courtyard */
    partial = 0;
    npts = recast_nav_find_path_halo(ctx, RECAST_MESH_VEHICLE, start_out, inside_courtyard, path_pts, 64, &partial);
    if (npts > 0 && partial == 0) {
        float ex = path_pts[(npts - 1) * 3 + 0];
        if (ex > 0.6f) {
            fprintf(stderr, "vehicle squeezed through narrow doorway! end_x=%.2f\n", ex);
            return 12;
        }
    }

    /* Bridge edge cliff clamp: trying to walk from (11, 0, 2) off side edge toward (11, 5, 2) must stay <= 1.55u */
    if (!recast_nav_move_along_surface_halo(ctx, RECAST_MESH_INFANTRY, clamp_start, clamp_end, clamp_out))
        return 13;
    if (clamp_out[1] > 1.6f || clamp_out[2] < 1.6f) {
        fprintf(stderr, "bridge clamp failed: (%.2f, %.2f, %.2f)\n", clamp_out[0], clamp_out[1], clamp_out[2]);
        return 14;
    }

    /* Debug edge iterator must emit both static BSP (cyan) and Forge scenery (gold) edges */
    memset(&tally, 0, sizeof(tally));
    recast_nav_iterate_debug_edges_halo(ctx, RECAST_MESH_INFANTRY, center_origin, 40.0f, 4096, count_edge_cb, &tally);
    if (tally.total <= 0 || tally.static_edges <= 0 || tally.forge_edges <= 0) {
        fprintf(stderr, "debug edges missing: total=%d static=%d forge=%d\n",
                tally.total, tally.static_edges, tally.forge_edges);
        return 15;
    }

    /* Binary cache save/load CRC check */
    if (!recast_nav_save_binary(ctx, RECAST_MESH_INFANTRY, argv[1], 0x11223344u, 0xAABBCCDDu))
        return 16;
    if (recast_nav_load_binary(ctx, RECAST_MESH_INFANTRY, argv[1], 0x11223344u, 0x99999999u))
        return 17; /* wrong forge_crc must fail */
    if (!recast_nav_load_binary(ctx, RECAST_MESH_INFANTRY, argv[1], 0x11223344u, 0xAABBCCDDu))
        return 18;
    if (!recast_nav_is_ready(ctx, RECAST_MESH_INFANTRY))
        return 19;

    /* Synthetic Forge cover candidates around courtyard barricade */
    cov_count = recast_nav_sample_cover_candidates_halo(
        ctx, RECAST_MESH_INFANTRY, cov_center, 10.0f, cov_cands, 48);
    if (cov_count < 4) {
        fprintf(stderr, "cover sampler returned too few candidates: %d\n", cov_count);
        return 20;
    }
    for (i = 0; i < cov_count; i++) {
        float nlen = sqrtf(
            cov_cands[i].wall_normal_halo[0] * cov_cands[i].wall_normal_halo[0] +
            cov_cands[i].wall_normal_halo[1] * cov_cands[i].wall_normal_halo[1] +
            cov_cands[i].wall_normal_halo[2] * cov_cands[i].wall_normal_halo[2]);
        if (cov_cands[i].wall_dist <= 1.2f && nlen >= 0.9f && nlen <= 1.1f)
            saw_wall_cover = 1;
        if (cov_cands[i].area == RECAST_AREA_FORGE_SCENERY)
            saw_forge_cover = 1;
    }
    if (!saw_wall_cover || !saw_forge_cover) {
        fprintf(stderr, "cover check failed wall=%d forge=%d count=%d\n",
                saw_wall_cover, saw_forge_cover, cov_count);
        return 21;
    }

    /* Multi-segment (>4 corners) straight-path chunking through zig-zag Forge baffles */
    partial = 0;
    npts = recast_nav_find_path_halo(ctx, RECAST_MESH_INFANTRY, zig_start, zig_goal, path_pts, 64, &partial);
    if (npts < 5 || partial != 0) {
        fprintf(stderr, "zigzag path did not require multi-chunking: npts=%d partial=%d\n", npts, partial);
        return 22;
    }
    {
        float cur[3] = {zig_start[0], zig_start[1], zig_start[2]};
        int iter = 0;
        while (iter < 16) {
            float seg_pts[64 * 3];
            int seg_partial = 0;
            int seg_n = recast_nav_find_path_halo(ctx, RECAST_MESH_INFANTRY, cur, zig_goal, seg_pts, 64, &seg_partial);
            int first_idx = 0;
            int adv_idx;
            float dist_goal;
            if (seg_n <= 0) {
                fprintf(stderr, "chunked re-query failed iter=%d\n", iter);
                return 23;
            }
            while (first_idx + 1 < seg_n) {
                float dx = seg_pts[first_idx * 3 + 0] - cur[0];
                float dy = seg_pts[first_idx * 3 + 1] - cur[1];
                float dz = seg_pts[first_idx * 3 + 2] - cur[2];
                if (dx * dx + dy * dy + dz * dz >= 0.01f) break;
                first_idx++;
            }
            adv_idx = first_idx + 3;
            if (adv_idx >= seg_n) adv_idx = seg_n - 1;
            cur[0] = seg_pts[adv_idx * 3 + 0];
            cur[1] = seg_pts[adv_idx * 3 + 1];
            cur[2] = seg_pts[adv_idx * 3 + 2];
            dist_goal = sqrtf((cur[0] - zig_goal[0]) * (cur[0] - zig_goal[0]) +
                              (cur[1] - zig_goal[1]) * (cur[1] - zig_goal[1]));
            if (dist_goal <= 0.6f) break;
            iter++;
        }
        if (sqrtf((cur[0] - zig_goal[0]) * (cur[0] - zig_goal[0]) +
                  (cur[1] - zig_goal[1]) * (cur[1] - zig_goal[1])) > 0.6f) {
            fprintf(stderr, "chunked walker failed to reach zigzag goal\n");
            return 24;
        }
    }

    /* Vehicle NavMesh MUST route around the solid Forge wall X=[-6.0..-5.5], Y=[-3..3] */
    partial = 0;
    npts = recast_nav_find_path_halo(ctx, RECAST_MESH_VEHICLE, veh_start, veh_goal, path_pts, 64, &partial);
    if (npts < 3 || partial != 0) {
        fprintf(stderr, "vehicle detour path failed: npts=%d partial=%d\n", npts, partial);
        return 25;
    }
    for (i = 0; i < npts - 1; i++) {
        float x0 = path_pts[i * 3 + 0], y0 = path_pts[i * 3 + 1];
        float x1 = path_pts[(i + 1) * 3 + 0], y1 = path_pts[(i + 1) * 3 + 1];
        if ((x0 <= -5.75f && x1 >= -5.75f) || (x0 >= -5.75f && x1 <= -5.75f)) {
            float denom = (fabsf(x1 - x0) > 1e-5f) ? (x1 - x0) : 1.0f;
            float t = (-5.75f - x0) / denom;
            float y_at_wall = y0 + (y1 - y0) * t;
            if (fabsf(y_at_wall) <= 2.8f) {
                fprintf(stderr, "vehicle path clipped Forge barrier at y=%.2f\n", y_at_wall);
                return 26;
            }
        }
    }

    /* Phase E.1: Auto drop-down off-mesh links from isolated Forge balcony Z=1.25 down to Z=0.0 */
    {
        int dd_count = recast_nav_generate_dropdown_links(ctx, RECAST_MESH_INFANTRY, 0.35f, 1.80f, 32);
        float balc_top[3] = {-12.0f, -10.0f, 1.25f};
        float ground_out[3] = {-8.0f, -10.0f, 0.0f};
        if (dd_count <= 0) {
            fprintf(stderr, "no dropdown links generated\n");
            return 27;
        }
        partial = 0;
        npts = recast_nav_find_path_halo(ctx, RECAST_MESH_INFANTRY, balc_top, ground_out, path_pts, 64, &partial);
        if (npts < 2 || partial != 0) {
            fprintf(stderr, "dropdown path DOWN failed: npts=%d partial=%d\n", npts, partial);
            return 28;
        }
        partial = 0;
        npts = recast_nav_find_path_halo(ctx, RECAST_MESH_INFANTRY, ground_out, balc_top, path_pts, 64, &partial);
        if (npts > 0 && partial == 0) {
            fprintf(stderr, "dropdown link allowed walking UP one-way drop!\n");
            return 29;
        }
    }

    /* Phase E.2: Paired teleporter off-mesh link + Magenta RECAST_AREA_OFFMESH debug edges */
    {
        float tp_src[3] = {-10.0f, -10.0f, 0.0f};
        float tp_dst[3] = {20.0f, 0.0f, 0.2f};
        float tp_bmin[3] = {-10.5f, -10.5f, -0.5f};
        float tp_bmax[3] = {-9.5f, -9.5f, 1.0f};
        if (!recast_nav_add_offmesh_link_halo(ctx, tp_src, tp_dst, 0.75f, 0, RECAST_OFFMESH_TELEPORTER))
            return 30;
        if (recast_nav_mark_dirty_bounds_halo(ctx, tp_bmin, tp_bmax) <= 0)
            return 31;
        while (recast_nav_step_dirty_tiles(ctx, 2) > 0) {}

        partial = 0;
        npts = recast_nav_find_path_halo(ctx, RECAST_MESH_INFANTRY, tp_src, tp_dst, path_pts, 64, &partial);
        if (npts < 2 || partial != 0 ||
            fabsf(path_pts[(npts - 1) * 3 + 0] - tp_dst[0]) > 1.2f) {
            fprintf(stderr, "teleporter path to island failed: npts=%d partial=%d end_x=%.2f\n",
                    npts, partial, npts > 0 ? path_pts[(npts - 1) * 3 + 0] : -999.0f);
            return 32;
        }

        memset(&tally, 0, sizeof(tally));
        recast_nav_iterate_debug_edges_halo(ctx, RECAST_MESH_INFANTRY, tp_src, 30.0f, 4096, count_edge_cb, &tally);
        if (tally.offmesh_edges <= 0) {
            fprintf(stderr, "expected magenta offmesh debug edges, got 0\n");
            return 33;
        }
    }

    /* Phase E.3: Live dirty-tile Forge rebake (seal doorway -> verify blocked -> reopen -> verify passable) */
    {
        float door_bmin[3] = {-0.5f, -1.2f, -0.2f};
        float door_bmax[3] = {0.9f, 1.2f, 2.7f};
        int marked;

        recast_nav_reset_dynamic_geometry(ctx);
        add_forge_scene_geometry(ctx, 1);
        if (!recast_nav_rebuild_tile_index_keep_dirty(ctx))
            return 34;
        marked = recast_nav_mark_dirty_bounds_halo(ctx, door_bmin, door_bmax);
        if (marked <= 0 || marked >= (inf_stats.total_tiles + veh_stats.total_tiles)) {
            fprintf(stderr, "unexpected dirty tile count: marked=%d total=%d\n",
                    marked, inf_stats.total_tiles + veh_stats.total_tiles);
            return 35;
        }
        while (recast_nav_step_dirty_tiles(ctx, 2) > 0) {}

        partial = 0;
        npts = recast_nav_find_path_halo(ctx, RECAST_MESH_INFANTRY, start_out, bridge_goal, path_pts, 64, &partial);
        if (npts > 0 && partial == 0) {
            fprintf(stderr, "sealed doorway still allowed complete path!\n");
            return 36;
        }

        /* Now remove doorway seal and dirty-rebake ONLY the doorway region again */
        recast_nav_reset_dynamic_geometry(ctx);
        add_forge_scene_geometry(ctx, 0);
        if (!recast_nav_rebuild_tile_index_keep_dirty(ctx))
            return 37;
        recast_nav_mark_dirty_bounds_halo(ctx, door_bmin, door_bmax);
        while (recast_nav_step_dirty_tiles(ctx, 2) > 0) {}

        partial = 0;
        npts = recast_nav_find_path_halo(ctx, RECAST_MESH_INFANTRY, start_out, bridge_goal, path_pts, 64, &partial);
        if (npts < 2 || partial != 0) {
            fprintf(stderr, "reopened doorway path failed: npts=%d partial=%d\n", npts, partial);
            return 38;
        }
    }

    recast_nav_destroy(ctx);
    return 0;
}
""",
        encoding="utf-8",
    )

    cpp_sources = [
        *[str(RECAST_DIR / rel) for rel in EXPECTED_RECAST_SRCS],
        *[str(RECAST_DIR / rel) for rel in EXPECTED_DETOUR_SRCS],
        str(ROOT / "port/linux/game/recast_nav.cpp"),
    ]
    objs: list[str] = []
    common_flags = [
        clang,
        "--target=i686-pc-windows-msvc",
        "-O2",
        "-ffp-contract=off",
        "-D_CRT_SECURE_NO_WARNINGS",
        f"-I{RECAST_DIR / 'Recast' / 'Include'}",
        f"-I{RECAST_DIR / 'Detour' / 'Include'}",
        f"-I{ROOT / 'port/linux/game'}",
    ]

    for src in cpp_sources:
        obj = tmp_path / (Path(src).stem + ".o")
        res = subprocess.run(
            [*common_flags, "-x", "c++", "-std=c++14", "-fno-exceptions", "-fno-rtti", "-c", src, "-o", str(obj)],
            capture_output=True,
            text=True,
        )
        assert res.returncode == 0, f"C++ compile failed for {src}:\n{res.stderr}"
        objs.append(str(obj))

    c_obj = tmp_path / "test_recast_c.o"
    res_c = subprocess.run(
        [*common_flags, "-std=gnu89", "-c", str(harness), "-o", str(c_obj)],
        capture_output=True,
        text=True,
    )
    assert res_c.returncode == 0, f"C89 harness compile failed:\n{res_c.stderr}"

    link_res = subprocess.run(
        [clang, "--target=i686-pc-windows-msvc", *objs, str(c_obj), "-o", str(exe)],
        capture_output=True,
        text=True,
    )
    assert link_res.returncode == 0, f"link failed:\n{link_res.stdout}\n{link_res.stderr}"

    run_res = subprocess.run([str(exe), str(cache_file)], capture_output=True, text=True)
    assert run_res.returncode == 0, f"recast_nav test failed rc={run_res.returncode}: {run_res.stderr}"
