"""OCEM v1/v2 (.ocem / .ocemu), Chimera Zstd/Zlib, Dynamic Lobby 144, and Mantle Bridge tests."""

from __future__ import annotations

import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
EXE = ROOT / "build" / "windows" / "FaberCE.exe"


def _read(rel: str) -> str:
    return (ROOT / rel).read_text(encoding="utf-8")


def _find_clang() -> str | None:
    found = shutil.which("clang")
    if found:
        return found
    candidate = Path(r"C:\Program Files\LLVM\bin\clang.exe")
    return str(candidate) if candidate.is_file() else None


def _run(cmd: list[str], cwd: Path = ROOT) -> None:
    proc = subprocess.run(cmd, cwd=cwd, capture_output=True, text=True)
    if proc.returncode != 0:
        raise AssertionError(
            f"Command failed ({proc.returncode}): {' '.join(cmd)}\n"
            f"STDOUT:\n{proc.stdout}\nSTDERR:\n{proc.stderr}"
        )


def test_mantle_ocem_binary_markers_present() -> None:
    if not EXE.is_file():
        pytest.skip("build/windows/FaberCE.exe not built yet")
    data = EXE.read_bytes()
    required = [
        b'"ocemSupport":true',
        b'"ocemMaxProfile":1',
        b"ocem: uploaded ",
        b".ocemu",
        b"Unleashed PC UNLIMITED",
        b"FaberCE OCEMU",
    ]
    missing = [m.decode("ascii") for m in required if m not in data]
    assert not missing, f"Missing Mantle pre-launch OCEM markers in FaberCE.exe: {missing}"


def test_ocem_source_invariants_and_version_isolation() -> None:
    eng_h = _read("port/forge/include/forge_engine.h")
    from faberce_bump import read_forge_version
    assert f'#define FORGE_VERSION_STRING "{read_forge_version()}"' in eng_h
    assert "#define FORGE_NETWORK_VERSION 0x4631" in eng_h

    limits_h = _read("port/linux/include/halo_port_limits.h")
    assert "#define HALO_PORT_NETWORK_VERSION 46" in limits_h

    net_ovr = _read("port/forge/include/forge_net_override.h")
    assert "#define OCEM_FABER_LOBBY_NETWORK_VERSION 144" in net_ovr
    assert "forge_ocem_lobby_is_active" in net_ovr
    assert "forge_set_ocem_lobby_client" in net_ovr

    rt_c = _read("port/forge/src/forge_runtime_tags.c")
    mf_c = _read("port/linux/game/menu_functions.c")
    ncm_c = _read("source/networking/network_client_manager.c")
    assert "forge_ocem_lobby_is_active" in rt_c and "144L" in rt_c
    assert "custom_edition_active_map_is_ocem()" in rt_c or "custom_edition_map_is_ocem(" in rt_c
    assert "forge_set_ocem_lobby_client" in mf_c or "forge_set_ocem_lobby_client" in ncm_c

    mantle_c = _read("port/linux/game/mantle_bridge_game.c")
    assert 'ocemSupport\\":true' in mantle_c
    assert 'ocemMaxProfile\\":1' in mantle_c
    assert '"/mantle/reload-map"' in mantle_c
    assert '"/mantle/map/reload"' in mantle_c
    assert "mantle_normalize_map_name" in mantle_c

    ce_cache = _read("port/linux/game/custom_edition_cache.c")
    assert "OCEMU_FILE_EXTENSION" in ce_cache
    assert "OCEM_FILE_EXTENSION" in ce_cache
    assert "name_has_explicit_map_ext" in ce_cache
    idx_ocemu = ce_cache.index("OCEMU_FILE_EXTENSION)")
    idx_ocem = ce_cache.index("OCEM_FILE_EXTENSION)", idx_ocemu + 1)
    idx_map = ce_cache.index("MAP_FILE_EXTENSION)", idx_ocem + 1)
    assert idx_ocemu < idx_ocem < idx_map

    ce_maps = _read("port/linux/game/custom_edition_maps.c")
    assert "[OCEM]" in ce_maps and "[OCEM-U]" in ce_maps

    ocem_cache = _read("port/linux/game/ocem_cache.c")
    assert "ocem: uploaded " in ocem_cache
    assert "ocem_log_line(ready_msg)" in ocem_cache
    assert "error(_error_silent" in ocem_cache
    assert "ocem_active_read_audio_page_raw" in ocem_cache


