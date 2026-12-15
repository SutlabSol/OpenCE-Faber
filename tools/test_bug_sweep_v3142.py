"""Regression suite for FaberCE v3.14.2 bug sweep and stability fixes."""

import json
import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent


def _read(rel: str) -> str:
    return (ROOT / rel).read_text(encoding="utf-8", errors="replace")


def _find_clang() -> str | None:
    return shutil.which("clang") or (
        r"C:\Program Files\LLVM\bin\clang.exe"
        if Path(r"C:\Program Files\LLVM\bin\clang.exe").is_file()
        else None
    )


def _extract_c_func(src: str, name: str) -> str:
    m = re.search(rf"^(?:static\s+)?[a-zA-Z0-9_ \t\*]+\b{re.escape(name)}\s*\([^;{{}}]*\)\s*\{{", src, re.M)
    assert m, f"Function {name} not found"
    i = m.end() - 1
    depth = 0
    in_sq = False
    in_dq = False
    while i < len(src):
        ch = src[i]
        if ch == "\\" and (in_sq or in_dq):
            i += 2
            continue
        if in_sq:
            if ch == "'":
                in_sq = False
        elif in_dq:
            if ch == '"':
                in_dq = False
        elif ch == "'":
            in_sq = True
        elif ch == '"':
            in_dq = True
        elif ch == "{":
            depth += 1
        elif ch == "}":
            depth -= 1
            if depth == 0:
                return src[m.start() : i + 1]
        i += 1
    raise AssertionError(f"Unclosed braces in {name}")


def test_mantle_bridge_datum_width_and_buffer_guards():
    mb = _read("port/linux/game/mantle_bridge_game.c")
    assert not re.search(r"\bshort\s+p_idx\b", mb), "16-bit short p_idx truncates salted 32-bit player_index"
    assert "mantle_is_escaped_quote" in mb
    assert "mantle_buf_appendf" in mb
    assert "if (i == in_len)" in mb


def test_mantle_bridge_c_helpers_runtime(tmp_path):
    clang = _find_clang()
    if clang is None:
        pytest.skip("clang not available for compiled C probe")

    mb = _read("port/linux/game/mantle_bridge_game.c")
    fn_esc = _extract_c_func(mb, "mantle_is_escaped_quote")
    fn_app = _extract_c_func(mb, "mantle_buf_appendf")
    fn_key = _extract_c_func(mb, "mantle_json_find_key")
    fn_obj = _extract_c_func(mb, "mantle_json_get_object")
    fn_b64 = _extract_c_func(mb, "mantle_b64_encode")

    js_c_lit = json.dumps(
        json.dumps({"path": "C:\\maps\\", "nested": {"a": 1, "s": "\\"}, "k": 7}, separators=(",", ":"))
    )
    nested_c_lit = json.dumps(json.dumps({"a": 1, "s": "\\"}, separators=(",", ":")))

    probe_c = tmp_path / "mantle_probe.c"
    probe_exe = tmp_path / "mantle_probe.exe"
    probe_c.write_text(
        f"""
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

{fn_esc}
{fn_app}
{fn_key}
{fn_obj}
{fn_b64}

int main(void) {{
    /* 1. Windows trailing backslash inside JSON string must not look like escaped closing quote */
    const char *js = {js_c_lit};
    char obj[128];
    const char *kval;
    if (!mantle_json_get_object(js, "nested", obj, sizeof(obj))) return 10;
    if (strcmp(obj, {nested_c_lit}) != 0) return 11;
    kval = mantle_json_find_key(js, "k");
    if (!kval || *kval != '7') return 12;

    /* 2. mantle_buf_appendf must clamp pos instead of overflowing resp_cap */
    char small[16];
    unsigned int pos = 0;
    mantle_buf_appendf(small, sizeof(small), &pos, "0123456789");
    mantle_buf_appendf(small, sizeof(small), &pos, "ABCDEFGHIJKLMN");
    mantle_buf_appendf(small, sizeof(small), &pos, "EXTRA");
    if (pos >= sizeof(small) || small[sizeof(small) - 1] != '\\0') return 20;

    /* 3. Truncated base64 buffer must not append bogus '=' padding */
    const unsigned char raw[5] = {{1, 2, 3, 4, 5}};
    char b64[8];
    unsigned int blen = mantle_b64_encode(raw, 5, b64, sizeof(b64));
    if (blen != 4 || b64[3] == '=') return 30;
    return 0;
}}
""",
        encoding="utf-8",
    )
    res = subprocess.run([clang, "-Wall", "-Wextra", "-Werror", str(probe_c), "-o", str(probe_exe)], capture_output=True, text=True)
    assert res.returncode == 0, res.stderr
    run_res = subprocess.run([str(probe_exe)], capture_output=True, text=True)
    assert run_res.returncode == 0, f"probe failed rc={run_res.returncode}"


