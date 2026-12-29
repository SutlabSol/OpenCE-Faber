"""Tests for FaberOnline v5.1.0 Spartan-II vs Sangheili Elite sync, Lite armor exports,
Team vs FFA colors, shared donor extraction, and guest/standalone MP peer biped sync.
"""

from __future__ import annotations

import hashlib
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
EXPECTED_V510_SIZE = 694272
EXPECTED_V510_SHA256 = "7FCAA7F59885AA3991940C9F9641342B23C8D9113030191BC3FD4C7929D3407A"


def _read(rel: str) -> str:
    return (ROOT / rel).read_text(encoding="utf-8")


def _find_clang() -> str | None:
    found = shutil.which("clang")
    if found:
        return found
    candidate = Path(r"C:\Program Files\LLVM\bin\clang.exe")
    return str(candidate) if candidate.is_file() else None


def test_lite_dll_v510_and_sdk_exports_synced() -> None:
    dll_path = ROOT / "port" / "faberlite_sdk" / "bin" / "x86" / "FaberOnlineLite.dll"
    assert dll_path.is_file()
    raw = dll_path.read_bytes()
    assert len(raw) >= 500_000
    digest = hashlib.sha256(raw).hexdigest().upper()
    fo_dll = ROOT.parent.parent / "FaberOnline" / "FaberOnline - Testing" / "build" / "windows" / "FaberOnlineLite.dll"
    if fo_dll.is_file():
        expected_sha = hashlib.sha256(fo_dll.read_bytes()).hexdigest().upper()
        assert digest == expected_sha, "Bundled FaberOnlineLite.dll must match FaberOnline SHA-256"

    hdr = _read("port/faberlite_sdk/faber_lite_loader.h")
    src = _read("port/faberlite_sdk/faber_lite_loader.c")
    assert "#define FABER_LITE_ABI_VERSION 1U" in hdr
    for sym in (
        "fl_fetch_lobby_armor_fn",
        "fl_set_local_armor_fn",
        "fl_loader_fetch_lobby_armor(",
        "fl_loader_set_local_armor(",
    ):
        assert sym in hdr, f"Missing {sym} in faber_lite_loader.h"
    for tok in (
        '"faber_lite_fetch_lobby_armor"',
        '"faber_lite_set_local_armor"',
        "int fl_loader_fetch_lobby_armor(",
        "int fl_loader_set_local_armor(",
    ):
        assert tok in src, f"Missing {tok} in faber_lite_loader.c"


def test_armor_team_colors_shared_extraction_and_mid_session_sync() -> None:
    armor_c = _read("port/linux/game/faber_armor.c")
    assert "boolean team_game = game_engine_has_teams() && !firefight_active();" in armor_c
    assert "if (!team_game)" in armor_c
    assert "out_color_scratch[0] = player_profile_get_rgb_color((long)lo.primary_color);" in armor_c
    assert "out_color_scratch[1] = player_profile_get_rgb_color((long)lo.secondary_color);" in armor_c
    assert "out_color_scratch[2] = player_profile_get_rgb_color((long)lo.visor_color);" in armor_c

    assert 'getenv("HALO_FORGE_SHARED_ROOT")' in armor_c
    assert 'getenv("HALO_DATA_ROOT")' in armor_c
    assert "/cosmetics/elites/extracted_v1.flag" in armor_c
    for donor in ("b40.map", "a30.map", "a50.map", "a10.map", "b30.map", "c40.map"):
        assert donor in armor_c

    load_fn = armor_c[armor_c.index("void faber_armor_load_profile_line("):
                      armor_c.index("size_t faber_armor_append_profile_line(")]
    assert "faber_armor_ensure_xbox_elites_extracted(FALSE);" in load_fn
    assert "resolve_elite_model_outside_render(" in load_fn

    assert "fl_loader_set_local_armor(" in armor_c

    override_idx = armor_c.index("faber_armor_render_override(")
    assert "forge_resolve_engine_tag" not in armor_c[override_idx:]


