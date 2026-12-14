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
    assert '#define FORGE_VERSION_STRING "3.10.0"' in eng_h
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
