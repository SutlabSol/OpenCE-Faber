"""Milestone 2, 2B & Season 3 regression tests: Season 2 cosmetics (196 emblems, np_157..180,
16 custom metallic visor styles, 16 Mythic Armor Effects), Season 3 Weapon/Armor Skins + shader pass,
opt-out toggles, FaberOnlineLite.dll v5.7.3 sync, SemVer checked dynamically.
"""
import hashlib
import os
import re
import shutil
import subprocess
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

EXPECTED_LITE_DLL_SIZE = 694272
EXPECTED_LITE_DLL_SHA256 = "7FCAA7F59885AA3991940C9F9641342B23C8D9113030191BC3FD4C7929D3407A"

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
    assert len(raw) >= 500_000
    fo_dll = ROOT.parent.parent / "FaberOnline/FaberOnline - Testing/build/windows/FaberOnlineLite.dll"
    if fo_dll.is_file():
        assert hashlib.sha256(raw).hexdigest().upper() == hashlib.sha256(fo_dll.read_bytes()).hexdigest().upper()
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


def test_milestone2b_mythic_armor_fx_and_opt_outs():
    cfg_c = _read("port/linux/src/port_config.c")
    assert '"display.custom_visors"' in cfg_c and '"HALO_COSMETICS_VISORS"' in cfg_c
    assert '"display.armor_effects"' in cfg_c and '"HALO_COSMETICS_ARMOR_FX"' in cfg_c

    ff_h = _read("port/linux/include/halo_firefight.h")
    for tok in (
        "firefight_hud_draw_armor_fx(",
        "firefight_stats_get_visor_style(",
        "firefight_stats_get_armor_fx(",
        "firefight_stats_visors_enabled(",
        "firefight_stats_armor_fx_enabled(",
    ):
        assert tok in ff_h, f"Missing {tok} in halo_firefight.h"

    stats_c = _read("port/linux/game/firefight_stats.c")
    for tok in (
        "FX_ID:",
        "VISOR_ENABLED:",
        "FX_ENABLED:",
        'fl_loader_get_extra_cosmetic("armor_fx"',
        'fl_loader_get_extra_cosmetic("visor_enabled"',
        'fl_loader_get_extra_cosmetic("armor_fx_enabled"',
        "firefight_stats_visors_enabled(",
        "firefight_stats_armor_fx_enabled(",
    ):
        assert tok in stats_c, f"Missing {tok} in firefight_stats.c"

    armor_c = _read("port/linux/game/faber_armor.c")
    assert "firefight_stats_visors_enabled()" in armor_c
    assert "faber_armor_get_peer_armor_fx(" in armor_c

    hud_c = _read("port/linux/game/firefight_hud.c")
    src_hud_c = _read("source/interface/hud.c")
    assert "k_ff_armor_fx_specs[16]" in hud_c
    assert "ff_get_armor_fx_glow_bitmap(" in hud_c
    assert "firefight_hud_draw_armor_fx(" in hud_c
    assert "dist < 0.45f || dist > 45.0f" in hud_c
    assert "collision_test_line(" in hud_c
    assert "firefight_stats_visors_enabled()" in hud_c
    assert "firefight_stats_armor_fx_enabled()" in hud_c
    assert "if (!cinematic_in_progress())" in src_hud_c
    assert "firefight_hud_draw_armor_fx();" in src_hud_c

    expected_fx = [
        (0, 0, "_ff_fx_none", 100, 116, 139, 30, 41, 59),
        (1, 1, "_ff_fx_aura", 56, 189, 248, 3, 105, 161),
        (2, 2, "_ff_fx_mist", 186, 230, 253, 2, 132, 199),
        (3, 1, "_ff_fx_sparks", 250, 204, 21, 180, 83, 9),
        (4, 2, "_ff_fx_flame", 168, 85, 247, 76, 29, 149),
        (5, 1, "_ff_fx_ring", 34, 197, 94, 20, 83, 45),
        (6, 1, "_ff_fx_sparks", 251, 146, 60, 154, 52, 18),
        (7, 3, "_ff_fx_mist", 224, 242, 254, 14, 165, 233),
        (8, 1, "_ff_fx_spore", 163, 230, 53, 54, 83, 20),
        (9, 2, "_ff_fx_confetti", 244, 114, 182, 253, 224, 71),
        (10, 2, "_ff_fx_flame", 251, 146, 60, 220, 38, 38),
        (11, 2, "_ff_fx_ring", 103, 232, 249, 37, 99, 235),
        (12, 1, "_ff_fx_lightning", 56, 189, 248, 99, 102, 241),
        (13, 2, "_ff_fx_flame", 96, 165, 250, 29, 78, 216),
        (14, 2, "_ff_fx_ring", 103, 232, 249, 129, 140, 248),
        (15, 3, "_ff_fx_lightning", 244, 114, 182, 56, 189, 248),
    ]
    for _idx, anchor, style, hr, hg, hb, lr, lg, lb in expected_fx:
        pat = rf"\{{\s*{anchor}\s*,\s*{style}\s*,\s*{hr}\s*,\s*{hg}\s*,\s*{hb}\s*,\s*{lr}\s*,\s*{lg}\s*,\s*{lb}\s*\}}"
        assert re.search(pat, hud_c), f"Missing/mismatched k_ff_armor_fx_specs[{_idx}]"