def test_local_cosmetics_and_main_loop_polling() -> None:
    stats_c = _read("port/linux/game/firefight_stats.c")
    sync_fn = stats_c[stats_c.index("static void sync_lite_profile_cosmetics("):
                      stats_c.index("static void load_profile_records(")]
    assert 'fl_loader_get_extra_cosmetic("armor_line"' in sync_fn
    assert "faber_armor_load_profile_line(" in sync_fn
    # Armor line should be read even when not signed in
    assert sync_fn.index('fl_loader_get_extra_cosmetic("armor_line"') < sync_fn.index("fl_loader_is_signed_in()")

    assert "FaberOnline/cosmetics.txt" in stats_c
    assert "void firefight_stats_poll_cosmetics_live(void)" in stats_c

    main_c = _read("source/main/main.c")
    assert "firefight_stats_poll_cosmetics_live();" in main_c
    assert "faber_social_poll_lobby_armor();" in main_c

    soc_h = _read("port/linux/include/faber_social.h")
    soc_c = _read("port/linux/game/faber_social.c")
    assert "void faber_social_poll_lobby_armor(void);" in soc_h
    assert "lobby_names=%s" in soc_c
    assert "faber_armor_set_peer_cosmetics(" in soc_c
    assert "fl_loader_fetch_lobby_armor(" in soc_c
    assert "parse_lite_lobby_armor_lines(" in soc_c


def test_lite_loader_optional_exports_32bit_c_harness(tmp_path: Path) -> None:
    clang = _find_clang()
    if clang is None:
        pytest.skip("clang compiler not found")

    sdk_dir = ROOT / "port" / "faberlite_sdk"
    dll_c = tmp_path / "mock_lite.c"
    dll_path = tmp_path / "FaberOnlineLite.dll"
    host_c = tmp_path / "host_test.c"
    host_exe = tmp_path / "host_test.exe"

    dll_c.write_text(
        r"""
#include <stdio.h>
#include <string.h>
#include <windows.h>
#include "faber_lite_loader.h"

static char g_last_armor[128] = "1:2:0:10:5:9:1:0:1:0:0:0:0:0";

static int __cdecl api_init(const struct fl_host_callbacks *cb, const char *gid, const char *ver) {
    (void)cb; (void)gid; (void)ver;
    return 1;
}
static void __cdecl api_shutdown(void) {}
static int __cdecl api_signed_in(void) { return 0; }

static const struct fl_api_v1 g_api = {
    FABER_LITE_ABI_VERSION,
    "5.1.0-mock",
    api_init,
    api_shutdown,
    api_signed_in,
    NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL
};

__declspec(dllexport) const struct fl_api_v1 * __cdecl faber_lite_query_api(unsigned int abi) {
    return (abi == FABER_LITE_ABI_VERSION) ? &g_api : NULL;
}

__declspec(dllexport) int __cdecl faber_lite_get_extra_cosmetic(const char *key, char *out_val, size_t cap) {
    if (strcmp(key, "armor_line") == 0) {
        snprintf(out_val, cap, "%s", g_last_armor);
        return 1;
    }
    return 0;
}

__declspec(dllexport) int __cdecl faber_lite_fetch_lobby_armor(const char *csv, char *out_buf, size_t cap) {
    if (!csv || !csv[0]) return 0;
    snprintf(out_buf, cap,
        "PeerOne|ARMOR:1:2:0:2:15:9:1:0:1:0:0:0:0:0|7:13:0:0\n"
        "PeerTwo|ARMOR:0:0:3:13:11:9:3:0:0:0:1:0:0:0|2:4:1:2\n");
    return 2;
}

__declspec(dllexport) int __cdecl faber_lite_set_local_armor(const char *armor_line) {
    if (!armor_line || !armor_line[0]) return 0;
    snprintf(g_last_armor, sizeof(g_last_armor), "%s",
             (strncmp(armor_line, "ARMOR:", 6) == 0) ? armor_line + 6 : armor_line);
    return 1;
}
""",
        encoding="utf-8",
    )

    host_c.write_text(
        r"""
#include <stdio.h>
#include <string.h>
#include "faber_lite_loader.h"

int main(void) {
    struct fl_host_callbacks cb = { NULL, NULL };
    char buf[512] = "";
    if (!fl_loader_init(&cb, "faberce", "3.0.0")) return 10;
    if (!fl_loader_is_ready()) return 11;
    if (!fl_loader_get_extra_cosmetic("armor_line", buf, sizeof(buf))) return 12;
    if (strcmp(buf, "1:2:0:10:5:9:1:0:1:0:0:0:0:0") != 0) return 13;
    if (!fl_loader_set_local_armor("ARMOR:1:1:0:2:15:9:1:0:1:0:0:0:0:0")) return 14;
    if (!fl_loader_get_extra_cosmetic("armor_line", buf, sizeof(buf))) return 15;
    if (strcmp(buf, "1:1:0:2:15:9:1:0:1:0:0:0:0:0") != 0) return 16;
    if (fl_loader_fetch_lobby_armor("PeerOne,PeerTwo", buf, sizeof(buf)) != 2) return 17;
    if (!strstr(buf, "PeerOne|ARMOR:1:2:0:2:15:9:1:0:1:0:0:0:0:0|7:13:0:0")) return 18;
    fl_loader_shutdown();
    return 0;
}
""",
        encoding="utf-8",
    )

    comp_dll = subprocess.run(
        [
            clang, "--target=i686-pc-windows-msvc", "-fuse-ld=lld", "-shared", "-O1",
            "-D_CRT_SECURE_NO_WARNINGS", f"-I{sdk_dir}", str(dll_c), "-o", str(dll_path),
        ],
        capture_output=True, text=True,
    )
    assert comp_dll.returncode == 0, comp_dll.stdout + comp_dll.stderr

    comp_host = subprocess.run(
        [
            clang, "--target=i686-pc-windows-msvc", "-fuse-ld=lld", "-O1",
            "-D_CRT_SECURE_NO_WARNINGS", f"-I{sdk_dir}",
            str(host_c), str(sdk_dir / "faber_lite_loader.c"), "-o", str(host_exe),
        ],
        capture_output=True, text=True,
    )
    assert comp_host.returncode == 0, comp_host.stdout + comp_host.stderr

    run_res = subprocess.run(
        [str(host_exe)],
        cwd=str(tmp_path),
        env={k: v for k, v in dict(__import__("os").environ).items()
             if k not in ("HALO_FABERLIVE_OVERLAY", "LOCALAPPDATA")},
        capture_output=True, text=True,
    )
    assert run_res.returncode == 0, f"mock lite host rc={run_res.returncode}: {run_res.stdout} {run_res.stderr}"


