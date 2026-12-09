#!/usr/bin/env python3
"""
Tests for FaberCE v2.25.0 Xbox 360-style In-Game WebView2 Guide Blade
and Directional Edge-to-Transparent Gradient Dimming.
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


def test_v2250_version_bump_and_docs():
    eng_h = _read("port/forge/include/forge_engine.h")
    stats_c = _read("port/linux/game/firefight_stats.c")
    changelog = _read("CHANGELOG.md")
    readme = _read("README.md")

    assert '#define FORGE_VERSION_STRING "2.29.0"' in eng_h
    assert "#define FORGE_NETWORK_VERSION 0x4631" in eng_h
    assert '\\"client_version\\": \\"2.29.0\\"' in stats_c or '"client_version": "2.29.0"' in stats_c
    assert "## FaberCE v2.29.0" in changelog
    assert "FaberCE v2.29.0" in readme


def test_webview2_sdk_staging_and_packaging():
    wb_py = _read("tools/windows_build.py")
    ci_py = _read("tools/ci_build.py")
    port_json = _read("port/windows/port.json")
    upd_c = _read("port/linux/src/updater.c")

    assert 'WEBVIEW2_VERSION = "1.0.4370.26"' in wb_py
    assert "WebView2Loader.dll" in wb_py
    assert "WebView2-LICENSE.txt" in wb_py
    assert "fetch_webview2" in wb_py
    assert "build/windows/WebView2Loader.dll" in ci_py
    assert '"ole32"' in port_json
    assert "Faber_data/webview_cache/" in upd_c


def test_win32_webview_host_invariants():
    wv_c = _read("port/windows/src/win32_webview.c")
    for token in (
        "#define COBJMACROS",
        "wv_qi_check",
        "E_NOINTERFACE",
        "WS_CLIPCHILDREN",
        "{ 255, 7, 18, 34 }",
        "CreateCoreWebView2EnvironmentWithOptions",
        "AddScriptToExecuteOnDocumentCreated",
        "add_AcceleratorKeyPressed",
        "add_WebMessageReceived",
        "Faber_data\\\\webview_cache",
        "CreateDirectoryA(data_dir",
    ):
        assert token in wv_c, f"Missing {token} in win32_webview.c"


def test_directional_edge_gradient_and_guide_blade():
    ff_h = _read("port/linux/include/halo_firefight.h")
    ff_c = _read("port/linux/game/firefight_hud.c")
    fg_h = _read("port/linux/include/faber_guide.h")
    fg_c = _read("port/linux/game/faber_guide.c")
    soc_h = _read("port/linux/include/faber_social.h")
    soc_c = _read("port/linux/game/faber_social.c")
    mf_c = _read("port/linux/game/menu_functions.c")
    stats_c = _read("port/linux/game/firefight_stats.c")

    assert "firefight_draw_edge_gradient_dim" in ff_h
    assert "firefight_draw_edge_gradient_dim" in ff_c
    assert "void faber_guide_open_profile(" in fg_h

    for token in (
        '"MY PROFILE"',
        '"LEADERBOARDS"',
        '"CHALLENGES"',
        '"EVENTS"',
        '"COMMS"',
        "firefight_draw_edge_gradient_dim",
        "halo_ui_rect_to_window",
        "platform_guide_poll_keys",
        "platform_open_web_overlay",
        "faber_social_has_active_invite",
    ):
        assert token in fg_c, f"Missing {token} in faber_guide.c"

    assert "faber_social_has_active_invite" in soc_h
    assert '"GUIDE"' in soc_c
    assert "firefight_draw_edge_gradient_dim" in soc_c
    assert "faber_guide_is_open" in soc_c

    assert "HALOSTATS" in mf_c
    assert "faber_guide_open_profile" in mf_c
    assert "faber_guide_open_url" in stats_c


def test_v2251_unpin_black_cover_and_halo_ce_styling():
    stats_c = _read("port/linux/game/firefight_stats.c")
    hud_c = _read("port/linux/game/firefight_hud.c")
    mf_c = _read("port/linux/game/menu_functions.c")
    wv_c = _read("port/windows/src/win32_webview.c")

    # Achievement unpin shifts slots and preserves NONE (-1)
    assert "g_pinned_achievements[3] = NONE;" in stats_c
    assert "(p0 >= 0 && p0 < HALO_ACHIEVEMENT_COUNT) ? (short)p0 : NONE" in stats_c
    assert "pin_json" in stats_c

    # Stronger directional black fade behind WebView2 Guide Blade & Social Drawer
    assert "0xF202060EUL" in hud_c
    assert "0x7802060EUL" in hud_c

    # Embedded WebView2 CSS includes Halo CE panel/button rules
    assert ".sr-tab" in wv_c and "border:1px solid #2896FF" in wv_c

    # Service Record & Remote Modal draw full-screen black cover, hide legacy XML, and use Halo CE controls
    assert "0xE4020710UL" in mf_c
    assert "0xF6040C18UL" in mf_c
    assert 'visible_set(named(list, "sr_tab_0", 0), FALSE);' in mf_c
    assert 'L"UNPIN"' in mf_c
    assert "firefight_draw_social_box(18, 12, 604, 456, TRUE, 0.99f);" in mf_c
    assert "firefight_draw_social_button(s_act_x0[i], 434" in mf_c


def test_engine_hooks_and_input_isolation():
    ptr_h = _read("port/linux/include/halo_ui_pointer.h")
    d3d_c = _read("port/linux/src/d3d8_gl.c")
    plat_h = _read("port/linux/src/platform.h")
    sdl_c = _read("port/linux/src/sdl_platform.c")
    xinp_c = _read("port/linux/src/xinput_sdl.c")
    uiw_c = _read("source/interface/ui_widget.c")
    int_c = _read("source/interface/interface.c")
    main_c = _read("source/main/main.c")
    hs_c = _read("source/hs/hs.c")

    assert "halo_ui_rect_to_window" in ptr_h and "halo_ui_rect_to_window" in d3d_c
    assert "platform_guide_poll_keys" in plat_h and "platform_guide_poll_keys" in sdl_c
    assert "guide_keys_pressed" in sdl_c
    assert "faber_guide_is_open()" in xinp_c
    assert "faber_social_is_drawer_open()" in xinp_c
    assert "faber_guide_handle_pointer" in uiw_c
    assert "faber_guide_draw(TRUE)" in uiw_c
    assert "faber_guide_draw(FALSE)" in int_c
    assert "platform_webview_update();" in main_c
    assert "platform_webview_close();" in main_c
    assert '"guide"' in hs_c and "&guide_definition" in hs_c and "FALSE, /* guide */" in hs_c


def test_webview2_x86_loader_and_com_runtime():
    clang = shutil.which("clang") or (
        r"C:\Program Files\LLVM\bin\clang.exe"
        if Path(r"C:\Program Files\LLVM\bin\clang.exe").exists()
        else None
    )
    assert clang is not None, "clang compiler not found for 32-bit WebView2 test"

    wv_include = ROOT / "build/windows/third_party/WebView2-1.0.4370.26/build/native/include"
    assert (wv_include / "WebView2.h").exists(), "WebView2.h not staged"

    loader_candidates = [
        ROOT / "build/windows/WebView2Loader.dll",
        ROOT / "build/windows/third_party/WebView2-1.0.4370.26/build/native/x86/WebView2Loader.dll",
    ]
    loader_dll = next((p for p in loader_candidates if p.exists()), None)
    assert loader_dll is not None, "32-bit WebView2Loader.dll not staged"

    c_src = r"""
