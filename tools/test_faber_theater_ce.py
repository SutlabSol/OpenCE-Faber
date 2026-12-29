"""End-to-end verification tests for FaberCE v3.26.0 + FaberTheater v0.2.0 integration."""

from __future__ import annotations

import json
import os
import struct
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SUITE_ROOT = ROOT.parent.parent
FABER_THEATER_EXE = SUITE_ROOT / "FaberTheater" / "FaberTheater - Testing" / "build" / "windows" / "FaberTheater.exe"
FABERCE_EXE = ROOT / "build" / "windows" / "FaberCE.exe"
BLOODGULCH_CANDIDATES = [
    SUITE_ROOT / "FaberOnline" / "FaberOnline - Testing" / "build" / "windows" / "GAME MAPS" / "custom_maps" / "bloodgulch.map",
    SUITE_ROOT / "FaberOnline" / "FaberOnline - Testing" / "build" / "windows" / "GAME MAPS" / "maps" / "bloodgulch.map",
]


def _make_synthetic_ocreplay(path: Path) -> None:
    """Create a valid minimal OCREPLAY v4 header file for headless conversion testing."""
    hdr = bytearray(384)
    hdr[0:8] = b"OCREPLAY"
    struct.pack_into("<I", hdr, 8, 4)        # format 4
    struct.pack_into("<I", hdr, 12, 0x4631)  # network version
    struct.pack_into("<I", hdr, 20, 30)      # tick rate
    struct.pack_into("<I", hdr, 28, 384)     # header size
    map_name = b"levels\\test\\bloodgulch\\bloodgulch"
    hdr[40:40 + len(map_name)] = map_name
    variant = b"CTF"
    hdr[168:168 + len(variant)] = variant
    struct.pack_into("<I", hdr, 280, 600)    # duration ticks (20s)
    srv = b"FaberCE Test Lobby"
    hdr[288:288 + len(srv)] = srv
    player = b"MasterChief"
    hdr[352:352 + len(player)] = player
    path.write_bytes(bytes(hdr))


def test_version_bump_and_network_isolation() -> None:
    forge_h = (ROOT / "port" / "forge" / "include" / "forge_engine.h").read_text(encoding="utf-8")
    assert ('#define FORGE_VERSION_STRING "3.26.' in forge_h) or ('#define FORGE_VERSION_STRING "3.27.' in forge_h)
    assert "#define FORGE_NETWORK_VERSION 0x4631" in forge_h


def test_replay_and_cli_wiring() -> None:
    nr = (ROOT / "port" / "linux" / "game" / "network_replay.c").read_text(encoding="utf-8")
    assert '#include "faber_theater_ce.h"' in nr
    assert "faber_theater_ce_start(" in nr
    assert "faber_theater_ce_tick();" in nr
    assert "faber_theater_ce_stop(" in nr

    wp = (ROOT / "port" / "windows" / "src" / "win32_posix.c").read_text(encoding="utf-8")
    for flag in ("--theater-play", "--theater-seek-ms", "--theater-pov", "--theater-project", "--theater-convert", "--theater-out"):
        assert flag in wp

    tap = (ROOT / "port" / "linux" / "game" / "faber_theater_ce.c").read_text(encoding="utf-8")
    assert "HALO_THEATER_SHARED_ROOT" in tap or "ft_tap_is_enabled" in tap


def test_end_to_end_convert_inspect_bsp_and_export(tmp_path: Path) -> None:
    assert FABERCE_EXE.is_file(), f"Missing {FABERCE_EXE}"
    assert FABER_THEATER_EXE.is_file(), f"Missing {FABER_THEATER_EXE}"

    in_rep = tmp_path / "sample.ocreplay"
    vault = tmp_path / "vault"
    _make_synthetic_ocreplay(in_rep)

    env = os.environ.copy()
    env.pop("HALO_THEATER_SHARED_ROOT", None)

    conv = subprocess.run(
        [str(FABERCE_EXE), "--theater-convert", str(in_rep), "--theater-out", str(vault)],
        capture_output=True,
        text=True,
        timeout=30,
        env=env,
    )
    assert conv.returncode == 0, f"convert failed rc={conv.returncode} out={conv.stdout!r} err={conv.stderr!r}"
    meta_out = json.loads(conv.stdout.strip().splitlines()[-1])
    assert meta_out["ok"] is True
    match_dir = Path(meta_out["match_dir"])

    for req in ("native.ocreplay", "match.ftheater", "meta.json", "project.ftproj"):
        p = match_dir / req
        assert p.is_file() and p.stat().st_size > 0, f"Missing {p}"

    insp = subprocess.run(
        [str(FABER_THEATER_EXE), "--inspect", str(match_dir / "match.ftheater")],
        capture_output=True,
        text=True,
        timeout=30,
    )
    assert insp.returncode == 0, insp.stderr
    summary = json.loads(insp.stdout.strip().splitlines()[-1])
    assert summary["ok"] is True
    assert summary["game_id"] == "faberce"
    assert summary["map_file"] == "bloodgulch.map"
    assert summary["frame_count"] > 0

    bg = next((p for p in BLOODGULCH_CANDIDATES if p.is_file()), None)
    if bg is not None:
        bsp_dir = tmp_path / "bsp_bg"
        ext = subprocess.run(
            [str(FABER_THEATER_EXE), "--extract-bsp", str(bg), "--out", str(bsp_dir)],
            capture_output=True,
            text=True,
            timeout=30,
        )
        assert ext.returncode == 0, ext.stderr
        ext_json = json.loads(ext.stdout.strip().splitlines()[-1])
        assert ext_json["ok"] is True
        assert ext_json["vertex_count"] > 1000
        assert ext_json["triangle_count"] > 1000
        assert (bsp_dir / "minimap_2d.png").stat().st_size > 1000
        assert (bsp_dir / "bsp_preview.glb").stat().st_size > 5000
        assert (bsp_dir / "bsp_lightmap_atlas.png").stat().st_size > 1000

    mp4_out = tmp_path / "export_test.mp4"
    exp = subprocess.run(
        [str(FABER_THEATER_EXE), "--export-test-mp4", str(match_dir / "match.ftheater"), "--out", str(mp4_out)],
        capture_output=True,
        text=True,
        timeout=60,
    )
    assert exp.returncode == 0, exp.stderr
    exp_json = json.loads(exp.stdout.strip().splitlines()[-1])
    assert exp_json["ok"] is True
    data = mp4_out.read_bytes()
    assert len(data) > 1024 and data[4:8] == b"ftyp"