def test_parse_lite_lobby_armor_lines_c_harness(tmp_path: Path) -> None:
    clang = _find_clang()
    if clang is None:
        pytest.skip("clang compiler not found")

    soc_c = _read("port/linux/game/faber_social.c")
    armor_h = _read("port/linux/include/faber_armor.h")
    s_idx = soc_c.index("static void parse_lite_lobby_armor_lines(")
    e_idx = soc_c.index("\n#ifdef _WIN32\nstatic volatile long s_lite_armor_state", s_idx)
    parse_fn_src = soc_c[s_idx:e_idx]

    harness_c = tmp_path / "parse_armor_test.c"
    harness_exe = tmp_path / "parse_armor_test.exe"
    harness_c.write_text(
        r"""
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef unsigned char byte;
#define csmemset memset
#define PIN(v, lo, hi) ((v) < (lo) ? (lo) : ((v) > (hi) ? (hi) : (v)))
#define FABER_ELITE_PRESET_COUNT 5
#define FABER_SPARTAN_PRESET_COUNT 5
#define FABER_ARMOR_REGION_SLOTS 8
#define FABER_VISOR_STYLE_COUNT 16
#define FABER_ARMOR_FX_COUNT 16

struct faber_armor_loadout {
    byte species;
    byte elite_preset;
    byte spartan_preset;
    byte region_perms[FABER_ARMOR_REGION_SLOTS];
    byte primary_color;
    byte secondary_color;
    byte visor_color;
    byte visor_style;
    byte armor_fx;
    char custom_pack_id[32];
};

static struct {
    char name[32];
    struct faber_armor_loadout lo;
} g_calls[8];
static int g_call_count = 0;

static void faber_armor_set_peer_cosmetics(char const *player_name, struct faber_armor_loadout const *loadout) {
    if (g_call_count < 8) {
        snprintf(g_calls[g_call_count].name, sizeof(g_calls[0].name), "%s", player_name);
        g_calls[g_call_count].lo = *loadout;
        g_call_count++;
    }
}
"""
        + "\n"
        + parse_fn_src
        + r"""
int main(void) {
    char const *payload =
        "ElitePeer|ARMOR:1:2:0:5:16:9:1:1:1:0:0:0:0:0|14:13:0:0\r\n"
        "SpartanPeer|ARMOR:0:0:4:0:5:11:4:2:0:0:0:0:0:1|7:3\n"
        "BadLine|NO_ARMOR\n";
    parse_lite_lobby_armor_lines(payload);
    if (g_call_count != 2) return 1;
    if (strcmp(g_calls[0].name, "ElitePeer") != 0) return 2;
    if (g_calls[0].lo.species != 1 || g_calls[0].lo.elite_preset != 2) return 3;
    if (g_calls[0].lo.primary_color != 5 || g_calls[0].lo.secondary_color != 16 || g_calls[0].lo.visor_color != 9) return 4;
    if (g_calls[0].lo.region_perms[0] != 1 || g_calls[0].lo.region_perms[1] != 1 || g_calls[0].lo.region_perms[2] != 1) return 5;
    if (g_calls[0].lo.visor_style != 14 || g_calls[0].lo.armor_fx != 13) return 6;
    if (strcmp(g_calls[1].name, "SpartanPeer") != 0) return 7;
    if (g_calls[1].lo.species != 0 || g_calls[1].lo.spartan_preset != 4 || g_calls[1].lo.region_perms[7] != 1) return 8;
    if (g_calls[1].lo.visor_style != 7 || g_calls[1].lo.armor_fx != 3) return 9;
    return 0;
}
""",
        encoding="utf-8",
    )
    assert "FABER_VISOR_STYLE_COUNT 16" in armor_h

    comp = subprocess.run(
        [
            clang, "--target=i686-pc-windows-msvc", "-fuse-ld=lld", "-O1",
            "-D_CRT_SECURE_NO_WARNINGS", str(harness_c), "-o", str(harness_exe),
        ],
        capture_output=True, text=True,
    )
    assert comp.returncode == 0, comp.stdout + comp.stderr
    run = subprocess.run([str(harness_exe)], capture_output=True, text=True)
    assert run.returncode == 0, f"parse_lite_lobby_armor_lines rc={run.returncode}"


