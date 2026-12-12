"""Milestone 2 regression tests: Season 2 cosmetics (196 emblems, np_157..180,
16 custom metallic visor styles, FaberOnlineLite.dll v4.2.0 sync, SemVer 3.5.0).
"""
import hashlib
import re
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

EXPECTED_LITE_DLL_SIZE = 675328
EXPECTED_LITE_DLL_SHA256 = "90C6C100849FC02A6432ACB7E048B54A196868116119CA08F4354320DA235FF3"

S2_EMBLEM_NAMES = [
    "Spartan Visor", "Energy Blade", "Orbital Ring", "Drop Pod",
    "Warthog Wheel", "Plasma Core", "Biohazard", "Radiation",
    "Crosshairs", "Flaming Skull", "Valkyrie Helm", "Twin Axes",
    "Phoenix Rising", "Cobra Strike", "Bear Claw", "Hornet",
    "Spartan Spear", "Killstreak Star", "Flag Runner", "Crown Skull",
    "Forerunner Glyph", "Sentinel Beam", "Flood Spore", "Aegis Gate",
    "Slipspace Portal", "Supernova", "Tactical Compass", "Winged Chevron",
    "Iron Fist", "Manta", "Juggernaut", "Reclaimer Crest",
]

EXPECTED_VISOR_STYLES = [
    (0, "Standard Gold", 250, 204, 21, 133, 77, 14, 5),
    (1, "UNSC Chrome", 226, 232, 240, 71, 85, 105, 0),
    (2, "Field Olive", 132, 169, 108, 54, 77, 41, 13),
    (3, "Cobalt MK-V", 59, 130, 246, 30, 58, 138, 10),
    (4, "Midnight Obsidian", 71, 85, 105, 9, 13, 22, 1),
    (5, "Crimson Stalker", 239, 68, 68, 127, 29, 29, 2),
    (6, "Emerald Cartographer", 34, 197, 94, 20, 83, 45, 6),
    (7, "Slipspace Cyan", 34, 211, 238, 14, 116, 144, 9),
    (8, "Covenant Violet", 168, 85, 247, 76, 29, 149, 8),
    (9, "Blood Gulch Copper", 251, 146, 60, 124, 45, 18, 14),
    (10, "Arctic Platinum", 248, 250, 252, 100, 116, 139, 0),
    (11, "Flood Necrotic", 163, 230, 53, 54, 83, 20, 13),
    (12, "Cortana Hologram", 96, 165, 250, 29, 78, 216, 3),
    (13, "Solar Flare", 253, 224, 71, 234, 88, 12, 5),
    (14, "Forerunner Hardlight", 103, 232, 249, 99, 102, 241, 9),
    (15, "Mythic Prism", 244, 114, 182, 56, 189, 248, 7),
]


def _read(rel: str) -> str:
    return (ROOT / rel).read_text(encoding="utf-8")


def test_lite_sdk_v420_shim_and_dll():
    sdk_h = _read("port/faberlite_sdk/faber_lite_loader.h")
    sdk_c = _read("port/faberlite_sdk/faber_lite_loader.c")
    assert "FABER_LITE_ABI_VERSION 1U" in sdk_h
    assert "fl_loader_get_extra_cosmetic(" in sdk_h
    assert "faber_lite_get_extra_cosmetic" in sdk_c

    dll_path = ROOT / "port/faberlite_sdk/bin/x86/FaberOnlineLite.dll"
    raw = dll_path.read_bytes()
    assert len(raw) == EXPECTED_LITE_DLL_SIZE
    assert hashlib.sha256(raw).hexdigest().upper() == EXPECTED_LITE_DLL_SHA256
    assert b"faber_lite_query_api" in raw
    assert b"faber_lite_get_extra_cosmetic" in raw

    staged = ROOT / "build/windows/FaberOnlineLite.dll"
    if staged.is_file():
        assert staged.read_bytes() == raw

    zip_path = ROOT / "dist/FaberCE-windows-release.zip"
    if zip_path.is_file():
        with zipfile.ZipFile(zip_path, "r") as zf:
            names = zf.namelist()
            dll_entries = [n for n in names if n.endswith("FaberOnlineLite.dll")]
            assert len(dll_entries) == 1
            assert zf.read(dll_entries[0]) == raw
            assert not any(n.endswith(".fnp") for n in names), "No .fnp files may be packaged"
            assert not any("/nameplates/" in n and n.endswith(".png") for n in names), "No nameplate PNGs may be packaged"