@pytest.fixture(scope="module")
def ocem_vendor_objs(tmp_path_factory: pytest.TempPathFactory) -> list[str]:
    clang = _find_clang()
    if clang is None:
        pytest.skip("clang not available on PATH")

    target = "--target=i686-pc-windows-msvc"
    crt_flags = ["-D_CRT_SECURE_NO_WARNINGS", "-D_CRT_NONSTDC_NO_WARNINGS"]
    vendor_dir = tmp_path_factory.mktemp("ocem-vendor")
    vendor_objs: list[str] = []

    opus_dir = ROOT / "port" / "third_party" / "opus"
    opus_sources = [
        line.strip()
        for line in (opus_dir / "sources.txt").read_text(encoding="utf-8").splitlines()
        if line.strip()
    ]
    opus_inc = [
        f"-I{opus_dir / 'include'}",
        f"-I{opus_dir / 'celt'}",
        f"-I{opus_dir / 'silk'}",
        f"-I{opus_dir / 'silk' / 'float'}",
    ]
    opus_defines = ["-DOPUS_BUILD", "-DVAR_ARRAYS", "-DHAVE_LRINTF", "-DHAVE_LRINT"]

    for rel in opus_sources:
        obj = vendor_dir / ("opus_" + rel.replace("/", "_") + ".o")
        _run([
            clang, target, "-c", "-std=gnu11", "-O2", "-w",
            *crt_flags, *opus_defines, *opus_inc, str(opus_dir / rel), "-o", str(obj),
        ])
        vendor_objs.append(str(obj))

    zlib_dir = ROOT / "port" / "third_party" / "zlib"
    for zsrc in sorted(zlib_dir.glob("*.c")):
        obj = vendor_dir / ("zlib_" + zsrc.name + ".o")
        _run([
            clang, target, "-c", "-std=gnu11", "-O2", "-w",
            *crt_flags, "-DZ_PREFIX", "-Dz_errmsg=z_port_errmsg", f"-I{zlib_dir}",
            str(zsrc), "-o", str(obj),
        ])
        vendor_objs.append(str(obj))

    mono_obj = vendor_dir / "monocypher.o"
    _run([
        clang, target, "-c", "-std=gnu11", "-O2", "-w", *crt_flags,
        str(ROOT / "port" / "third_party" / "monocypher" / "monocypher.c"),
        "-o", str(mono_obj),
    ])
    vendor_objs.append(str(mono_obj))

    zstd_obj = vendor_dir / "ocem_zstd.o"
    _run([
        clang, target, "-c", "-std=gnu11", "-O2", "-w", *crt_flags,
        "-DOCEM_STANDALONE_TEST=1",
        f"-iquote", str(ROOT / "port" / "linux" / "include"),
        f"-I{ROOT / 'port' / 'linux' / 'game'}",
        f"-I{ROOT / 'port' / 'third_party' / 'zstd'}",
        f"-I{ROOT / 'port' / 'third_party' / 'zstd' / 'lib'}",
        str(ROOT / "port" / "linux" / "src" / "ocem_zstd.c"),
        "-o", str(zstd_obj),
    ])
    vendor_objs.append(str(zstd_obj))
    return vendor_objs


@pytest.mark.parametrize("profile", [0, 1])
def test_ocem_verify_self_test_both_profiles(
    tmp_path: Path,
    ocem_vendor_objs: list[str],
    profile: int,
) -> None:
    clang = _find_clang()
    assert clang is not None

    target = "--target=i686-pc-windows-msvc"
    crt_flags = ["-D_CRT_SECURE_NO_WARNINGS", "-D_CRT_NONSTDC_NO_WARNINGS"]
    opus_dir = ROOT / "port" / "third_party" / "opus"
    inc_common = [
        "-DOCEM_STANDALONE_TEST=1",
        *crt_flags,
        f"-DOCEM_BUILD_PROFILE={profile}",
        "-iquote", str(ROOT / "port" / "linux" / "include"),
        f"-I{ROOT / 'port' / 'linux' / 'game'}",
        f"-I{ROOT / 'port' / 'linux' / 'src'}",
        f"-I{ROOT / 'port' / 'third_party' / 'monocypher'}",
        f"-I{ROOT / 'port' / 'third_party' / 'zlib'}",
        f"-I{opus_dir / 'include'}",
    ]
    c_sources = [
        ROOT / "port" / "linux" / "src" / "ocem_codecs.c",
        ROOT / "port" / "linux" / "game" / "cache_file_formats.c",
        ROOT / "port" / "linux" / "game" / "ocem_mesh.c",
        ROOT / "port" / "linux" / "game" / "ocem_bvh.c",
        ROOT / "port" / "linux" / "game" / "ocem_model.c",
        ROOT / "port" / "linux" / "game" / "ocem_tag_ext.c",
        ROOT / "port" / "linux" / "game" / "ocem_pbr.c",
        ROOT / "port" / "linux" / "game" / "ocem_cache.c",
        ROOT / "port" / "tools" / "ocem_verify_test.c",
    ]
    ocem_objs: list[str] = []
    for src in c_sources:
        obj = tmp_path / f"p{profile}_{src.stem}.o"
        _run([
            clang, target, "-c", "-std=gnu11", "-O2", "-w",
            *inc_common, str(src), "-o", str(obj),
        ])
        ocem_objs.append(str(obj))

    exe_out = tmp_path / f"ocem_verify_p{profile}.exe"
    _run([clang, target, "-fuse-ld=lld", "-O2", *ocem_objs, *ocem_vendor_objs, "-o", str(exe_out)])

    proc = subprocess.run([str(exe_out), "--self-test"], cwd=tmp_path, capture_output=True, text=True)
    assert proc.returncode == 0, f"ocem_verify_test failed:\n{proc.stdout}\n{proc.stderr}"
    if profile == 0:
        assert "FaberCE OCEM (Unleashed Universal)" in proc.stdout
        assert "allow_sim=0" in proc.stdout
    else:
        assert "FaberCE OCEMU (Unleashed PC UNLIMITED)" in proc.stdout
        assert "allow_sim=1" in proc.stdout
    assert "OCEM V2 CODEC SELF-TEST OK" in proc.stdout


