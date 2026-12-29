"""Regression tests for FaberCE v3.16.2 (FaberOnline / HaloStats v5.2.1 integration sync)."""

from __future__ import annotations

import hashlib
import os
import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
EXPECTED_V521_SIZE = 694272
EXPECTED_V521_SHA256 = "7FCAA7F59885AA3991940C9F9641342B23C8D9113030191BC3FD4C7929D3407A"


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


def test_v521_dll_sha256_across_all_locations():
    ref = ROOT.parent.parent / "FaberOnline/FaberOnline - Testing/build/windows/FaberOnlineLite.dll"
    if not ref.is_file():
        ref = ROOT / "port/faberlite_sdk/bin/x86/FaberOnlineLite.dll"
    expected_sha = hashlib.sha256(ref.read_bytes()).hexdigest().upper()
    for rel in (
        "port/faberlite_sdk/bin/x86/FaberOnlineLite.dll",
        "FaberOnlineLite.dll",
        "build/windows/FaberOnlineLite.dll",
        "dist/FaberCE-windows-release/FaberOnlineLite.dll",
    ):
        p = ROOT / rel
        if p.is_file() or rel in ("port/faberlite_sdk/bin/x86/FaberOnlineLite.dll", "build/windows/FaberOnlineLite.dll"):
            assert p.is_file(), f"Missing {rel}"
            raw = p.read_bytes()
            assert len(raw) >= 500_000, f"Unexpected byte count in {rel}: {len(raw)}"
            assert hashlib.sha256(raw).hexdigest().upper() == expected_sha, f"Wrong SHA-256 in {rel}"


def test_signed_get_headers_and_faber_social_sync():
    ff_h = _read("port/linux/include/halo_firefight.h")
    stats_c = _read("port/linux/game/firefight_stats.c")
    soc_h = _read("port/linux/include/faber_social.h")
    soc_c = _read("port/linux/game/faber_social.c")

    assert "boolean firefight_stats_build_signed_headers_ex(" in ff_h
    ex_fn = _extract_c_func(stats_c, "firefight_stats_build_signed_headers_ex")
    assert 'strcmp(req_method, "GET") != 0 && strcmp(req_method, "HEAD") != 0' in ex_fn
    assert '"%s\\n%s\\n%ld\\n%s\\n%s"' in ex_fn
    wrap_fn = _extract_c_func(stats_c, "firefight_stats_build_signed_headers")
    assert 'return firefight_stats_build_signed_headers_ex("POST", path, body, out_headers, headers_sz);' in wrap_fn

    assert "_faber_chat_room = 5" in soc_h
    assert "FABER_CHAT_CHANNEL_COUNT = 6" in soc_h
    assert "char room[24];" in soc_h

    assert 'return s_active_chat_room[0] ? s_active_chat_room : "faberce";' in soc_c
    assert "static unsigned char s_channel_filter_mask = 0x3F;" in soc_c
    assert '\\"active_game\\":\\"faberce\\"' in soc_c
    assert 'if (strncmp(clean, "/room ", 6) == 0 && clean[6])' in soc_c
    assert "get_lobby_player_csv_ex(out_csv, csv_sz, FALSE);" in soc_c

    inspect_fn = _extract_c_func(soc_c, "faber_social_inspect_profile")
    assert 'firefight_stats_build_signed_headers_ex("GET", "/api/social", "", hdrs, sizeof(hdrs))' in inspect_fn
    assert "url_encode_param(" in inspect_fn
    assert "community_net_get(url, has_hdrs ? hdrs : NULL, 16384)" in inspect_fn

    update_fn = _extract_c_func(soc_c, "faber_social_update")
    assert 'firefight_stats_build_signed_headers_ex("GET", "/api/social", "", hdrs, sizeof(hdrs))' in update_fn
    assert "url_encode_param(lobby_csv, e_lobby, sizeof(e_lobby));" in update_fn
    assert "community_net_get(url, has_hdrs ? hdrs : NULL, SOCIAL_ANS_BUF_MAX)" in update_fn

    draw_fn = _extract_c_func(soc_c, "faber_social_draw")
    assert "long prev_ui_off;" in draw_fn
    assert draw_fn.index("if (!faber_social_is_enabled() || faber_overlay_host_active())") < draw_fn.index("prev_ui_off = halo_screen_ui_offset_current();")
    assert "if (ry1 > (short)(dy1 - 24))" in draw_fn

    ptr_fn = _extract_c_func(soc_c, "faber_social_handle_pointer")
    assert "(s_channel_filter_mask & 0x3F) == 0" in ptr_fn
    assert "if (ry1 > (short)(dy1 - 24))" in ptr_fn

    # Preserve FaberCE offline-first and UI theme invariants
    assert "(_key_t)" not in soc_c
    assert '"[T] CHAT"' not in soc_c
    assert "void faber_social_shutdown(void);" in soc_h
    assert "fl_loader_is_hub_managed() || fl_loader_is_signed_in()" in soc_c


