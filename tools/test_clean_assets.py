"""Clean-room asset & provenance verification for FaberCE v3.3.0+."""

from __future__ import annotations

import json
import struct
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def _png_dims(path: Path) -> tuple[int, int]:
    raw = path.read_bytes()
    assert raw[:8] == b"\x89PNG\r\n\x1a\n", f"Invalid PNG header: {path}"
    w, h = struct.unpack(">II", raw[16:24])
    return w, h


def test_provenance_manifest_valid() -> None:
    prov = json.loads((ROOT / "ASSET_PROVENANCE.json").read_text(encoding="utf-8"))
    from faberce_bump import read_forge_version
    assert prov["version"] == read_forge_version()
    assert len(prov["assets"]) >= 7


def test_zero_fnp_files_or_ripped_emblem_sheets() -> None:
    fnp_files = [
        p for p in ROOT.rglob("*.fnp")
        if "build" not in p.parts and "dist" not in p.parts
    ]
    assert fnp_files == [], f"Legacy .fnp files must not remain: {fnp_files}"
    ripped = list(ROOT.rglob("emblems_halo3_sheet.*")) + list(ROOT.rglob("emblems_halo4_sheet.*"))
    assert ripped == [], f"Legacy Halo 3/4 sheets must not remain: {ripped}"


def test_opence_hires_logo_retained_and_menu_placeholders_present() -> None:
    from PIL import Image

    mm = ROOT / "port/assets/menus/ce/shell/main_menu"
    assert (mm / "halo_logo__0.png").is_file()
    # (rel, crop_w, crop_h, target_cx, target_cy) in 1024x512 (2x) canvas
    placeholders = [
        ("multiplayer_type_select/mp_options__0.png", 614, 488, 290, 204),
        ("multiplayer_type_select/mp_options__1.png", 614, 488, 290, 204),
        ("settings_select/multiplayer_setup/playlist_edit/gametype_options__0.png", 568, 416, 284, 192),
        ("settings_select/multiplayer_setup/playlist_edit/gametype_options__3.png", 568, 416, 284, 192),
        ("settings_select/multiplayer_setup/playlist_edit/gametype_options__4.png", 568, 416, 284, 192),
        ("settings_select/multiplayer_setup/playlist_edit/gametype_options__6.png", 568, 416, 284, 192),
        ("settings_select/multiplayer_setup/playlist_edit/gametype_options__7.png", 568, 416, 284, 192),
        ("settings_select/player_setup/player_profile_edit/profile_options__1.png", 558, 404, 280, 196),
        ("settings_select/player_setup/player_profile_edit/profile_options__3.png", 558, 404, 280, 196),
        ("settings_select/player_setup/player_profile_edit/profile_options__4.png", 558, 404, 280, 196),
        ("settings_select/player_setup/player_profile_edit/profile_options__5.png", 558, 404, 280, 196),
        ("settings_select/player_setup/player_profile_edit/profile_options__6.png", 558, 404, 280, 196),
        ("settings_select/player_setup/player_profile_edit/profile_options__8.png", 558, 404, 280, 196),
    ]
    for rel, crop_w, crop_h, target_cx, target_cy in placeholders:
        p = mm / rel
        assert p.is_file(), f"Missing menu placeholder {p}"
        w, h = _png_dims(p)
        assert (w, h) == (1024, 512), f"Expected 1024x512 hi-res PNG for {rel}, got {(w, h)}"
        with Image.open(p) as im:
            bbox = im.convert("RGBA").getbbox()
        assert bbox is not None, f"Empty image {rel}"
        x0, y0, x1, y1 = bbox
        assert x0 >= 0 and y0 >= 0 and x1 <= crop_w and y1 <= crop_h, (
            f"{rel} artwork bbox {bbox} overflows 1:1 widget crop ({crop_w}x{crop_h})"
        )
        cx = (x0 + x1) / 2.0
        cy = (y0 + y1) / 2.0
        assert abs(cx - target_cx) <= 16.0, f"{rel} off-center X: {cx} vs {target_cx}"
        assert abs(cy - target_cy) <= 20.0, f"{rel} off-center Y: {cy} vs {target_cy}"

    for opt_name in ("option__0.png", "option__1.png"):
        opt_p = ROOT / "port/assets/menus/ce/port/skulls" / opt_name
        assert opt_p.is_file()
        assert _png_dims(opt_p) == (640, 128), f"{opt_name} must keep 640x128 pill dimensions"


def test_medals_skulls_and_procedural_sounds() -> None:
    assert len(list((ROOT / "port/assets/medals").glob("*.png"))) >= 38
    assert len(list((ROOT / "port/assets/skulls").glob("*.png"))) >= 43
    for wav in ("grunt_birthday_party.wav", "skull_sfx1.wav", "skull_sfx2.wav", "skull_sfx3.wav"):
        raw = (ROOT / "port/assets/sounds" / wav).read_bytes()
        assert raw[:4] == b"RIFF" and raw[8:12] == b"WAVE", f"Invalid WAV: {wav}"


def test_custom_markers_synced_and_valid() -> None:
    expected_sizes = {
        "player_spawn.ftag": 86424,
        "spawn_marker.ftag": 86424,
        "firefight_spawn.ftag": 86424,
        "teleporter_origin.ftag": 91672,
        "teleporter_marker.ftag": 91672,
        "teleporter_destination.ftag": 91672,
        "teleporter_shield.ftag": 91672,
        "race_marker.ftag": 572072,
        "race_flag.ftag": 572072,
        "oddball_marker.ftag": 760594,
        "oddball_skull.ftag": 760594,
        "ctf_flag_marker.ftag": 101168,
        "ctf_flag_pole.ftag": 101168,
        "koth_marker.ftag": 1307168,
        "hill_marker.ftag": 1307168,
        "koth_beam.ftag": 1576,
        "spawn_arrow.ftag": 1576,
    }
    d_faber = ROOT / "Faber_data/cached_tags/markers"
    d_forge = ROOT / "port/forge/assets/cached_tags/markers"
    for d in (d_faber, d_forge):
        files = sorted(d.glob("*.ftag"))
        assert len(files) == 17, f"Expected 17 markers in {d}, got {len(files)}"
        for f in files:
            raw = f.read_bytes()
            assert raw[:4] == b"FTAG", f"Missing FTAG header in {f}"
            assert f.name in expected_sizes, f"Unexpected marker file {f.name}"
            assert len(raw) == expected_sizes[f.name], (
                f"{f} size mismatch: expected custom marker ({expected_sizes[f.name]}), got {len(raw)}"
            )
            assert raw == (d_faber / f.name).read_bytes(), f"Marker mismatch between Faber_data and port/forge/assets: {f.name}"
    rt_c = (ROOT / "port/forge/src/forge_runtime_tags.c").read_text(encoding="utf-8", errors="ignore")
    assert "is_legacy_procedural_marker_size(" in rt_c


def test_faber_logo_main_menu_only_guard() -> None:
    src = (ROOT / "port/linux/game/menu_functions.c").read_text(encoding="utf-8", errors="ignore")
    assert 'pc\\\\main_menu\\\\faber_logo' not in src, "Top-right FABER watermark must be removed from main menu"
