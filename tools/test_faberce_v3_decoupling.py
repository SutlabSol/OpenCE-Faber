"""FaberCE v3.0.0 standalone decoupling, Lite SDK, SharedForge dual-path,
and compiled C auto-migrator behavioral unit tests."""

import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
FABER_SUITE = Path(r"C:\Users\LeviB\Projects\FaberSuite")


def _read(rel: str) -> str:
    return (ROOT / rel).read_text(encoding="utf-8")


def _find_clang() -> str | None:
    return shutil.which("clang") or (
        r"C:\Program Files\LLVM\bin\clang.exe"
        if Path(r"C:\Program Files\LLVM\bin\clang.exe").is_file()
        else None
    )


def test_frozen_lite_sdk_matches_fabersuite_verbatim():
    if not (FABER_SUITE / "port/faberlite_sdk").is_dir():
        pytest.skip("FaberSuite reference repo not present alongside workspace")
    for fname in ("faber_lite_loader.h", "faber_lite_loader.c"):
        src = (FABER_SUITE / "port/faberlite_sdk" / fname).read_bytes()
        dst = (ROOT / "port/faberlite_sdk" / fname).read_bytes()
        assert src == dst, f"Frozen SDK drift detected in {fname}"


def test_strict_exclusions_and_preserved_v230_features():
    for rel in (
        "port/forge/src/forge_hooks.c",
        "port/forge/src/forge_runtime_tags.c",
        "port/linux/game/launchpad_mode.c",
        "port/linux/src/launchpad_pre.c",
        "port/linux/game/menu_functions.c",
    ):
        txt = _read(rel)
        assert "forge_item_map_studio" not in txt, f"OpenForge handoff left in {rel}"
        assert "handoff.txt" not in txt, f"handoff.txt left in {rel}"
        assert "exit(42)" not in txt, f"exit(42) left in {rel}"

    assert not (ROOT / "port/windows/src/win32_webview.c").exists()

    # Preserved v2.28-v2.30.0 features and .yelo support
    for rel in (
        "port/forge/src/forge_xbox_pack.c",
        "port/linux/game/ui_live_editor.c",
        "port/linux/game/faber_credits.c",
        "port/linux/game/yelo_maps.c",
        "port/linux/game/spv3_coop.c",
        "port/linux/game/ce_lua.c",
    ):
        assert (ROOT / rel).is_file(), f"Missing preserved module {rel}"

    wb_py = _read("tools/windows_build.py")
    assert "np_*.fnp" not in wb_py
    assert "nameplates" in wb_py  # only stale cleanup / comment, not copying np_*.fnp

    net_c = _read("port/forge/src/forge_network.c")
    assert '"!FP:%s"' in net_c
    assert '"!FP:"' in net_c

    hooks_c = _read("port/forge/src/forge_hooks.c")
    assert "*(int16_t const *)(hdr + 0x60) == 0" in hooks_c
    assert r'"d:\\custom_maps\\%s.map"' in hooks_c


def test_xbox_files_standalone_precedence_and_binary_io():
    xf_c = _read("port/linux/src/xbox_files.c")
    p_env = xf_c.index("if (*environment && has_xbox_ui_map(environment))")
    p_exe = xf_c.index("else if (executable_directory[0] && has_xbox_ui_map(executable_directory))")
    p_dot = xf_c.index('else if (has_xbox_ui_map("."))')
    p_gm = xf_c.index('else if (has_xbox_ui_map("GAME MAPS"))')
    assert p_env < p_exe < p_dot < p_gm, "Standalone map precedence broken in xbox_files.c"
    assert "O_BINARY" in xf_c


