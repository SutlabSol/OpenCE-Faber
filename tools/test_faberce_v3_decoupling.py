"""FaberCE v3.0.0 standalone decoupling, Lite SDK, SharedForge dual-path,
and compiled C auto-migrator behavioral unit tests."""

import hashlib
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent


def _resolve_faber_suite() -> Path:
    candidates = [
        ROOT.parent.parent / "FaberOnline" / "FaberOnline - Testing",
        ROOT.parent.parent / "FaberOnline" / "FaberOnline - Main",
        ROOT.parent / "FaberOnline",
        Path(r"C:\Users\LeviB\Projects\FaberSuite"),
    ]
    for cand in candidates:
        if (cand / "port/faberlite_sdk").is_dir():
            return cand
    return candidates[0]


FABER_SUITE = _resolve_faber_suite()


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
        src = (FABER_SUITE / "port/faberlite_sdk" / fname).read_bytes().replace(b"\r\n", b"\n")
        dst = (ROOT / "port/faberlite_sdk" / fname).read_bytes().replace(b"\r\n", b"\n")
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
    assert r'"d:\\custom_maps\\%s.map"' in hooks_c or r'"d:\\custom_maps\\%s%s"' in hooks_c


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

    # 5. Bundled FaberOnlineLite.dll is v5.1.0 with faber_lite_query_api, extra cosmetic & armor exports
    dll_path = ROOT / "port/faberlite_sdk/bin/x86/FaberOnlineLite.dll"
    assert dll_path.is_file(), "Missing bundled FaberOnlineLite.dll"
    dll_bytes = dll_path.read_bytes()
    assert b"faber_lite_query_api" in dll_bytes
    assert b"faber_lite_get_extra_cosmetic" in dll_bytes
    assert b"faber_lite_fetch_lobby_armor" in dll_bytes
    assert b"faber_lite_set_local_armor" in dll_bytes
    assert re.search(rb"[5-9]\.\d+\.\d+", dll_bytes)
    staged_dll = ROOT / "build/windows/FaberOnlineLite.dll"
    if staged_dll.is_file():
        assert dll_bytes == staged_dll.read_bytes()