def test_url_encode_param_c_runtime(tmp_path):
    clang = _find_clang()
    if clang is None:
        pytest.skip("clang not available")

    soc_c = _read("port/linux/game/faber_social.c")
    fn_enc = _extract_c_func(soc_c, "url_encode_param")
    probe_c = tmp_path / "url_probe.c"
    probe_exe = tmp_path / "url_probe.exe"
    probe_c.write_text(
        f"""
#include <ctype.h>
#include <stdio.h>
#include <string.h>

{fn_enc}

int main(void) {{
    char out[128];
    url_encode_param("Alpha Bravo,Hero_1-2.3~x", out, sizeof(out));
    if (strcmp(out, "Alpha%20Bravo,Hero_1-2.3~x") != 0) {{
        fprintf(stderr, "got %s\\n", out);
        return 10;
    }}
    url_encode_param("a&b=c", out, sizeof(out));
    if (strcmp(out, "a%26b%3Dc") != 0) {{
        fprintf(stderr, "got %s\\n", out);
        return 11;
    }}
    return 0;
}}
""",
        encoding="utf-8",
    )
    res = subprocess.run([clang, "-Wall", "-Wextra", "-Werror", str(probe_c), "-o", str(probe_exe)], capture_output=True, text=True)
    assert res.returncode == 0, res.stderr
    run_res = subprocess.run([str(probe_exe)], capture_output=True, text=True)
    assert run_res.returncode == 0, run_res.stderr


def test_armor_events_inflate_and_xml_static():
    armor_c = _read("port/linux/game/faber_armor.c")
    events_c = _read("port/linux/game/faber_events.c")
    inf_c = _read("port/linux/src/spv3_inflate.c")
    win_py = _read("tools/windows_build.py")
    lin_py = _read("tools/linux_build.py")

    load_armor = _extract_c_func(armor_c, "faber_armor_load_profile_line")
    assert "reset_loadout_defaults(&s_profile_loadout);" in load_armor
    assert "s_armor_initialized = TRUE;" in load_armor
    assert "append_clamped(" in _extract_c_func(armor_c, "faber_armor_append_profile_line")
    assert "append_clamped(" in _extract_c_func(armor_c, "faber_armor_append_json")
    assert "VISOR_STYLE:" in _extract_c_func(armor_c, "faber_armor_append_profile_line")

    assert "_time64(NULL)" in events_c and "_gmtime64(&now_t)" in events_c
    assert "s_server_active_known[" in events_c
    assert "s_server_active_val[" in events_c
    assert "while (b > obj_s && b[-1] == '\\\\')" in _extract_c_func(events_c, "parse_events_json")
    assert "(!fl_loader_is_hub_managed() && !fl_loader_is_signed_in())" in _extract_c_func(events_c, "faber_events_update")

    inf_fn = _extract_c_func(inf_c, "spv3_inflate_reader_read")
    assert "if (r->eof && r->strm.avail_in == 0 && rc == Z_BUF_ERROR)\n\t\t\treturn 0;" in inf_fn.replace("\r\n", "\n")

    assert '"-DXML_STATIC"' in win_py
    assert '"-DXML_STATIC"' in lin_py
    assert not (ROOT / "port/windows/src/win32_webview.c").exists()
    assert not (ROOT / "port/linux/src/spv3_extractor.c").exists()
