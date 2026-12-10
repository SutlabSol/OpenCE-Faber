"""Clean-room asset & provenance verification for FaberCE v3.1.0+."""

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
    assert prov["version"] == "3.1.0"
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
    mm = ROOT / "port/assets/menus/ce/shell/main_menu"
    assert (mm / "halo_logo__0.png").is_file()
    placeholders = [
        "multiplayer_type_select/mp_options__0.png",
        "multiplayer_type_select/mp_options__1.png",
        "settings_select/multiplayer_setup/playlist_edit/gametype_options__0.png",
        "settings_select/multiplayer_setup/playlist_edit/gametype_options__3.png",
        "settings_select/multiplayer_setup/playlist_edit/gametype_options__4.png",
        "settings_select/multiplayer_setup/playlist_edit/gametype_options__6.png",
        "settings_select/multiplayer_setup/playlist_edit/gametype_options__7.png",
        "settings_select/player_setup/player_profile_edit/profile_options__1.png",
        "settings_select/player_setup/player_profile_edit/profile_options__3.png",
        "settings_select/player_setup/player_profile_edit/profile_options__4.png",
        "settings_select/player_setup/player_profile_edit/profile_options__5.png",
        "settings_select/player_setup/player_profile_edit/profile_options__6.png",
        "settings_select/player_setup/player_profile_edit/profile_options__8.png",
    ]
    for rel in placeholders:
        p = mm / rel
        assert p.is_file(), f"Missing menu placeholder {p}"
        w, h = _png_dims(p)
        assert w > 0 and h > 0


def test_medals_skulls_and_procedural_sounds() -> None:
    assert len(list((ROOT / "port/assets/medals").glob("*.png"))) >= 38
    assert len(list((ROOT / "port/assets/skulls").glob("*.png"))) >= 45
    for wav in ("grunt_birthday_party.wav", "skull_sfx1.wav", "skull_sfx2.wav", "skull_sfx3.wav"):
        raw = (ROOT / "port/assets/sounds" / wav).read_bytes()
        assert raw[:4] == b"RIFF" and raw[8:12] == b"WAVE", f"Invalid WAV: {wav}"


def test_procedural_markers_synced_and_compact() -> None:
    for d in (
        ROOT / "Faber_data/cached_tags/markers",
        ROOT / "port/forge/assets/cached_tags/markers",
    ):
        files = sorted(d.glob("*.ftag"))
        assert len(files) == 17, f"Expected 17 markers in {d}, got {len(files)}"
        for f in files:
            raw = f.read_bytes()
            assert raw[:4] == b"FTAG", f"Missing FTAG header in {f}"
            assert f.stat().st_size < 65536, f"Suspicious oversized .ftag (not procedural?): {f}"


def test_faber_logo_main_menu_only_guard() -> None:
    src = (ROOT / "port/linux/game/menu_functions.c").read_text(encoding="utf-8", errors="ignore")
    assert "on_root_main_menu" in src, "Top-right FABER badge must be gated to root main_menu"