def test_196_emblems_and_s2_nameplates():
    ff_h = _read("port/linux/include/halo_firefight.h")
    assert "#define FIREFIGHT_EMBLEM_FOREGROUND_COUNT 196" in ff_h
    assert "#define FIREFIGHT_EMBLEM_S2_START 164" in ff_h
    assert "#define FIREFIGHT_NAMEPLATE_MAX_ID 511" in ff_h

    hud_c = _read("port/linux/game/firefight_hud.c")
    assert "NUMBEROF(mcc_emblem_fg)" in hud_c
    assert "firefight_draw_visor_accent_strip(" in hud_c

    mf_c = _read("port/linux/game/menu_functions.c")
    m_fg = re.search(r"g_emblem_fg_names\[FIREFIGHT_EMBLEM_FOREGROUND_COUNT\]\s*=\s*\{(.*?)\};", mf_c, re.S)
    assert m_fg
    fg_names = re.findall(r'L"([^"]+)"', m_fg.group(1))
    assert len(fg_names) == 196
    assert fg_names[164:196] == S2_EMBLEM_NAMES
    assert 'L"ALL (196)"' in mf_c
    assert 'L"SEASON 2 (32)"' in mf_c
    assert 'L"ENTER / CLICK TO BROWSE 196 EMBLEMS"' in mf_c

    soc_c = _read("port/linux/game/faber_social.c")
    assert "PIN(v, 0, FIREFIGHT_NAMEPLATE_MAX_ID)" in soc_c


def test_16_visor_styles_sync_preservation_and_renderer():
    armor_h = _read("port/linux/include/faber_armor.h")
    armor_c = _read("port/linux/game/faber_armor.c")
    stats_c = _read("port/linux/game/firefight_stats.c")
    soc_c = _read("port/linux/game/faber_social.c")
    ro_c = _read("source/render/render_objects.c")
    mc_c = _read("port/linux/game/menu_chief.c")
    mdl_c = _read("source/rasterizer/xbox/rasterizer_xbox_models.c")
    ge_c = _read("source/game/game_engine.c")

    assert "#define FABER_VISOR_STYLE_COUNT 16" in armor_h
    assert "byte visor_style;" in armor_h

    for vs_id, name, hr, hg, hb, lr, lg, lb, fb in EXPECTED_VISOR_STYLES:
        pat = (
            rf"\{{\s*{vs_id}\s*,\s*\"{re.escape(name)}\"\s*,\s*"
            rf"{hr}\s*,\s*{hg}\s*,\s*{hb}\s*,\s*{lr}\s*,\s*{lg}\s*,\s*{lb}\s*,\s*{fb}\s*\}}"
        )
        assert re.search(pat, armor_c), f"Missing/mismatched k_visor_styles[{vs_id}] ({name})"

    assert "VISOR_STYLE:" in stats_c
    assert "write_suite_cosmetics_preserving_visor(" in stats_c
    assert 'fl_loader_get_extra_cosmetic("visor_style"' in stats_c
    assert 'FaberOnline/cosmetics.txt' in stats_c

    assert '"visor_style"' in soc_c
    assert "faber_armor_visor_render_begin_object(" in ro_c
    assert "faber_armor_visor_render_begin(" in mc_c
    assert "faber_armor_visor_shader_tint(" in mdl_c
    assert "D3DRS_PSRGBINPUTS2" in mdl_c
    assert "firefight_draw_visor_accent_strip(" in ge_c
