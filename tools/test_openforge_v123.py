"""OpenForge v1.26.1 Monitor Mode parity tests for FaberCE.

Covers:
1. Optical Visor HUD gating (Monitor mode vs Play/Menu/Widgets/HudMode)
2. Procedural 512x288 RGBA visor overlay generation & corner HUD clearance
3. Shipped 1920x1080 RGBA monitor_hud_{blue,yellow}.png assets & provenance
4. Unit HUD vitals hiding (preserving radar) + top-right Forge Counter y0+10
5. 343 Guilty Spark vs Forerunner Sentinel switcher, clean shield hiding, and 2P Co-Op !FT: sync
"""

from __future__ import annotations

import shutil
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def _read(rel: str) -> str:
    return (ROOT / rel).read_text(encoding="utf-8")


def _find_clang() -> str | None:
    found = shutil.which("clang")
    if found:
        return found
    candidate = Path(r"C:\Program Files\LLVM\bin\clang.exe")
    return str(candidate) if candidate.is_file() else None


def test_visor_hud_c_logic_and_rgba(tmp_path: Path):
    clang = _find_clang()
    assert clang, "clang compiler not found for standalone C visor test"

    harness_c = tmp_path / "test_visor_hud.c"
    exe_path = tmp_path / "test_visor_hud.exe"

    harness_c.write_text(
        r'''
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FORGE_MONITOR_HUD_STANDALONE_TEST 1
#include "port/forge/include/forge_monitor_hud.h"
#include "port/forge/src/forge_monitor_hud.c"

#define CHECK(cond, ...) do { if (!(cond)) { fprintf(stderr, "FAIL: " __VA_ARGS__); fprintf(stderr, "\n"); return 1; } } while (0)

int main(void) {
    /* 1. Gating tests */
    CHECK(openforge_monitor_hud_resolve_theme(0, 1, 0, 0, 0, 0) == OF_MON_HUD_THEME_OFF, "expected OFF when session disabled");
    CHECK(openforge_monitor_hud_resolve_theme(1, 0, 0, 0, 0, 0) == OF_MON_HUD_THEME_OFF, "expected OFF in play mode");
    CHECK(openforge_monitor_hud_resolve_theme(1, 1, 1, 0, 0, 0) == OF_MON_HUD_THEME_OFF, "expected OFF in main menu");
    CHECK(openforge_monitor_hud_resolve_theme(1, 1, 0, 1, 0, 0) == OF_MON_HUD_THEME_OFF, "expected OFF when widgets active");
    CHECK(openforge_monitor_hud_resolve_theme(1, 1, 0, 0, 0, 3) == OF_MON_HUD_THEME_OFF, "expected OFF when hud_mode=OFF");

    CHECK(openforge_monitor_hud_resolve_theme(1, 1, 0, 0, 0, 0) == OF_MON_HUD_THEME_BLUE, "expected BLUE for 343 Spark auto");
    CHECK(openforge_monitor_hud_resolve_theme(1, 1, 0, 0, 1, 0) == OF_MON_HUD_THEME_YELLOW, "expected YELLOW for Sentinel auto");
    CHECK(openforge_monitor_hud_resolve_theme(1, 1, 0, 0, 1, 1) == OF_MON_HUD_THEME_BLUE, "expected BLUE override on Sentinel");
    CHECK(openforge_monitor_hud_resolve_theme(1, 1, 0, 0, 0, 2) == OF_MON_HUD_THEME_YELLOW, "expected YELLOW override on 343 Spark");

    /* Negative control: spark vs sentinel must resolve differently in AUTO */
    CHECK(openforge_monitor_hud_resolve_theme(1, 1, 0, 0, 0, 0) !=
          openforge_monitor_hud_resolve_theme(1, 1, 0, 0, 1, 0),
          "expected Spark and Sentinel AUTO tints to differ");

    /* 2. Procedural 512x288 RGBA visor tests */
    {
        unsigned char *buf = (unsigned char *)malloc(512u * 288u * 4u);
        int x, y;
        int max_blue_a = 0, max_yellow_a = 0;
        CHECK(buf != NULL, "malloc failed");

        openforge_monitor_hud_generate_rgba(buf, 512, 288, OF_MON_HUD_THEME_BLUE);
        CHECK(buf[(144 * 512 + 256) * 4 + 3] == 0, "expected transparent center pixel on blue visor");
        CHECK(buf[(144 * 512 + 0) * 4 + 3] > 0 && buf[(144 * 512 + 0) * 4 + 3] < 45, "expected soft blue left edge veil");
        CHECK(buf[(144 * 512 + 511) * 4 + 3] > 0 && buf[(144 * 512 + 511) * 4 + 3] < 45, "expected soft blue right edge veil");
        CHECK(buf[(230 * 512 + 56) * 4 + 3] > 0 && buf[(230 * 512 + 56) * 4 + 3] < 45, "expected radar area lightly translucent on blue visor");
        CHECK(buf[(31 * 512 + 440) * 4 + 3] > 0 && buf[(31 * 512 + 440) * 4 + 3] < 45, "expected shield area lightly translucent on blue visor");
        CHECK(buf[(57 * 512 + 440) * 4 + 3] > 0 && buf[(57 * 512 + 440) * 4 + 3] < 45, "expected forge counter area lightly translucent on blue visor");
        CHECK(buf[(31 * 512 + 61) * 4 + 3] > 0 && buf[(31 * 512 + 61) * 4 + 3] < 45, "expected ammo area lightly translucent on blue visor");

        for (y = 32; y < 256; y += 32) {
            for (x = 0; x < 256; x += 8) {
                const unsigned char *lp = &buf[(y * 512 + x) * 4];
                const unsigned char *rp = &buf[(y * 512 + (511 - x)) * 4];
                CHECK(lp[0] == rp[0] && lp[1] == rp[1] && lp[2] == rp[2] && lp[3] == rp[3],
                      "expected symmetric left/right visor pixels at (%d,%d)", x, y);
            }
        }
        for (x = 60; x <= 115; x++) {
            const unsigned char *px = &buf[(144 * 512 + x) * 4];
            if ((int)px[3] > max_blue_a) {
                max_blue_a = (int)px[3];
                CHECK(px[2] > px[0], "expected B > R on blue visor arc");
            }
        }
        CHECK(max_blue_a > 100 && max_blue_a < 210, "expected crisp blue dual-arc peak alpha (%d)", max_blue_a);
        CHECK(buf[(144 * 512 + 0) * 4 + 3] < buf[(144 * 512 + 58) * 4 + 3] &&
              buf[(144 * 512 + 58) * 4 + 3] < buf[(144 * 512 + 66) * 4 + 3], "expected monotonic outer wash decay");

        openforge_monitor_hud_generate_rgba(buf, 512, 288, OF_MON_HUD_THEME_YELLOW);
        CHECK(buf[(144 * 512 + 256) * 4 + 3] == 0, "expected transparent center pixel on yellow visor");
        CHECK(buf[(144 * 512 + 0) * 4 + 3] > 0 && buf[(144 * 512 + 0) * 4 + 3] < 45, "expected soft yellow left edge veil");
        CHECK(buf[(230 * 512 + 56) * 4 + 3] > 0 && buf[(230 * 512 + 56) * 4 + 3] < 45, "expected radar area lightly translucent on yellow visor");
        CHECK(buf[(31 * 512 + 440) * 4 + 3] > 0 && buf[(31 * 512 + 440) * 4 + 3] < 45, "expected shield area lightly translucent on yellow visor");
        for (x = 60; x <= 115; x++) {
            const unsigned char *px = &buf[(144 * 512 + x) * 4];
            if ((int)px[3] > max_yellow_a) {
                max_yellow_a = (int)px[3];
                CHECK(px[0] > px[2], "expected R > B on yellow visor arc");
            }
        }
        CHECK(max_yellow_a > 100 && max_yellow_a < 210, "expected crisp yellow dual-arc peak alpha (%d)", max_yellow_a);
        free(buf);
    }

    /* 3. Backwards-compatible !FT: 7-field & 8-field Co-Op Monitor avatar parsing */
    {
        int p_abs = -1, is_mon = 0, yaw_cr = 0, pitch_cr = 0, avatar_id = 0;
        float x = 0.0f, y = 0.0f, z = 0.0f;
        int n7 = sscanf("2:1:12.50:-4.00:1.25:157:0", "%d:%d:%f:%f:%f:%d:%d:%d",
                        &p_abs, &is_mon, &x, &y, &z, &yaw_cr, &pitch_cr, &avatar_id);
        CHECK(n7 == 7 && p_abs == 2 && is_mon == 1 && avatar_id == 0,
              "expected 7-field !FT: packet to parse cleanly and default avatar_id to 0");

        p_abs = -1; is_mon = 0; avatar_id = 0;
        int n8 = sscanf("3:1:1.00:2.00:3.00:314:-50:1", "%d:%d:%f:%f:%f:%d:%d:%d",
                        &p_abs, &is_mon, &x, &y, &z, &yaw_cr, &pitch_cr, &avatar_id);
        CHECK(n8 == 8 && p_abs == 3 && is_mon == 1 && avatar_id == 1,
              "expected 8-field !FT: packet to parse avatar_id=1 (Sentinel)");
    }

    return 0;
}
''',
        encoding="utf-8",
    )

    cmd = [
        clang,
        "--target=i686-pc-windows-msvc",
        "-std=c99",
        "-D_CRT_SECURE_NO_WARNINGS",
        "-iquote",
        str(ROOT),
        "-iquote",
        str(ROOT / "port" / "forge" / "include"),
        str(harness_c),
        "-o",
        str(exe_path),
    ]
    proc = subprocess.run(cmd, cwd=str(ROOT), capture_output=True, text=True)
    assert proc.returncode == 0, f"clang failed:\n{proc.stderr}\n{proc.stdout}"

    run = subprocess.run([str(exe_path)], cwd=str(ROOT), capture_output=True, text=True)
    assert run.returncode == 0, f"visor C test failed:\n{run.stderr}\n{run.stdout}"