def test_ocem_shader_pbr_source_invariants() -> None:
    pbr_h = _read("port/linux/game/ocem_pbr.h")
    pbr_c = _read("port/linux/game/ocem_pbr.c")
    ext_h = _read("port/linux/game/ocem_tag_ext.h")
    models_c = _read("source/rasterizer/xbox/rasterizer_xbox_models.c")
    env_c = _read("source/rasterizer/xbox/rasterizer_xbox_environment.c")
    ce_cache = _read("port/linux/game/custom_edition_cache.c")
    ocem_cache = _read("port/linux/game/ocem_cache.c")
    cff_c = _read("port/linux/game/cache_file_formats.c")

    for tok in (
        "OCEM_PBR_FLAG_ENABLED",
        "OCEM_PBR_FLAG_HAS_BASE_COLOR",
        "OCEM_PBR_FLAG_HAS_EMISSIVE",
        "OCEM_PBR_FLAG_HAS_LIGHTMAP",
        "OCEM_PBR_TEX_LIGHTMAP",
        "OCEM_PBR_SCALAR_ROUGHNESS",
        "OCEM_PBR_SCALAR_METALLIC",
    ):
        assert tok in ext_h, f"Missing {tok} in ocem_tag_ext.h"

    for tok in (
        "struct ocem_pbr_eval",
        "ocem_pbr_evaluate(",
        "ocem_pbr_bind_table(",
        "ocem_pbr_dispose(",
        "ocem_pbr_has_active_shaders(",
        "ocem_pbr_apply_model_shader(",
        "ocem_pbr_apply_environment_lightmap(",
        "ocem_pbr_apply_environment_specular(",
        "ocem_pbr_apply_environment_reflection(",
        "ocem_pbr_override_texture_stage(",
    ):
        assert tok in pbr_h and tok in pbr_c, f"Missing {tok} in ocem_pbr.{{h,c}}"

    assert "ocem_pbr_has_active_shaders()" in models_c
    assert "ocem_pbr_apply_model_shader(" in models_c
    assert "ocem_pbr_has_active_shaders()" in env_c
    assert "ocem_pbr_apply_environment_lightmap(" in env_c
    assert "ocem_pbr_apply_environment_specular(" in env_c
    assert "ocem_pbr_apply_environment_reflection(" in env_c
    assert "ocem_pbr_override_texture_stage(shader, OCEM_PBR_TEX_LIGHTMAP, 2)" in env_c
    assert "ocem_pbr_override_texture_stage(shader, OCEM_PBR_TEX_LIGHTMAP, 1)" in env_c
    assert "ocem_pbr_override_texture_stage(shader, OCEM_PBR_TEX_LIGHTMAP, 0)" in env_c
    assert "ev->ao_strength" in pbr_c and "ev->normal_scale" in pbr_c
    assert "custom_edition_ocem_bind_pbr_shaders(" in ce_cache
    assert "custom_edition_cache_shader_at_index(" in ce_cache and "custom_edition_cache_shader_at_index(" in cff_c
    assert "ocem_pbr_dispose();" in ocem_cache