def test_real_lite_dll_v510_armor_exports_32bit_probe(tmp_path: Path) -> None:
    clang = _find_clang()
    if clang is None:
        pytest.skip("clang compiler not found")

    sdk_dir = ROOT / "port" / "faberlite_sdk"
    dll_src = sdk_dir / "bin" / "x86" / "FaberOnlineLite.dll"
    assert dll_src.is_file()
    shutil.copy2(dll_src, tmp_path / "FaberOnlineLite.dll")

    probe_c = tmp_path / "real_v510_probe.c"
    probe_exe = tmp_path / "real_v510_probe.exe"
    probe_c.write_text(
        r"""
#include <stdio.h>
#include <string.h>
#include <windows.h>
#include "faber_lite_loader.h"

static void on_toast(const char *m) { (void)m; }
static void on_cos(void) {}

int main(void) {
    HMODULE h = LoadLibraryA("FaberOnlineLite.dll");
    fl_query_api_fn q;
    const struct fl_api_v1 *api;
    struct fl_host_callbacks cb = { on_toast, on_cos };
    char buf[256] = "";
    if (!h) return 10;
    q = (fl_query_api_fn)GetProcAddress(h, "faber_lite_query_api");
    if (!q) return 11;
    api = q(FABER_LITE_ABI_VERSION);
    if (!api || !api->runtime_version || api->runtime_version[0] < '5') return 12;
    if (!GetProcAddress(h, "faber_lite_get_extra_cosmetic")) return 13;
    if (!GetProcAddress(h, "faber_lite_fetch_lobby_armor")) return 14;
    if (!GetProcAddress(h, "faber_lite_set_local_armor")) return 15;
    FreeLibrary(h);

    if (!fl_loader_init(&cb, "faberce", "3.0.0")) return 16;
    if (!fl_loader_is_ready()) return 17;
    if (!fl_loader_set_local_armor("ARMOR:1:2:0:10:5:9:1:0:1:0:0:0:0:0")) return 18;
    if (!fl_loader_get_extra_cosmetic("armor_line", buf, sizeof(buf))) return 19;
    if (strcmp(buf, "1:2:0:10:5:9:1:0:1:0:0:0:0:0") != 0 &&
        strcmp(buf, "ARMOR:1:2:0:10:5:9:1:0:1:0:0:0:0:0") != 0) {
        fprintf(stderr, "unexpected armor_line: %s\n", buf);
        fl_loader_shutdown();
        return 20;
    }
    fl_loader_shutdown();
    return 0;
}
""",
        encoding="utf-8",
    )
    comp = subprocess.run(
        [
            clang, "--target=i686-pc-windows-msvc", "-fuse-ld=lld", "-O1",
            "-D_CRT_SECURE_NO_WARNINGS", f"-I{sdk_dir}",
            str(probe_c), str(sdk_dir / "faber_lite_loader.c"), "-o", str(probe_exe),
        ],
        capture_output=True, text=True,
    )
    assert comp.returncode == 0, comp.stdout + comp.stderr
    env = {k: v for k, v in dict(__import__("os").environ).items() if k != "HALO_FABERLIVE_OVERLAY"}
    env["LOCALAPPDATA"] = str(tmp_path)
    run = subprocess.run([str(probe_exe)], cwd=str(tmp_path), env=env, capture_output=True, text=True)
    assert run.returncode == 0, f"real v5.1.0 probe rc={run.returncode}: {run.stdout} {run.stderr}"