def test_forge_network_reset_validation_and_buffers():
    net = _read("port/forge/src/forge_network.c")
    reset_fn = _extract_c_func(net, "forge_network_reset_session")
    assert "player_monitor_avatar" in reset_fn
    assert "g_host_last_client_save_ms" not in net
    assert "g_host_has_client_save" not in net

    pkt_fn = _extract_c_func(net, "forge_network_intercept_chat_packet")
    assert "p_abs = -1;" in pkt_fn
    assert "cand < 128" in pkt_fn
    assert "char relay[96];" in pkt_fn
    assert pkt_fn.count("forge_net_coords_valid(x, y, z, yaw_cr, pitch_cr, roll_cr)") >= 4


def test_faber_social_shutdown_thread_join_and_early_loading_clear():
    soc_h = _read("port/linux/include/faber_social.h")
    soc_c = _read("port/linux/game/faber_social.c")
    sdl_c = _read("port/linux/src/sdl_platform.c")
    lp_c = _read("port/linux/game/launchpad_mode.c")

    assert "void faber_social_shutdown(void);" in soc_h
    assert "s_lite_armor_thread" in soc_c
    assert "WaitForSingleObject(s_lite_armor_thread, 2500)" in soc_c

    inspect_fn = _extract_c_func(soc_c, "faber_social_inspect_profile")
    assert "s_remote_profile.loading = FALSE;" in inspect_fn

    quit_idx = sdl_c.index("case SDL_EVENT_QUIT:")
    quit_tail = sdl_c[quit_idx : quit_idx + 250]
    assert quit_tail.index("faber_social_shutdown();") < quit_tail.index("fl_loader_shutdown();")
    assert lp_c.index("faber_social_shutdown();") < lp_c.index("fl_loader_shutdown();")


def test_resource_disposal_bounds_and_prototypes():
    mh_h = _read("port/forge/include/forge_monitor_hud.h")
    mh_c = _read("port/forge/src/forge_monitor_hud.c")
    rt_c = _read("port/forge/src/forge_runtime_tags.c")
    pbr_c = _read("port/linux/game/ocem_pbr.c")
    ar_c = _read("port/linux/game/faber_armor.c")
    ff_sp = _read("port/linux/game/firefight_spawner.c")
    ff_st = _read("port/linux/game/firefight_stats.c")

    assert "void openforge_monitor_hud_dispose(void);" in mh_h
    assert "extern void rasterizer_set_stencil_mode(long stencil_mode);" in mh_c
    assert "void openforge_monitor_hud_dispose(void)" in mh_c
    assert "openforge_monitor_hud_dispose();" in _extract_c_func(rt_c, "forge_runtime_on_map_unload")
    assert "extern void platform_log(char const *format, ...);" in rt_c

    assert "s_pbr_tex_device" in pbr_c
    assert "s_cached_visor_scenario" in ar_c
    assert "g_friendly_units[i] = NONE;" in _extract_c_func(ff_sp, "firefight_spawner_dispose_map")
    reset_career = _extract_c_func(ff_st, "firefight_stats_reset_career")
    assert "fl_loader_submit_stats(payload);" in reset_career
    assert "s_loopback_stop" in ff_st