def test_ocem_shader_pbr_evaluate_c_harness(tmp_path: Path) -> None:
    clang = _find_clang()
    assert clang is not None

    driver = tmp_path / "pbr_test.c"
    exe = tmp_path / "pbr_test.exe"
    driver.write_text(
        r"""
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ocem_format.h"
#include "ocem_tag_ext.h"
#include "ocem_pbr.h"

static int in01(float v) { return (v == v) && v >= 0.0f && v <= 1.0f; }

int main(void) {
    struct ocem_ext_shader_pbr pbr_in, pbr_out;
    struct ocem_tag_ext_build_record rec_in;
    struct ocem_tag_ext_table tbl;
    struct ocem_tag_ext_record_view const *rv;
    struct ocem_pbr_eval ev;
    uint8_t payload[108];
    uint8_t *oext_buf = NULL;
    uint32_t oext_bytes = 0;

    /* 1. Metallic colored conductor + emissive + specular */
    memset(&pbr_in, 0, sizeof(pbr_in));
    pbr_in.pbr_flags = OCEM_PBR_FLAG_ENABLED | OCEM_PBR_FLAG_HAS_BASE_COLOR |
        OCEM_PBR_FLAG_HAS_EMISSIVE | OCEM_PBR_FLAG_HAS_ORM_FACTORS |
        OCEM_PBR_FLAG_SPECULAR_COLOR | OCEM_PBR_FLAG_HAS_LIGHTMAP;
    pbr_in.channel_layout = 1U;
    pbr_in.otex_page_ids[OCEM_PBR_TEX_ALBEDO] = 77U;
    pbr_in.otex_page_ids[OCEM_PBR_TEX_NORMAL] = 88U;
    pbr_in.otex_page_ids[OCEM_PBR_TEX_LIGHTMAP] = 99U;
    pbr_in.scalars[OCEM_PBR_SCALAR_ROUGHNESS] = 0.20f;
    pbr_in.scalars[OCEM_PBR_SCALAR_METALLIC] = 1.0f;
    pbr_in.scalars[OCEM_PBR_SCALAR_AO_STRENGTH] = 0.90f;
    pbr_in.scalars[OCEM_PBR_SCALAR_NORMAL_SCALE] = 1.25f;
    pbr_in.scalars[OCEM_PBR_SCALAR_BASE_R] = 0.80f;
    pbr_in.scalars[OCEM_PBR_SCALAR_BASE_G] = 0.50f;
    pbr_in.scalars[OCEM_PBR_SCALAR_BASE_B] = 0.20f;
    pbr_in.scalars[OCEM_PBR_SCALAR_EMISSIVE_R] = 0.50f;
    pbr_in.scalars[OCEM_PBR_SCALAR_EMISSIVE_G] = 0.25f;
    pbr_in.scalars[OCEM_PBR_SCALAR_EMISSIVE_B] = 0.00f;
    pbr_in.scalars[OCEM_PBR_SCALAR_EMISSIVE_INT] = 2.0f;
    pbr_in.scalars[OCEM_PBR_SCALAR_SPEC_STRENGTH] = 1.0f;

    if (!ocem_tag_ext_write_shader_pbr(&pbr_in, payload)) return 1;
    memset(&rec_in, 0, sizeof(rec_in));
    rec_in.tag_index = 42U;
    rec_in.group_fourcc = 0x736F736FU; /* 'soso' */
    rec_in.ext_type = OCEM_EXT_TYPE_SHADER_PBR;
    rec_in.compat_class = OCEM_EXT_COMPAT_VISUAL_ONLY;
    rec_in.ext_version = 1U;
    rec_in.payload = payload;
    rec_in.payload_size = 108U;
    if (!ocem_tag_ext_pack(&rec_in, 1U, &oext_buf, &oext_bytes)) return 2;
    if (ocem_tag_ext_unpack(oext_buf, oext_bytes, 0, &tbl) != 1) return 3;
    rv = ocem_tag_ext_find(&tbl, 42U, OCEM_EXT_TYPE_SHADER_PBR);
    if (!rv || !ocem_tag_ext_read_shader_pbr(&tbl, rv, &pbr_out)) return 4;

    ocem_pbr_evaluate(&pbr_out, &ev);
    if (!ev.active) return 5;
    if (!ev.has_otex_slot[OCEM_PBR_TEX_ALBEDO] || ev.otex_page_ids[OCEM_PBR_TEX_ALBEDO] != 77U) return 13;
    if (!ev.has_otex_slot[OCEM_PBR_TEX_NORMAL] || ev.otex_page_ids[OCEM_PBR_TEX_NORMAL] != 88U) return 14;
    if (!ev.has_otex_slot[OCEM_PBR_TEX_LIGHTMAP] || ev.otex_page_ids[OCEM_PBR_TEX_LIGHTMAP] != 99U) return 16;
    if (ev.has_otex_slot[OCEM_PBR_TEX_EMISSIVE]) return 15;
    if (fabsf(ev.ao_strength - 0.90f) > 1e-4f || fabsf(ev.normal_scale - 1.25f) > 1e-4f) return 17;
    if (fabsf(ev.f0_perp[0] - 0.80f) > 1e-4f || fabsf(ev.f0_perp[2] - 0.20f) > 1e-4f) return 6;
    if (fabsf(ev.emissive[0] - 1.0f) > 1e-4f || fabsf(ev.emissive[1] - 0.50f) > 1e-4f) return 7;
    if (!in01(ev.perp_alpha) || !in01(ev.para_alpha) || !in01(ev.diffuse_energy) || !in01(ev.spec_brightness)) return 8;
    if (ev.diffuse_energy >= 0.30f) return 9; /* metallic suppresses diffuse energy */

    /* 2. Dielectric (low F0) */
    memset(&pbr_in, 0, sizeof(pbr_in));
    pbr_in.pbr_flags = OCEM_PBR_FLAG_ENABLED | OCEM_PBR_FLAG_HAS_ORM_FACTORS;
    pbr_in.scalars[OCEM_PBR_SCALAR_ROUGHNESS] = 0.60f;
    pbr_in.scalars[OCEM_PBR_SCALAR_METALLIC] = 0.0f;
    ocem_pbr_evaluate(&pbr_in, &ev);
    if (fabsf(ev.f0_perp[0] - 0.04f) > 1e-4f || fabsf(ev.diffuse_energy - 1.0f) > 1e-4f) return 10;

    /* 3. NaN/Inf/Out-of-bounds sanitization & [0,1] clamping */
    memset(&pbr_in, 0, sizeof(pbr_in));
    pbr_in.pbr_flags = OCEM_PBR_FLAG_ENABLED | OCEM_PBR_FLAG_HAS_BASE_COLOR |
        OCEM_PBR_FLAG_HAS_EMISSIVE | OCEM_PBR_FLAG_HAS_ORM_FACTORS | OCEM_PBR_FLAG_SPECULAR_COLOR;
    pbr_in.scalars[OCEM_PBR_SCALAR_ROUGHNESS] = 0.0f / 0.0f; /* NaN */
    pbr_in.scalars[OCEM_PBR_SCALAR_METALLIC] = 5.0f;
    pbr_in.scalars[OCEM_PBR_SCALAR_BASE_R] = -3.0f;
    pbr_in.scalars[OCEM_PBR_SCALAR_BASE_G] = 1e20f;
    pbr_in.scalars[OCEM_PBR_SCALAR_EMISSIVE_R] = 99.0f;
    pbr_in.scalars[OCEM_PBR_SCALAR_SPEC_STRENGTH] = 100.0f;
    ocem_pbr_evaluate(&pbr_in, &ev);
    for (int i = 0; i < 3; i++) {
        if (!in01(ev.base_tint[i]) || !in01(ev.emissive[i]) ||
            !in01(ev.f0_perp[i]) || !in01(ev.f0_para[i])) return 11;
    }
    if (!in01(ev.roughness) || !in01(ev.metallic) ||
        !in01(ev.perp_alpha) || !in01(ev.para_alpha) ||
        !in01(ev.diffuse_energy) || !in01(ev.spec_brightness)) return 12;

    ocem_tag_ext_free(&tbl);
    free(oext_buf);
    printf("OCEM PBR EVALUATOR OK\n");
    return 0;
}
""",
        encoding="utf-8",
    )

    game_dir = ROOT / "port" / "linux" / "game"
    _run([
        clang, "--target=i686-pc-windows-msvc", "-fuse-ld=lld", "-O2",
        "-DOCEM_STANDALONE_TEST=1", "-D_CRT_SECURE_NO_WARNINGS",
        f"-I{game_dir}",
        str(driver),
        str(game_dir / "ocem_tag_ext.c"),
        str(game_dir / "ocem_pbr.c"),
        "-o", str(exe),
    ])
    proc = subprocess.run([str(exe)], cwd=tmp_path, capture_output=True, text=True)
    assert proc.returncode == 0, f"pbr_test failed rc={proc.returncode}:\n{proc.stdout}\n{proc.stderr}"
    assert "OCEM PBR EVALUATOR OK" in proc.stdout


