#!/usr/bin/env python3
"""
Tests for FaberCE v3.0.0 FaberOnlineLite.dll SDK delegation, offline-first
behaviour, Hub overlay integration, and Service Record controls.
"""
from pathlib import Path
import os
import shutil
import subprocess
import sys
import tempfile

import pytest

ROOT = Path(__file__).resolve().parent.parent


def _read(rel: str) -> str:
    return (ROOT / rel).read_text(encoding="utf-8")


def test_v300_version_bump_and_docs():
    eng_h = _read("port/forge/include/forge_engine.h")
    stats_c = _read("port/linux/game/firefight_stats.c")
    credits_c = _read("port/linux/game/faber_credits.c")
    changelog = _read("CHANGELOG.md")
    readme = _read("README.md")

    from faberce_bump import read_forge_version
    ver = read_forge_version()
    assert f'#define FORGE_VERSION_STRING "{ver}"' in eng_h
    assert "#define FORGE_NETWORK_VERSION 0x4631" in eng_h
    assert f'"client_version": "{ver}"' in stats_c or f'\\"client_version\\": \\"{ver}\\"' in stats_c
    assert f'#define FABER_CREDITS_VERSION "{ver}"' in credits_c
    assert f"## FaberCE v{ver}" in changelog
    assert f"FaberCE v{ver}" in readme


def test_faberlite_sdk_staging_and_no_webview2():
    wb_py = _read("tools/windows_build.py")
    ci_py = _read("tools/ci_build.py")
    upd_c = _read("port/linux/src/updater.c")

    assert "fetch_webview2" not in wb_py
    assert "webview2_dll" not in wb_py
    assert "webview2_include" not in wb_py
    assert "WebView2Loader.dll" not in ci_py
    assert "FaberOnlineLite.dll" in wb_py
    assert "build/windows/FaberOnlineLite.dll" in ci_py
    assert "faber_lite_loader.c" in wb_py
    assert "Faber_data/webview_cache/" in upd_c


def test_faber_guide_delegates_to_lite_sdk_and_overlay():
    ff_h = _read("port/linux/include/halo_firefight.h")
    ff_c = _read("port/linux/game/firefight_hud.c")
    fg_h = _read("port/linux/include/faber_guide.h")
    fg_c = _read("port/linux/game/faber_guide.c")
    mf_c = _read("port/linux/game/menu_functions.c")
    stats_c = _read("port/linux/game/firefight_stats.c")

    assert "firefight_draw_edge_gradient_dim" in ff_h
    assert "firefight_draw_edge_gradient_dim" in ff_c
    assert "void faber_guide_open_profile(" in fg_h
    assert "int faber_overlay_host_active(" in fg_h

    for token in (
        "fl_loader_open_guide",
        "fl_loader_open_auth",
        "fl_loader_is_hub_managed",
        "platform_overlay_signal_host",
    ):
        assert token in fg_c, f"Missing {token} in faber_guide.c"

    assert "HALOSTATS" in mf_c
    assert "faber_guide_open_profile" in mf_c
    assert "fl_loader_submit_stats" in stats_c
    assert "fl_loader_generate_device_code" in stats_c


def test_service_record_hub_redirect_and_nameplate_anti_overlap():
    plat_h = _read("port/linux/src/platform.h")
    sdl_c = _read("port/linux/src/sdl_platform.c")
    fg_h = _read("port/linux/include/faber_guide.h")
    fg_c = _read("port/linux/game/faber_guide.c")
    mf_c = _read("port/linux/game/menu_functions.c")

    assert "int platform_overlay_signal_service_record(void);" in plat_h
    assert "Local\\\\FaberOnline_OverlayServiceRecord_%s" in sdl_c
    assert "int faber_guide_open_service_record(void);" in fg_h
    assert "platform_overlay_signal_service_record()" in fg_c
    assert "sr_pending_hub_redirect" in mf_c
    assert "faber_guide_open_service_record()" in mf_c
    for wname in ("header_join_game", "join_game_items_list", "lobby_list", "bots_options_menu", "gametype_select_list_2"):
        assert f'named(screen, "{wname}", 0)' in mf_c