def test_v311_startup_join_and_lite_dll_v400(tmp_path):
    dll_path = ROOT / "port/faberlite_sdk/bin/x86/FaberOnlineLite.dll"
    fo_dll = ROOT.parent.parent / "FaberOnline/FaberOnline - Testing/build/windows/FaberOnlineLite.dll"
    if fo_dll.is_file():
        assert hashlib.sha256(dll_path.read_bytes()).hexdigest().upper() == hashlib.sha256(fo_dll.read_bytes()).hexdigest().upper()
    else:
        assert dll_path.stat().st_size >= 500_000

    p2p_h = _read("port/linux/src/p2p.h")
    p2p_c = _read("port/linux/src/p2p.c")
    assert "int p2p_join_invite_target_id(const char *text, unsigned char out_id[6]);" in p2p_h
    assert "int p2p_join_invite_target_id(const char *text, unsigned char out_id[6])" in p2p_c

    xnet_c = _read("port/linux/src/xnet.c")
    for tok in (
        "xnet_set_direct_join_target(",
        "xnet_clear_direct_join_target(",
        "xnet_get_direct_join_ip(",
        "xnet_direct_join_target_responded(",
        "posix_resolve_ipv4(",
        "s_direct_join_ip != 0",
        "s_direct_join_port",
    ):
        assert tok in xnet_c, f"Missing direct join token {tok} in xnet.c"

    menu_c = _read("port/linux/game/menu_functions.c")
    for tok in (
        "menu_functions_startup_join_update(",
        "menu_functions_startup_join_draw(",
        'getenv("HALO_JOIN_INVITE")',
        'getenv("HALO_JOIN_ADDR")',
        'config_boolean("network.online")',
        "platform_halo_key_is_down(_key_escape)",
        "p2p_join_invite_target_id(",
        "p2p_join_invite(",
        "xnet_set_direct_join_target(",
        "xnet_clear_direct_join_target(",
        "xnet_direct_join_target_responded()",
        "ui_widget_port_join(",
        "PREVIEW_NAME",
    ):
        assert tok in menu_c, f"Missing startup join token {tok} in menu_functions.c"

    ui_w_c = _read("source/interface/ui_widget.c")
    assert "menu_functions_startup_join_draw();" in ui_w_c

    main_c = _read("source/main/main.c")
    assert "menu_functions_startup_join_update(main_globals.main_menu_scenario_loaded, main_globals.seconds_elapsed);" in main_c

    net_c = _read("port/forge/src/forge_network.c")
    assert '"!FP:%s"' in net_c
    assert '"!FP:"' in net_c

    # Compile and execute the direct-join IP/port/DNS parser extracted verbatim from xnet.c
    clang = _find_clang()
    assert clang is not None, "clang compiler not found for direct join parser unit test"

    m_parse = re.search(
        r"static int parse_ipv4\(const char \*text, const char \*end, unsigned long \*address\)\s*\{.*?\n\}",
        xnet_c,
        re.DOTALL,
    )
    m_set = re.search(
        r"int xnet_set_direct_join_target\(const char \*addr_port\)\s*\{.*?\n\}\s*\n"
        r"void xnet_clear_direct_join_target\(void\)\s*\{.*?\n\}\s*\n"
        r"unsigned long xnet_get_direct_join_ip\(void\)\s*\{.*?\n\}\s*\n"
        r"int xnet_direct_join_target_responded\(void\)\s*\{.*?\n\}",
        xnet_c,
        re.DOTALL,
    )
    assert m_parse and m_set, "Could not slice parse_ipv4 / xnet_set_direct_join_target from xnet.c"

    harness_c = tmp_path / "test_xnet_direct.c"
    exe_test = tmp_path / "test_xnet_direct.exe"
    harness_c.write_text(
        "#include <assert.h>\n"
        "#include <stdio.h>\n"
        "#include <string.h>\n"
        "#ifndef INADDR_BROADCAST\n"
        "#define INADDR_BROADCAST 0xFFFFFFFFUL\n"
        "#endif\n"
        "#define WSAAPI\n"
        "typedef unsigned short u_short;\n"
        "static unsigned long halo_ws_htonl(unsigned long v) {\n"
        "    return ((v & 0xFFUL) << 24) | ((v & 0xFF00UL) << 8) |\n"
        "           ((v & 0xFF0000UL) >> 8) | ((v & 0xFF000000UL) >> 24);\n"
        "}\n"
        "u_short WSAAPI halo_ws_htons(u_short v) {\n"
        "    return (u_short)(((v & 0xFFU) << 8) | ((v & 0xFF00U) >> 8));\n"
        "}\n"
        "static unsigned long posix_resolve_ipv4(const char *host) {\n"
        '    if (host && strcmp(host, "play.example.com") == 0)\n'
        "        return halo_ws_htonl(0xCBD4002AUL); /* 203.212.0.42 */\n"
        "    return 0;\n"
        "}\n"
        "static void platform_log(const char *fmt, ...) { (void)fmt; }\n"
        "static unsigned long s_direct_join_ip = 0;\n"
        "static unsigned short s_direct_join_port = 0;\n"
        "static volatile int s_direct_join_responded = 0;\n"
        + m_parse.group(0)
        + "\n"
        + m_set.group(0)
        + "\n"
        + """
int main(void) {
    assert(xnet_set_direct_join_target("127.0.0.1") == 1);
    assert(xnet_get_direct_join_ip() == halo_ws_htonl(0x7F000001UL));
    assert(s_direct_join_port == 0);
    assert(xnet_direct_join_target_responded() == 0);

    assert(xnet_set_direct_join_target("  192.168.1.50:2302  ") == 1);
    assert(xnet_get_direct_join_ip() == halo_ws_htonl(0xC0A80132UL));
    assert(s_direct_join_port == halo_ws_htons(2302));

    assert(xnet_set_direct_join_target("[10.0.0.5]:3074") == 1);
    assert(xnet_get_direct_join_ip() == halo_ws_htonl(0x0A000005UL));
    assert(s_direct_join_port == halo_ws_htons(3074));

    assert(xnet_set_direct_join_target("play.example.com:3074") == 1);
    assert(xnet_get_direct_join_ip() == halo_ws_htonl(0xCBD4002AUL));
    assert(s_direct_join_port == halo_ws_htons(3074));

    assert(xnet_set_direct_join_target("bad host") == 0);
    assert(xnet_set_direct_join_target("255.255.255.255:2302") == 0);
    assert(xnet_set_direct_join_target("0.0.0.0") == 0);
    assert(xnet_set_direct_join_target("192.168.1.50:0") == 0);
    assert(xnet_set_direct_join_target("192.168.1.50:70000") == 0);
    assert(xnet_set_direct_join_target("halo://join/abcdef") == 0);
    assert(xnet_set_direct_join_target("") == 0);

    xnet_clear_direct_join_target();
    assert(xnet_get_direct_join_ip() == 0);
    assert(xnet_direct_join_target_responded() == 0);
    return 0;
}
""",
        encoding="utf-8",
    )
    res = subprocess.run([clang, "-Wall", "-Wextra", str(harness_c), "-o", str(exe_test)], capture_output=True, text=True)
    assert res.returncode == 0, f"clang failed: {res.stderr}"
    run_res = subprocess.run([str(exe_test)], capture_output=True, text=True)
    assert run_res.returncode == 0, f"direct join parser unit test failed rc={run_res.returncode}"