def test_season3_weapon_and_armor_skins_sync_and_shader():
    cfg_c = _read("port/linux/src/port_config.c")
    assert '"display.weapon_skins"' in cfg_c and '"HALO_COSMETICS_WSKINS"' in cfg_c
    assert '"display.armor_skins"' in cfg_c and '"HALO_COSMETICS_ASKINS"' in cfg_c

    ff_h = _read("port/linux/include/halo_firefight.h")
    for tok in (
        "firefight_stats_get_weapon_skin(",
        "firefight_stats_get_armor_skin(",
        "firefight_stats_weapon_skins_enabled(",
        "firefight_stats_armor_skins_enabled(",
        "firefight_cosmetics_set_fp_hands_draw(",
        "firefight_cosmetics_apply_model_skin(",
    ):
        assert tok in ff_h, f"Missing {tok} in halo_firefight.h"

    stats_c = _read("port/linux/game/firefight_stats.c")
    for tok in (
        "WSKIN_ID:",
        "ASKIN_ID:",
        "WSKIN_ENABLED:",
        "ASKIN_ENABLED:",
        'fl_loader_get_extra_cosmetic("weapon_skin"',
        'fl_loader_get_extra_cosmetic("armor_skin"',
        'fl_loader_get_extra_cosmetic("weapon_skins_enabled"',
        'fl_loader_get_extra_cosmetic("armor_skins_enabled"',
        "firefight_stats_get_weapon_skin(",
        "firefight_stats_get_armor_skin(",
        "firefight_stats_weapon_skins_enabled(",
        "firefight_stats_armor_skins_enabled(",
    ):
        assert tok in stats_c, f"Missing {tok} in firefight_stats.c"

    hud_c = _read("port/linux/game/firefight_hud.c")
    for tok in (
        "k_ff_visor_specs[16]",
        "k_ff_weapon_skins[16]",
        "k_ff_armor_skins[16]",
        "ff_clamp01(",
        "firefight_cosmetics_set_fp_hands_draw(",
        "firefight_cosmetics_apply_model_skin(",
    ):
        assert tok in hud_c, f"Missing {tok} in firefight_hud.c"

    fp_c = _read("source/interface/first_person_weapons.c")
    assert "firefight_cosmetics_set_fp_hands_draw(TRUE)" in fp_c
    assert "firefight_cosmetics_set_fp_hands_draw(FALSE)" in fp_c

    mdl_c = _read("source/rasterizer/xbox/rasterizer_xbox_models.c")
    assert "firefight_cosmetics_apply_model_skin(" in mdl_c

    eng_h = _read("port/forge/include/forge_engine.h")
    assert "#define FORGE_NETWORK_VERSION 0x4631" in eng_h
    from faberce_bump import read_forge_version
    assert f'#define FORGE_VERSION_STRING "{read_forge_version()}"' in eng_h