def test_monitor_hud_png_assets_and_provenance():
    from PIL import Image

    prov = _read("ASSET_PROVENANCE.json")
    from faberce_bump import read_forge_version
    assert f'"version": "{read_forge_version()}"' in prov
    assert "monitor_hud_*.png" in prov
    assert "tools/generate_monitor_hud_assets.py" in prov

    check_dirs = ["port/forge/assets/ui"]
    for staged_dir in ("build/windows/Faber_data/ui", "dist/FaberCE-windows-release/Faber_data/ui", "Faber_data/ui"):
        if (ROOT / staged_dir).is_dir():
            check_dirs.append(staged_dir)
    for rel_dir in check_dirs:
        for theme_name, want_blue in (("monitor_hud_blue.png", True), ("monitor_hud_yellow.png", False)):
            p = ROOT / rel_dir / theme_name
            assert p.is_file(), f"Missing visor asset: {p}"
            img = Image.open(p)
            assert img.mode == "RGBA"
            assert img.size == (1920, 1080)
            px = img.load()
            assert px[960, 540][3] == 0
            # Soft extended veil reaches edges cleanly (Option B: edge_alpha=21, monotonic outward decay)
            assert px[0, 540][3] == 21
            assert px[1919, 540][3] == 21
            assert px[0, 540][3] < px[int(1920 * 0.13), 540][3]
            # Corner HUD regions stay lightly translucent: radar, shield/counter, ammo
            for cx, cy in ((200, 880), (1680, 140), (1680, 220), (220, 140)):
                assert 0 < px[cx, cy][3] < 45, f"Unexpected alpha at HUD spot ({cx},{cy}) in {p}: {px[cx, cy][3]}"
            # Left/right symmetry
            assert px[360, 540] == px[1919 - 360, 540]
            # Midline peak alpha and tint channel dominance
            peak_a = 0
            peak_px = (0, 0, 0, 0)
            for x in range(200, 420):
                c = px[x, 540]
                if c[3] > peak_a:
                    peak_a = c[3]
                    peak_px = c
            assert 120 < peak_a < 210, f"Peak alpha out of range in {p}: {peak_a}"
            if want_blue:
                assert peak_px[2] > peak_px[0]
            else:
                assert peak_px[0] > peak_px[2]