def test_faber_migrator_c_unit(tmp_path):
    clang = _find_clang()
    assert clang is not None, "clang compiler not found for faber_migrator unit test"

    harness = r"""
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include "faber_migrator.h"

static void write_file(const char *p, const char *txt) {
    FILE *f = fopen(p, "wb");
    if (!f) exit(90);
    fwrite(txt, 1, strlen(txt), f);
    fclose(f);
}

static int file_has(const char *p, const char *expected) {
    FILE *f = fopen(p, "rb");
    char buf[4096];
    size_t n;
    if (!f) return 0;
    n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    buf[n] = '\0';
    return strcmp(buf, expected) == 0;
}

static int file_exists(const char *p) {
    DWORD a = GetFileAttributesA(p);
    return (a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY)) ? 1 : 0;
}

int main(int argc, char **argv) {
    char p[1024], p2[1024], summary[256];
    const char *case1, *case2, *case3;
    if (argc < 4) return 1;
    case1 = argv[1];
    case2 = argv[2];
    case3 = argv[3];

    /* 1. Fresh directory -> sets layout_version.txt = 2 */
    if (!faber_migrator_run(case1, summary, sizeof(summary))) return 10;
    snprintf(p, sizeof(p), "%s\\Faber_data\\layout_version.txt", case1);
    if (!file_has(p, "2\n")) return 11;

    /* 2. Legacy OpenCE Forge/ + forge_maps/ + cosmetics/packs/*.ofpack + collisions + protected */
    if (!faber_migrator_run(case2, summary, sizeof(summary))) return 20;
    snprintf(p, sizeof(p), "%s\\Faber_data\\layout_version.txt", case2);
    if (!file_has(p, "2\n")) return 21;
    snprintf(p, sizeof(p), "%s\\Faber_data\\moved.txt", case2);
    if (!file_has(p, "from-legacy-only")) return 22;
    snprintf(p, sizeof(p), "%s\\Faber_data\\same.txt", case2);
    if (!file_has(p, "identical-content")) return 23;
    snprintf(p, sizeof(p), "%s\\OpenCE Forge\\same.txt", case2);
    if (file_exists(p)) return 24; /* identical duplicate deduplicated */
    snprintf(p, sizeof(p), "%s\\Faber_data\\diff.txt", case2);
    if (!file_has(p, "new-data")) return 25; /* target preserved */
    snprintf(p, sizeof(p), "%s\\Faber_data\\diff.txt.pre_v2.bak", case2);
    if (!file_has(p, "old-legacy-data")) return 26; /* collision backed up */
    snprintf(p, sizeof(p), "%s\\Faber_data\\forge_maps\\arena.txt", case2);
    if (!file_has(p, "arena-map")) return 27;
    snprintf(p, sizeof(p), "%s\\Faber_data\\packs\\test_pack.ofpack", case2);
    if (!file_has(p, "OFPK_BYTES")) return 28;
    /* Protected files remain untouched */
    snprintf(p, sizeof(p), "%s\\config.toml", case2);
    if (!file_has(p, "keep = true\n")) return 29;
    snprintf(p, sizeof(p), "%s\\maps\\bloodgulch.map", case2);
    if (!file_has(p, "stock-map")) return 30;
    snprintf(p, sizeof(p), "%s\\saves\\profile.bin", case2);
    if (!file_has(p, "save-bytes")) return 31;
    /* Log contains audit entries */
    snprintf(p, sizeof(p), "%s\\Faber_data\\migration_v2.log", case2);
    {
        FILE *lf = fopen(p, "rb");
        char logbuf[4096];
        size_t ln;
        if (!lf) return 32;
        ln = fread(logbuf, 1, sizeof(logbuf) - 1, lf);
        fclose(lf);
        logbuf[ln] = '\0';
        if (!strstr(logbuf, "MOVE ") || !strstr(logbuf, "DEDUP ") ||
            !strstr(logbuf, "BACKUP_COLLISION ") || !strstr(logbuf, "DONE schema 1 -> 2"))
            return 33;
    }

    /* 3. Idempotent second run */
    snprintf(p2, sizeof(p2), "%s\\OpenCE Forge", case2);
    CreateDirectoryA(p2, NULL);
    snprintf(p, sizeof(p), "%s\\should_not_run.txt", p2);
    write_file(p, "unmigrated");
    if (!faber_migrator_run(case2, summary, sizeof(summary))) return 40;
    if (!file_exists(p)) return 41; /* skipped when layout_version.txt == 2 */

    /* 4. Protected external HALO_DATA_ROOT must NEVER be modified */
    SetEnvironmentVariableA("HALO_DATA_ROOT", case3);
    if (!faber_migrator_run(case3, summary, sizeof(summary))) return 50;
    snprintf(p, sizeof(p), "%s\\Faber_data\\layout_version.txt", case3);
    if (file_exists(p)) return 51;

    return 0;
}
"""
    src_test = tmp_path / "test_migrator.c"
    exe_test = tmp_path / "test_migrator.exe"
    src_test.write_text(harness, encoding="utf-8")

    mig_c = ROOT / "port/linux/src/faber_migrator.c"
    mig_inc = ROOT / "port/linux/src"
    cmd = [
        clang,
        "--target=i686-pc-windows-msvc",
        "-O1",
        f"-I{mig_inc}",
        str(src_test),
        str(mig_c),
        "-o",
        str(exe_test),
    ]
    res = subprocess.run(cmd, capture_output=True, text=True)
    assert res.returncode == 0, f"clang failed:\n{res.stdout}\n{res.stderr}"

    case1 = tmp_path / "fresh"
    case2 = tmp_path / "legacy"
    case3 = tmp_path / "external_data"
    case1.mkdir()
    case2.mkdir()
    case3.mkdir()

    # Build legacy tree
    (case2 / "OpenCE Forge").mkdir()
    (case2 / "OpenCE Forge/moved.txt").write_text("from-legacy-only", encoding="utf-8")
    (case2 / "OpenCE Forge/same.txt").write_text("identical-content", encoding="utf-8")
    (case2 / "OpenCE Forge/diff.txt").write_text("old-legacy-data", encoding="utf-8")

    (case2 / "Faber_data/cosmetics/packs").mkdir(parents=True)
    (case2 / "Faber_data/same.txt").write_text("identical-content", encoding="utf-8")
    (case2 / "Faber_data/diff.txt").write_text("new-data", encoding="utf-8")
    (case2 / "Faber_data/cosmetics/packs/test_pack.ofpack").write_text("OFPK_BYTES", encoding="utf-8")

    (case2 / "forge_maps").mkdir()
    (case2 / "forge_maps/arena.txt").write_text("arena-map", encoding="utf-8")

    (case2 / "maps").mkdir()
    (case2 / "maps/bloodgulch.map").write_text("stock-map", encoding="utf-8")
    (case2 / "saves").mkdir()
    (case2 / "saves/profile.bin").write_text("save-bytes", encoding="utf-8")
    (case2 / "config.toml").write_bytes(b"keep = true\n")

    (case3 / "maps").mkdir()
    (case3 / "maps/ui.map").write_text("ui", encoding="utf-8")

    run_res = subprocess.run(
        [str(exe_test), str(case1), str(case2), str(case3)],
        capture_output=True,
        text=True,
    )
    assert run_res.returncode == 0, (
        f"faber_migrator test failed with rc={run_res.returncode}: "
        f"stdout={run_res.stdout} stderr={run_res.stderr}"
    )