def test_opence_109_tier1_sync_invariants() -> None:
    limits_h = _read("port/linux/include/halo_port_limits.h")
    assert "#define HALO_PORT_NETWORK_VERSION 46" in limits_h
    assert "#define HALO_PORT_ADVERTISED_CAPABILITIES_FLAG 0x80" in limits_h
    assert "#define HALO_PORT_ADVERTISED_STOCK_CAPABILITIES_FLAG 0x08" in limits_h
    assert "#define HALO_PORT_ADVERTISED_SKULLS_FLAG 0x08" in limits_h
    assert "#define HALO_PORT_JOIN_VERSION(" in limits_h

    prof_h = _read("port/linux/include/ocem_profile.h")
    assert prof_h.count("#define OCEM_NETWORK_VERSION                      45") == 2
    assert prof_h.count("#define OCEM_GAME_STATE_CPU_SIZE                  0x15C0000") == 2

    cap_h = _read("port/linux/include/halo_port_capacity.h")
    assert "#define HALO_PORT_GAME_STATE_CPU_SIZE 0x15C0000" in cap_h
    assert "#define HALO_PORT_MAXIMUM_GLOWS 256" in cap_h
    assert "#define HALO_PORT_MAXIMUM_GLOW_PARTICLES 16384" in cap_h

    models_h = _read("source/models/models.h")
    models_c = _read("source/models/models.c")
    chief_c = _read("port/linux/game/menu_chief.c")
    assert "_render_model_first_person_legs_bit = 5" in models_h
    assert "_render_model_menu_bit" in models_c
    assert "#define RENDER_MODEL_MENU_FLAG (1UL << 4)" in chief_c

    nsmh_c = _read("source/networking/network_server_message_handler.c")
    assert "HALO_PORT_JOIN_VERSION(join_game_request.network_version)" in nsmh_c
    assert "else if (!forge_network_version_is_isolated())" in nsmh_c
    assert "network_game_server_set_features(machine_index, join_game_request.network_version)" in nsmh_c

    ncm_c = _read("source/networking/network_client_manager.c")
    assert "network_game_client_entry_is_modded(" in ncm_c

    nsm_c = _read("source/networking/network_server_manager.c")
    assert "network_game_server_balance_teams_step(" in nsm_c
    assert "!network_game_server_is_pve(server)" in nsm_c

    rast_h = _read("source/rasterizer/rasterizer.h")
    assert "RASTERIZER_MAXIMUM_DYNAMIC_TRIANGLES = OCEM_MAX_DYNAMIC_TRIANGLES" in rast_h
    assert "RASTERIZER_MAXIMUM_DYNAMIC_UNLIT_VERTICES = 4 * (HALO_PORT_MAXIMUM_PARTICLES + HALO_PORT_MAXIMUM_GLOW_PARTICLES) + 1" in rast_h

    cheats_c = _read("source/game/cheats.c")
    hs_c = _read("source/hs/hs.c")
    assert "cheats_network_client_scripts_ran(" in cheats_c
    assert "hs_map_rider_ejection_hold(" in hs_c
    assert "hs_map_rider_ejection_restore(" in hs_c