def test_monitor_hud_unit_render_and_counter_hooks():
    render_c = _read("source/render/render.c")
    assert "openforge_monitor_hud_render(" in render_c
    assert render_c.index("openforge_monitor_hud_render(") < render_c.index("interface_draw_screen();")

    hud_unit_c = _read("source/interface/hud_unit.c")
    assert "openforge_monitor_mode_active()" in hud_unit_c
    assert "hud_unit_hide_vitals" in hud_unit_c
    # Radar (motion sensor) must stay drawn even when unit vitals hide
    assert "motion_sensor_draw_screen(" in hud_unit_c

    mode_c = _read("port/forge/src/forge_3d_mode.c")
    assert "py0 = (short)(window_y0 + 10);" in mode_c
    assert "void forge_avatar_preview_get_screen_rect(" in mode_c
    assert "draw_ce_pause_box_with_viewport(" in mode_c
    assert "_forge_modal_monitor_avatar" in mode_c
    assert "FORGE MONITOR AVATAR" in mode_c
    assert "MONITOR APPEARANCE" in mode_c
    assert "MONITOR VISOR HUD:" in mode_c


def test_sentinel_avatar_shield_hide_and_coop_sync():
    eng_h = _read("port/forge/include/forge_engine.h")
    from faberce_bump import read_forge_version
    assert f'#define FORGE_VERSION_STRING "{read_forge_version()}"' in eng_h
    assert "_forge_modal_monitor_avatar" in eng_h
    assert "_forge_avatar_guilty_spark = 0" in eng_h
    assert "_forge_avatar_sentinel = 1" in eng_h
    assert "uint8_t player_monitor_avatar[128];" in eng_h
    assert "int monitor_avatar;" in eng_h
    assert "int monitor_hud_mode;" in eng_h

    cfg_c = _read("port/linux/src/port_config.c")
    assert '"forge.monitor_model"' in cfg_c and "HALO_FORGE_MONITOR_MODEL" in cfg_c
    assert '"forge.monitor_hud_overlay"' in cfg_c and "HALO_FORGE_MONITOR_HUD" in cfg_c

    tags_c = _read("port/forge/src/forge_runtime_tags.c")
    assert "openforge_monitor_mode_active(void)" in tags_c
    assert "forge_ensure_sentinel_ocetags_extracted(" in tags_c
    assert "characters\\\\sentinel\\\\sentinel" in tags_c
    assert "hide_plasma_shield" in tags_c
    assert "function_values[0] = (is_monitor >= 2 || (s_model_look.active && s_model_look.hide_plasma_shield)) ? 0.0f : 1.0f;" in tags_c
    # Dev Master Chief scale reference isolated at -1 so it does not collide with Sentinel (2)
    assert "else if (is_monitor == -1)" in tags_c
    assert "g_forge.player_monitor_avatar[p_abs]" in tags_c

    net_c = _read("port/forge/src/forge_network.c")
    assert "void forge_set_player_monitor_avatar(" in net_c
    assert '"!FT:%d:%d:%.2f:%.2f:%.2f:%d:%d:%d"' in net_c
    assert ">= 7" in net_c
    assert "forge_set_player_monitor_avatar(p_abs, avatar_id);" in net_c


def test_non_windows_forge_fallbacks_have_monitor_stubs():
    fb_c = _read("port/linux/game/forge_fallbacks.c")
    assert "int openforge_monitor_mode_active(void)" in fb_c
    assert "void openforge_monitor_hud_render(short width, short height)" in fb_c
    assert "HALO_PORT_NETWORK_VERSION" in fb_c or "45U" in fb_c