def test_engine_hooks_and_service_record_controls():
    mf_c = _read("port/linux/game/menu_functions.c")
    stats_c = _read("port/linux/game/firefight_stats.c")
    ptr_h = _read("port/linux/include/halo_ui_pointer.h")
    d3d_c = _read("port/linux/src/d3d8_gl.c")
    plat_h = _read("port/linux/src/platform.h")
    sdl_c = _read("port/linux/src/sdl_platform.c")
    xinp_c = _read("port/linux/src/xinput_sdl.c")
    uiw_c = _read("source/interface/ui_widget.c")
    int_c = _read("source/interface/interface.c")
    main_c = _read("source/main/main.c")
    hs_c = _read("source/hs/hs.c")

    assert "g_pinned_achievements[3] = NONE;" in stats_c
    assert "pin_json" in stats_c
    assert "0xE4020710UL" in mf_c
    assert "0xF6040C18UL" in mf_c
    assert 'visible_set(named(list, "sr_tab_0", 0), FALSE);' in mf_c
    assert 'L"UNPIN"' in mf_c
    assert "firefight_draw_social_box(18, 12, 604, 456, TRUE, 0.99f);" in mf_c

    assert "halo_ui_rect_to_window" in ptr_h and "halo_ui_rect_to_window" in d3d_c
    assert "platform_guide_poll_keys" in plat_h and "platform_guide_poll_keys" in sdl_c
    assert "faber_guide_is_open()" in xinp_c
    assert "faber_social_is_drawer_open()" in xinp_c
    assert "faber_guide_handle_pointer" in uiw_c
    assert "faber_guide_draw(TRUE)" in uiw_c
    assert "faber_guide_draw(FALSE)" in int_c
    assert "fl_loader_poll();" in main_c
    assert "fl_loader_shutdown();" in main_c
    assert '"guide"' in hs_c and "&guide_definition" in hs_c and "FALSE, /* guide */" in hs_c


def test_faberonline_lite_dll_x86_exports():
    clang = shutil.which("clang") or (
        r"C:\Program Files\LLVM\bin\clang.exe"
        if Path(r"C:\Program Files\LLVM\bin\clang.exe").exists()
        else None
    )
    assert clang is not None, "clang compiler not found for 32-bit FaberOnlineLite test"

    dll_candidates = [
        ROOT / "build/windows/FaberOnlineLite.dll",
        ROOT / "port/faberlite_sdk/bin/x86/FaberOnlineLite.dll",
    ]
    lite_dll = next((p for p in dll_candidates if p.exists()), None)
    assert lite_dll is not None, "32-bit FaberOnlineLite.dll not staged"

    c_src = r"""
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>

int main(int argc, char **argv) {
    if (sizeof(void *) != 4) {
        fprintf(stderr, "Expected 32-bit pointer size\n");
        return 2;
    }
    if (argc < 2) return 3;
    HMODULE mod = LoadLibraryA(argv[1]);
    if (!mod) {
        fprintf(stderr, "LoadLibraryA failed: %lu\n", (unsigned long)GetLastError());
        return 4;
    }
    FARPROC fn = GetProcAddress(mod, "faber_lite_query_api");
    if (!fn) {
        fprintf(stderr, "faber_lite_query_api export missing\n");
        return 5;
    }
    FreeLibrary(mod);
    return 0;
}
"""
    with tempfile.TemporaryDirectory() as tmp:
        tmp_path = Path(tmp)
        src_file = tmp_path / "test_lite_dll.c"
        exe_file = tmp_path / "test_lite_dll.exe"
        src_file.write_text(c_src, encoding="utf-8")

        res = subprocess.run(
            [clang, "--target=i686-pc-windows-msvc", str(src_file), "-o", str(exe_file)],
            capture_output=True,
            text=True,
        )
        assert res.returncode == 0, f"clang failed:\n{res.stdout}\n{res.stderr}"

        run_res = subprocess.run([str(exe_file), str(lite_dll)], capture_output=True, text=True)
        assert run_res.returncode == 0, f"32-bit FaberOnlineLite.dll load test failed:\n{run_res.stdout}\n{run_res.stderr}"


def test_halostats_web_deprecated():
    web_root = ROOT.parent / "halostats-web"
    if not web_root.is_dir():
        for cand in (
            ROOT.parent.parent / "FaberOnline" / "FaberOnline - Testing" / "web" / "faberlive",
            ROOT.parent.parent / "FaberOnline" / "FaberOnline - Main" / "web" / "faberlive",
        ):
            if cand.is_dir():
                assert (cand / "functions" / "api" / "social.js").is_file()
                return
    if web_root.is_dir():
        dep_md = (web_root / "DEPRECATED.md").read_text(encoding="utf-8")
        readme_md = (web_root / "README.md").read_text(encoding="utf-8")
        assert "DEPRECATED" in dep_md
        assert "DEPRECATED" in readme_md
        assert "FaberOnline" in dep_md


if __name__ == "__main__":
    sys.exit(pytest.main([__file__, "-v"]))