def test_ocem_v3130_parity_and_forge_repacker(tmp_path: Path, ocem_vendor_objs: list[str]) -> None:
    clang = _find_clang()
    assert clang is not None

    cap_h = _read("port/linux/include/halo_port_capacity.h")
    assert "#define HALO_PORT_MAXIMUM_OBJECTS_PER_MAP OCEM_MAX_OBJECTS_PER_MAP" in cap_h
    assert "#define HALO_PORT_MAXIMUM_ACTORS OCEM_MAX_ACTORS" in cap_h

    hs_c = _read("source/hs/hs.c")
    assert "#define MAXIMUM_HS_SYNTAX_NODES_PER_SCENARIO OCEM_MAX_HS_SYNTAX_NODES" in hs_c
    assert "#define MAXIMUM_HS_SCRIPTS_PER_SCENARIO OCEM_MAX_HS_SCRIPTS" in hs_c

    models_c = _read("source/rasterizer/xbox/rasterizer_xbox_models.c")
    env_c = _read("source/rasterizer/xbox/rasterizer_xbox_environment.c")
    assert "ocem_pbr_override_texture_stage(" in models_c
    assert "ocem_pbr_override_texture_stage(" in env_c

    hooks_c = _read("port/forge/src/forge_hooks.c")
    rt_c = _read("port/forge/src/forge_runtime_tags.c")
    cb_c = _read("port/forge/src/forge_cache_builder.c")
    ce_c = _read("port/linux/game/custom_edition_cache.c")
    assert "forge_probe_map_ext_path(" in hooks_c
    assert "OCEM_CHUNK_TAG_META" in hooks_c and "OCEM_CHUNK_TAG_META" in rt_c
    assert "cb_write_ocem_repacked_file(" in cb_c
    assert "cb_verify_ce_structure_bsps_ex(" in cb_c
    assert "CUSTOM_EDITION_CACHE_FILE_MAXIMUM_BYTES" in ce_c

    # Verify HALO_PORT_MAXIMUM_OBJECTS_PER_MAP keeps 8192 by default and expands to 16384 with OCEM_EXTENDED_POOLS_UNLEASHED
    pool_c = tmp_path / "pool_check.c"
    pool_c.write_text(
        '#include <stdio.h>\n#include "ocem_profile.h"\n#include "halo_port_capacity.h"\n'
        'int main(void) { printf("%d", HALO_PORT_MAXIMUM_OBJECTS_PER_MAP); return 0; }\n',
        encoding="utf-8",
    )
    for extra_def, expected in [([], "8192"), (["-DOCEM_EXTENDED_POOLS_UNLEASHED"], "16384")]:
        exe = tmp_path / f"pool_{expected}.exe"
        _run([
            clang, "--target=i686-pc-windows-msvc", "-fuse-ld=lld",
            *extra_def, "-iquote", str(ROOT / "port" / "linux" / "include"),
            str(pool_c), "-o", str(exe),
        ])
        out = subprocess.run([str(exe)], capture_output=True, text=True, check=True)
        assert out.stdout.strip() == expected

    # Verify streaming OCEM repacker integrity (header_crc32 + content_blake2b + FLG1 + preserved OEXT/OMSH chunks)
    rt_driver = tmp_path / "ocem_roundtrip_check.c"
    rt_exe = tmp_path / "ocem_roundtrip_check.exe"
    rt_driver.write_text(
        r"""
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ocem_profile.h"
#include "ocem_format.h"
#include "ocem_codecs.h"
#include "ocem_cache.h"

int config_boolean(const char *name) { (void)name; return 1; }
long config_integer(const char *name) { (void)name; return 0; }

int main(void) {
    uint8_t hdr[0x800];
    uint8_t tag_meta[128];
    uint8_t omsh[128];
    uint8_t oext[64];
    uint8_t toc[3 * OCEM_TOC_ENTRY_BYTES];
    struct ocem_sub_header sub;
    uint8_t sub144[OCEM_SUBHEADER_BYTES];
    ocem_blake2b_stream *b2;
    struct ocem_container c;
    struct ocem_chunk_descriptor const *d_tag, *d_mesh, *d_ext;
    uint8_t *buf = NULL;
    uint32_t len = 0U;
    FILE *f;
    uint64_t total_sz;
    uint32_t i;

    memset(hdr, 0, sizeof(hdr));
    memset(tag_meta, 0, sizeof(tag_meta));
    for (i = 0; i < sizeof(tag_meta); i++) tag_meta[i] = (uint8_t)(i + 1U);
    ocem_w32(tag_meta + 0x24U, 0x74616773UL); /* 'tags' */
    memset(omsh, 0xA5, sizeof(omsh));
    memset(oext, 0x5A, sizeof(oext));

    memset(toc, 0, sizeof(toc));
    /* chunk 0: TAG_META @ 0x800 */
    ocem_w32(toc + 0 * 48 + 0, OCEM_CHUNK_TAG_META);
    ocem_w64(toc + 0 * 48 + 8, 0x800ULL);
    ocem_w64(toc + 0 * 48 + 16, sizeof(tag_meta));
    ocem_w64(toc + 0 * 48 + 24, sizeof(tag_meta));
    ocem_w64(toc + 0 * 48 + 32, ocem_blake2b_64(tag_meta, sizeof(tag_meta)));
    ocem_w16(toc + 0 * 48 + 40, _ocem_codec_raw);

    /* chunk 1: OMSH @ 0x880 */
    ocem_w32(toc + 1 * 48 + 0, OCEM_CHUNK_BSP_GPU_MESH);
    ocem_w64(toc + 1 * 48 + 8, 0x880ULL);
    ocem_w64(toc + 1 * 48 + 16, sizeof(omsh));
    ocem_w64(toc + 1 * 48 + 24, sizeof(omsh));
    ocem_w64(toc + 1 * 48 + 32, ocem_blake2b_64(omsh, sizeof(omsh)));
    ocem_w16(toc + 1 * 48 + 40, _ocem_codec_raw);

    /* chunk 2: OEXT @ 0x900 */
    ocem_w32(toc + 2 * 48 + 0, OCEM_CHUNK_TAG_EXT);
    ocem_w64(toc + 2 * 48 + 8, 0x900ULL);
    ocem_w64(toc + 2 * 48 + 16, sizeof(oext));
    ocem_w64(toc + 2 * 48 + 24, sizeof(oext));
    ocem_w64(toc + 2 * 48 + 32, ocem_blake2b_64(oext, sizeof(oext)));
    ocem_w16(toc + 2 * 48 + 40, _ocem_codec_raw);

    total_sz = 0x940ULL + sizeof(toc);
    memset(&sub, 0, sizeof(sub));
    sub.magic = OCEM_MAGIC;
    sub.format_version = 2U;
    sub.min_profile = 1U;
    sub.feature_flags = OCEM_FLAG_GPU_MESH | OCEM_FLAG_TAG_EXT;
    sub.toc_entry_count = 3U;
    sub.toc_offset = 0x940ULL;
    sub.toc_bytes = sizeof(toc);
    sub.total_file_bytes = total_sz;
    sub.tag_cache_bytes = 0x100000U;
    b2 = ocem_blake2b_stream_new();
    ocem_blake2b_stream_update(b2, toc, sizeof(toc));
    ocem_blake2b_stream_update(b2, tag_meta, sizeof(tag_meta));
    ocem_blake2b_stream_update(b2, omsh, sizeof(omsh));
    ocem_blake2b_stream_update(b2, oext, sizeof(oext));
    ocem_blake2b_stream_final(b2, sub.content_blake2b);
    ocem_sub_header_serialize(&sub, sub144);
    sub.header_crc32 = ocem_crc32_update(ocem_crc32_update(0U, NULL, 0U), sub144, 0x58U);
    ocem_w32(sub144 + 88, sub.header_crc32);

    ocem_w32(hdr + 0x00, 0x68656164UL);
    ocem_w32(hdr + 0x04, OCEM_CACHE_VERSION);
    ocem_w32(hdr + 0x08, (uint32_t)total_sz);
    ocem_w32(hdr + 0x10, 0x800U);
    ocem_w32(hdr + 0x14, sizeof(tag_meta));
    ocem_w32(hdr + 0x1FC, 0x464C4731UL);
    ocem_w32(hdr + 0x7FC, 0x666F6F74UL);
    memcpy(hdr + OCEM_SUBHEADER_OFFSET, sub144, sizeof(sub144));

    f = fopen("rt_test.ocemu", "wb");
    if (!f) return 1;
    fwrite(hdr, 1, sizeof(hdr), f);
    fwrite(tag_meta, 1, sizeof(tag_meta), f);
    fwrite(omsh, 1, sizeof(omsh), f);
    fwrite(oext, 1, sizeof(oext), f);
    fwrite(toc, 1, sizeof(toc), f);
    fclose(f);

    if (!ocem_container_open("rt_test.ocemu", &c)) return 2;
    if (c.sub.header_crc32 != sub.header_crc32) return 3;
    d_tag = ocem_container_find_chunk(&c, OCEM_CHUNK_TAG_META, 0U);
    d_mesh = ocem_container_find_chunk(&c, OCEM_CHUNK_BSP_GPU_MESH, 0U);
    d_ext = ocem_container_find_chunk(&c, OCEM_CHUNK_TAG_EXT, 0U);
    if (!d_tag || !d_mesh || !d_ext) return 4;
    if (!ocem_container_read_chunk(&c, d_ext, &buf, &len) || len != sizeof(oext) || memcmp(buf, oext, sizeof(oext)) != 0) return 5;
    free(buf);
    ocem_container_close(&c);
    printf("OCEM ROUNDTRIP OK\n");
    return 0;
}
""",
        encoding="utf-8",
    )
    _run([
        clang, "--target=i686-pc-windows-msvc", "-fuse-ld=lld", "-std=gnu11", "-O2", "-w",
        "-DOCEM_STANDALONE_TEST=1", "-D_CRT_SECURE_NO_WARNINGS", "-DOCEM_BUILD_PROFILE=1",
        "-iquote", str(ROOT / "port" / "linux" / "include"),
        f"-I{ROOT / 'port' / 'linux' / 'game'}",
        f"-I{ROOT / 'port' / 'linux' / 'src'}",
        f"-I{ROOT / 'port' / 'third_party' / 'monocypher'}",
        f"-I{ROOT / 'port' / 'third_party' / 'zlib'}",
        f"-I{ROOT / 'port' / 'third_party' / 'opus' / 'include'}",
        str(rt_driver),
        str(ROOT / "port" / "linux" / "src" / "ocem_codecs.c"),
        str(ROOT / "port" / "linux" / "game" / "ocem_mesh.c"),
        str(ROOT / "port" / "linux" / "game" / "ocem_bvh.c"),
        str(ROOT / "port" / "linux" / "game" / "ocem_model.c"),
        str(ROOT / "port" / "linux" / "game" / "ocem_tag_ext.c"),
        str(ROOT / "port" / "linux" / "game" / "ocem_cache.c"),
        *ocem_vendor_objs,
        "-o", str(rt_exe),
    ])
    proc = subprocess.run([str(rt_exe)], cwd=tmp_path, capture_output=True, text=True)
    assert proc.returncode == 0, f"roundtrip check failed rc={proc.returncode}:\n{proc.stdout}\n{proc.stderr}"
    assert "OCEM ROUNDTRIP OK" in proc.stdout
