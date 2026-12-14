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
    ]
    missing = [m.decode("ascii") for m in required if m not in data]
    assert not missing, f"Missing Mantle pre-launch OCEM markers in FaberCE.exe: {missing}"


def test_ocem_source_invariants_and_version_isolation() -> None:
    eng_h = _read("port/forge/include/forge_engine.h")
    assert '#define FORGE_VERSION_STRING "3.11.0"' in eng_h
    assert "#define FORGE_NETWORK_VERSION 0x4631" in eng_h

    limits_h = _read("port/linux/include/halo_port_limits.h")
    assert "#define HALO_PORT_NETWORK_VERSION 44" in limits_h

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
        assert "FaberCE (Unleashed Universal)" in proc.stdout
        assert "allow_sim=0" in proc.stdout
    else:
        assert "FaberCE (Unleashed PC UNLIMITED)" in proc.stdout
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
    ):
        assert tok in pbr_h and tok in pbr_c, f"Missing {tok} in ocem_pbr.{{h,c}}"

    assert "ocem_pbr_has_active_shaders()" in models_c
    assert "ocem_pbr_apply_model_shader(" in models_c
    assert "ocem_pbr_has_active_shaders()" in env_c
    assert "ocem_pbr_apply_environment_lightmap(" in env_c
    assert "ocem_pbr_apply_environment_specular(" in env_c
    assert "ocem_pbr_apply_environment_reflection(" in env_c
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
        OCEM_PBR_FLAG_HAS_EMISSIVE | OCEM_PBR_FLAG_HAS_ORM_FACTORS | OCEM_PBR_FLAG_SPECULAR_COLOR;
    pbr_in.channel_layout = 1U;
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