def test_v301_centralized_lite_cosmetics_and_dll_v320():
    # 1. No legacy embedded nameplate blobs in mcc_emblem_nameplate_data.h, while emblem masks remain
    emb_h = _read("port/linux/game/mcc_emblem_nameplate_data.h")
    for gone in ("mcc_nameplate_art", "mcc_extra_nameplate_art", "mcc_weapon_mask"):
        assert gone not in emb_h, f"Legacy blob symbol {gone} still present in mcc_emblem_nameplate_data.h"
    for keep in ("mcc_emblem_fg[164]", "mcc_emblem_bg[16]"):
        assert keep in emb_h, f"Missing offline emblem fallback {keep} in mcc_emblem_nameplate_data.h"

    # 2. firefight_hud.c routes strictly via HALO_FABER_COSMETICS_DIR / fl_loader_* with zero legacy .fnp/blob fallback
    hud_c = _read("port/linux/game/firefight_hud.c")
    for gone in (
        "ff_load_external_fnp",
        "mcc_nameplate_art",
        "mcc_extra_nameplate_art",
        "mcc_weapon_mask",
        "Faber_data/cosmetics/nameplates",
        ".fnp",
    ):
        assert gone not in hud_c, f"Legacy nameplate loader/fallback {gone} left in firefight_hud.c"
    for tok in (
        "HALO_FABER_COSMETICS_DIR",
        "%s/nameplates/np_%02d.png",
        "%s/np_%02d.png",
        "fl_loader_get_cosmetic_png",
        "fl_loader_get_emblem_atlases",
        "fl_loader_is_hub_managed",
        "firefight_hud_invalidate_cosmetics_cache",
    ):
        assert tok in hud_c, f"Missing centralized cosmetics token {tok} in firefight_hud.c"

    # 3. Live on_cosmetics_updated wiring in sdl_platform.c & firefight_stats.c
    sdl_c = _read("port/linux/src/sdl_platform.c")
    cb_idx = sdl_c.index("fl_host_on_cosmetics_updated_cb")
    cb_end = sdl_c.index("}", cb_idx)
    cb_body = sdl_c[cb_idx:cb_end]
    assert "firefight_stats_on_cosmetics_updated();" in cb_body
    assert "firefight_hud_invalidate_cosmetics_cache();" in cb_body

    stats_c = _read("port/linux/game/firefight_stats.c")
    assert "firefight_stats_on_cosmetics_updated(" in stats_c
    assert "sync_lite_profile_cosmetics(" in stats_c

    # 4. Zero .fnp files under Faber_data/cosmetics/nameplates
    np_dir = ROOT / "Faber_data/cosmetics/nameplates"
    assert not list(np_dir.rglob("*.fnp")) if np_dir.is_dir() else True

    # 5. Bundled FaberOnlineLite.dll is v3.3.0 with faber_lite_query_api export
    dll_path = ROOT / "port/faberlite_sdk/bin/x86/FaberOnlineLite.dll"
    assert dll_path.is_file(), "Missing bundled FaberOnlineLite.dll"
    dll_bytes = dll_path.read_bytes()
    assert b"faber_lite_query_api" in dll_bytes
    assert b"3.3.0" in dll_bytes
    if (FABER_SUITE / "build/windows/FaberOnlineLite.dll").is_file():
        assert dll_bytes == (FABER_SUITE / "build/windows/FaberOnlineLite.dll").read_bytes()