def test_lite_dll_v510_32bit_probe(tmp_path):
    clang = shutil.which("clang") or (
        r"C:\Program Files\LLVM\bin\clang.exe"
        if Path(r"C:\Program Files\LLVM\bin\clang.exe").is_file()
        else None
    )
    assert clang is not None, "clang compiler not found for 32-bit Lite probe"

    dll_src = ROOT / "build/windows/FaberOnlineLite.dll"
    if not dll_src.is_file():
        dll_src = ROOT / "port/faberlite_sdk/bin/x86/FaberOnlineLite.dll"
    assert dll_src.is_file()

    shutil.copy2(dll_src, tmp_path / "FaberOnlineLite.dll")
    cos_file = tmp_path / "cosmetics.txt"
    cos_file.write_text(
        "VISOR_STYLE:7\n"
        "FX_ID:13\n"
        "WSKIN_ID:11\n"
        "ASKIN_ID:14\n"
        "VISOR_ENABLED:1\n"
        "FX_ENABLED:1\n"
        "WSKIN_ENABLED:1\n"
        "ASKIN_ENABLED:0\n",
        encoding="utf-8",
    )

    probe_c = r"""
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include "faber_lite_loader.h"

static void on_toast(const char *msg) { (void)msg; }
static void on_cos(void) {}

int main(void) {
    HMODULE h = LoadLibraryA("FaberOnlineLite.dll");
    if (!h) return 10;
    fl_query_api_fn q = (fl_query_api_fn)GetProcAddress(h, "faber_lite_query_api");
    if (!q) return 11;
    const struct fl_api_v1 *api = q(FABER_LITE_ABI_VERSION);
    if (!api || api->abi_version != 1U) return 12;
    if (!api->runtime_version || api->runtime_version[0] < '5') {
        fprintf(stderr, "unexpected runtime_version: %s\n", api->runtime_version ? api->runtime_version : "<null>");
        return 13;
    }
    FreeLibrary(h);

    struct fl_host_callbacks cb = { on_toast, on_cos };
    if (!fl_loader_init(&cb, "faberce", "3.0.0")) return 14;
    if (!fl_loader_is_ready()) return 15;

    const char *keys[] = {
        "visor_style", "armor_fx", "weapon_skin", "armor_skin",
        "visor_enabled", "armor_fx_enabled", "weapon_skins_enabled", "armor_skins_enabled"
    };
    const char *expect[] = { "7", "13", "11", "14", "1", "1", "1", "0" };
    for (int i = 0; i < 8; i++) {
        char buf[64] = "";
        if (!fl_loader_get_extra_cosmetic(keys[i], buf, sizeof(buf))) {
            fprintf(stderr, "missing key %s\n", keys[i]);
            fl_loader_shutdown();
            return 20 + i;
        }
        if (strcmp(buf, expect[i]) != 0) {
            fprintf(stderr, "mismatch %s: got=%s expect=%s\n", keys[i], buf, expect[i]);
            fl_loader_shutdown();
            return 30 + i;
        }
    }
    fl_loader_shutdown();
    return 0;
}
"""
    src_probe = tmp_path / "probe_lite.c"
    exe_probe = tmp_path / "probe_lite.exe"
    src_probe.write_text(probe_c, encoding="utf-8")

    sdk_dir = ROOT / "port/faberlite_sdk"
    cmd = [
        clang,
        "--target=i686-pc-windows-msvc",
        "-O1",
        f"-I{sdk_dir}",
        str(src_probe),
        str(sdk_dir / "faber_lite_loader.c"),
        "-o",
        str(exe_probe),
    ]
    comp = subprocess.run(cmd, capture_output=True, text=True)
    assert comp.returncode == 0, f"clang probe failed:\n{comp.stdout}\n{comp.stderr}"

    env = os.environ.copy()
    env["LOCALAPPDATA"] = str(tmp_path)
    env["HALO_FABER_COSMETICS_FILE"] = str(cos_file)
    env.pop("HALO_FABERLIVE_OVERLAY", None)
    run = subprocess.run([str(exe_probe)], cwd=str(tmp_path), env=env, capture_output=True, text=True)
    assert run.returncode == 0, f"probe failed rc={run.returncode}:\n{run.stdout}\n{run.stderr}"