#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <objbase.h>
#include <WebView2.h>
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv) {
    if (sizeof(void *) != 4) {
        fprintf(stderr, "Expected 32-bit pointer size, got %u\n", (unsigned)sizeof(void *));
        return 2;
    }
    if (argc < 2) return 3;
    HRESULT hr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    if (FAILED(hr) && hr != RPC_E_CHANGED_MODE) {
        fprintf(stderr, "CoInitializeEx failed: 0x%08lx\n", (unsigned long)hr);
        return 4;
    }
    HMODULE mod = LoadLibraryA(argv[1]);
    if (!mod) {
        fprintf(stderr, "LoadLibraryA failed: %lu\n", (unsigned long)GetLastError());
        return 5;
    }
    FARPROC fn = GetProcAddress(mod, "CreateCoreWebView2EnvironmentWithOptions");
    if (!fn) {
        fprintf(stderr, "CreateCoreWebView2EnvironmentWithOptions missing\n");
        return 6;
    }
    GUID zero = {0};
    if (memcmp(&IID_ICoreWebView2Controller2, &zero, sizeof(GUID)) == 0) {
        fprintf(stderr, "IID_ICoreWebView2Controller2 zero\n");
        return 7;
    }
    FreeLibrary(mod);
    CoUninitialize();
    return 0;
}
"""
    with tempfile.TemporaryDirectory() as tmp:
        tmp_path = Path(tmp)
        src_file = tmp_path / "test_wv2.c"
        exe_file = tmp_path / "test_wv2.exe"
        src_file.write_text(c_src, encoding="utf-8")

        res = subprocess.run(
            [
                clang,
                "--target=i686-pc-windows-msvc",
                str(src_file),
                f"-I{wv_include}",
                "-lole32",
                "-o",
                str(exe_file),
            ],
            capture_output=True,
            text=True,
        )
        assert res.returncode == 0, f"clang failed:\n{res.stdout}\n{res.stderr}"

        run_res = subprocess.run([str(exe_file), str(loader_dll)], capture_output=True, text=True)
        assert run_res.returncode == 0, f"32-bit WebView2Loader test failed:\n{run_res.stdout}\n{run_res.stderr}"


def test_v2272_guide_tab_routing_updater_and_website_showcase():
    wv_c = _read("port/windows/src/win32_webview.c")
    assert "window.__faberRoute" in wv_c
    assert "is_halostats_url" in wv_c
    assert "history.replaceState" in wv_c
    assert "tr[data-player-id],tr[data-pid]" in wv_c

    upd_c = _read("port/linux/src/updater.c")
    assert "Faber_data/cosmetics/" in upd_c
    assert "spv3/" in upd_c

    web_root = ROOT.parent / "halostats-web"
    if web_root.is_dir():
        idx_html = (web_root / "index.html").read_text(encoding="utf-8")
        app_js = (web_root / "app.js").read_text(encoding="utf-8")
        styles_css = (web_root / "styles.css").read_text(encoding="utf-8")
        assert 'data-view="faberce"' in idx_html
        assert 'id="viewFaberCE"' in idx_html
        assert "window.__halostatsRoute" in app_js
        assert 'faberce: "viewFaberCE"' in app_js
        assert "--cyan: #2896FF;" in styles_css


if __name__ == "__main__":
    sys.exit(pytest.main([__file__, "-v"]))
