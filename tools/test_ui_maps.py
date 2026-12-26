"""Asset-free tests for custom Xbox (v5) and Custom Edition (v609) ui.map
discovery, strict folder separation, resource-map checks, fallback, theming,
and spinner labels (port/linux/game/ui_maps.c).
"""

from pathlib import Path
import shutil
import struct
import subprocess
import sys

import pytest

ROOT = Path(__file__).resolve().parents[1]
GAME = ROOT / "port/linux/game"
UI_MAPS_C = GAME / "ui_maps.c"
FORMATS_C = GAME / "cache_file_formats.c"

STRICT_FLAGS = ["-Wall", "-Wextra", "-Werror", "-Wno-long-long"]
CE_TAG_CACHE_BASE = 0x40440000
HEADER_BYTES = 0x800
TAG_INDEX_BYTES = 0x28
TAG_INSTANCE_BYTES = 0x20


def fourcc(text: str) -> int:
    return struct.unpack(">I", text.encode("latin-1"))[0]


def find_clang():
    for candidate in (shutil.which("clang"), r"C:\Program Files\LLVM\bin\clang.exe"):
        if candidate and Path(candidate).is_file():
            return candidate
    return None


def target_flag_sets():
    if sys.platform == "win32":
        return [["--target=i686-pc-windows-msvc", "-fuse-ld=lld", "-D_CRT_SECURE_NO_WARNINGS"]]
    return [["-m32"], []]


def build_synthetic_map(
    path: Path,
    version: int,
    scenario_type: int,
    *,
    internal_name: str = "ui",
    opensauce_flags: int = 0,
    resource_groups=(),
    reported_file_length=None,
) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    groups = list(resource_groups) or ["scnr"]
    tag_count = len(groups)
    tag_data_size = TAG_INDEX_BYTES + tag_count * TAG_INSTANCE_BYTES
    actual_file_length = HEADER_BYTES + tag_data_size
    file_length_field = reported_file_length if reported_file_length is not None else actual_file_length

    buf = bytearray(actual_file_length)
    struct.pack_into("<I", buf, 0x00, fourcc("head"))
    struct.pack_into("<i", buf, 0x04, version)
    struct.pack_into("<I", buf, 0x08, file_length_field)
    struct.pack_into("<I", buf, 0x0C, 0)
    struct.pack_into("<I", buf, 0x10, HEADER_BYTES)
    struct.pack_into("<I", buf, 0x14, tag_data_size)

    name_bytes = internal_name.encode("latin-1")[:31]
    buf[0x20 : 0x20 + len(name_bytes)] = name_bytes
    build_bytes = b"01.00.10.0621"
    buf[0x40 : 0x40 + len(build_bytes)] = build_bytes
    struct.pack_into("<h", buf, 0x60, scenario_type)
    struct.pack_into("<I", buf, 0x64, 0x12345678)

    if opensauce_flags:
        struct.pack_into("<I", buf, 0x70, fourcc("yelo"))
        struct.pack_into("<H", buf, 0x76, opensauce_flags)

    struct.pack_into("<I", buf, 0x7FC, fourcc("foot"))

    # Tag index header at 0x800
    struct.pack_into("<I", buf, HEADER_BYTES + 0x00, CE_TAG_CACHE_BASE + TAG_INDEX_BYTES)
    struct.pack_into("<i", buf, HEADER_BYTES + 0x0C, tag_count)
    struct.pack_into("<I", buf, HEADER_BYTES + 0x24, fourcc("tags"))

    for idx, grp in enumerate(groups):
        off = HEADER_BYTES + TAG_INDEX_BYTES + idx * TAG_INSTANCE_BYTES
        struct.pack_into("<I", buf, off + 0x00, fourcc(grp))
        struct.pack_into("<I", buf, off + 0x18, 1 if grp in ("bitm", "snd!", "font", "ustr", "hmt ") else 0)

    path.write_bytes(bytes(buf))
    if reported_file_length is not None and version == 609 and reported_file_length > len(buf):
        with open(path, "r+b") as f:
            f.truncate(reported_file_length)


TEST_DRIVER_C = r"""
#define UI_MAPS_TEST 1
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <wchar.h>

typedef unsigned char boolean;
#include "ui_maps.h"

static int g_custom_edition = 1;
static char g_ui_map[128] = "";
static char g_ui_style[32] = "auto";
static char g_last_log[512] = "";

int config_boolean(const char *name) {
    if (!strcmp(name, "game.custom_edition")) return g_custom_edition;
    return 0;
}

const char *config_string(const char *name) {
    if (!strcmp(name, "display.ui_map")) return g_ui_map;
    if (!strcmp(name, "display.ui_style")) return g_ui_style;
    return "";
}

void platform_log(const char *format, ...) {
    va_list ap;
    va_start(ap, format);
    vsnprintf(g_last_log, sizeof(g_last_log), format, ap);
    va_end(ap);
}

static char *test_alloc(long size) {
    return (char *)malloc((size_t)(size > 0 ? size : 1));
}

static void assert_true(int cond, const char *msg) {
    if (!cond) {
        fprintf(stderr, "ASSERTION FAILED: %s\n", msg);
        exit(1);
    }
}

static void help_ascii(const char *id, char *out, size_t out_size) {
    wchar_t w[256];
    size_t i;
    ui_maps_help_text(id, w, 256);
    for (i = 0; i + 1 < out_size && w[i]; i++) out[i] = (char)w[i];
    out[i] = 0;
}

int main(int argc, char **argv) {
    const char *maps_dir;
    const char *ce_dir;
    const char *ce_inst_dir;
    const char *labels[UI_MAPS_MAXIMUM];
    const char *values[UI_MAPS_MAXIMUM];
    long label_count, value_count, i;
    char help[256];
    char reason[256];
    int idx_default = -1, idx_beta = -1, idx_long_xb = -1;
    int idx_ce_ui = -1, idx_uui = -1, idx_sub = -1, idx_inst = -1, idx_long_ce = -1, idx_opensauce = -1;

    if (argc < 4) {
        fprintf(stderr, "usage: test_driver <maps_dir> <ce_dir> <ce_inst_dir>\n");
        return 2;
    }
    maps_dir = argv[1];
    ce_dir = argv[2];
    ce_inst_dir = argv[3];

    ui_maps_test_set_roots(maps_dir, ce_dir, ce_inst_dir);

    label_count = ui_maps_spinner_populate(0, labels, UI_MAPS_MAXIMUM, test_alloc);
    value_count = ui_maps_spinner_populate(1, values, UI_MAPS_MAXIMUM, test_alloc);
    assert_true(label_count == value_count, "spinner label/value count match");

    for (i = 0; i < label_count; i++) {
        size_t len = strlen(labels[i]);
        assert_true(len <= 18, "spinner label <= 18 chars");
        if (!strcmp(values[i], "")) idx_default = (int)i;
        else if (!strcmp(values[i], "maps/ui_beta")) idx_beta = (int)i;
        else if (!strcmp(values[i], "maps/very_long_custom_xbox_ui_map")) idx_long_xb = (int)i;
        else if (!strcmp(values[i], "custom_maps/ui")) idx_ce_ui = (int)i;
        else if (!strcmp(values[i], "custom_maps/uui")) idx_uui = (int)i;
        else if (!strcmp(values[i], "custom_maps/cool_ui")) idx_sub = (int)i;
        else if (!strcmp(values[i], "custom_maps/ce_install_ui")) idx_inst = (int)i;
        else if (!strcmp(values[i], "custom_maps/super_long_ce_menu_pack")) idx_long_ce = (int)i;
        else if (!strcmp(values[i], "custom_maps/opensauce_ui")) idx_opensauce = (int)i;
        /* Ensure rejected files never appear */
        assert_true(strstr(values[i], "ce_in_maps") == NULL, "CE in maps/ ignored");
        assert_true(strstr(values[i], "xbox_in_ce") == NULL, "Xbox in custom_maps/ ignored");
        assert_true(strstr(values[i], "pc_retail_ui") == NULL, "PC v7 ignored");
        assert_true(strstr(values[i], "mcc_ui") == NULL, "MCC v13 ignored");
        assert_true(strstr(values[i], "sp_level") == NULL, "SP scenario ignored");
        assert_true(strstr(values[i], "mp_level") == NULL, "MP scenario ignored");
        assert_true(strstr(values[i], "deep_ui") == NULL, "2-level deep subfolder ignored");
    }

    assert_true(idx_default == 0, "index 0 is DEFAULT (XBOX)");
    assert_true(!strcmp(labels[idx_default], "DEFAULT (XBOX)"), "default label");
    assert_true(idx_beta > 0 && !strcmp(labels[idx_beta], "UI BETA (XBOX)"), "unique xbox label");
    assert_true(idx_long_xb > 0 && strstr(labels[idx_long_xb], "(XBOX)") && strstr(labels[idx_long_xb], "..."), "long xbox label truncated keeping (XBOX)");
    assert_true(idx_ce_ui > 0 && !strcmp(labels[idx_ce_ui], "UI (CE)"), "CE ui.map disambiguated from Xbox");
    assert_true(idx_uui > 0 && !strcmp(labels[idx_uui], "UUI (CE)"), "CE uui.map");
    assert_true(idx_sub > 0 && !strcmp(labels[idx_sub], "COOL UI (CE)"), "1-level subfolder CE UI map");
    assert_true(idx_inst > 0 && !strcmp(labels[idx_inst], "CE INSTALL UI (CE)"), "ce install dir UI map");
    assert_true(idx_long_ce > 0 && strstr(labels[idx_long_ce], "(CE)") && strstr(labels[idx_long_ce], "..."), "long CE label truncated keeping (CE)");
    assert_true(idx_opensauce > 0, "OpenSauce UI map supported in FaberCE");

    /* Help text: missing resource maps warning vs ready */
    help_ascii("custom_maps/ui", help, sizeof(help));
    assert_true(strstr(help, "Custom Edition v609") != NULL, "CE format in help");
    assert_true(strstr(help, "bitmaps.map") != NULL && strstr(help, "sounds.map") != NULL && strstr(help, "loc.map") != NULL, "missing resource maps listed");

    help_ascii("maps/ui_beta", help, sizeof(help));
    assert_true(strstr(help, "maps/ui_beta.map") != NULL && strstr(help, "Xbox v5") != NULL, "xbox help path & format");

    /* Selection resolution & fallback without resource maps */
    strcpy(g_ui_map, "custom_maps/ui");
    assert_true(!strcmp(ui_maps_selected_level_name(), "levels\\ui\\ui"), "CE missing resources falls back to stock");
    assert_true(ui_maps_last_fallback_reason() != NULL, "fallback reason reported");
    assert_true(ui_maps_last_fallback_reason() == NULL, "fallback reason cleared after read");

    /* Selection of unique Xbox UI map & normalization */
    strcpy(g_ui_map, "maps/ui_beta.map");
    assert_true(!strcmp(ui_maps_selected_level_name(), "levels\\ui\\ui_beta"), "unique xbox map resolved");
    assert_true(ui_maps_selected_playable("levels\\ui\\ui_beta", reason, sizeof(reason)), "unique xbox playable");

    /* Missing map fallback */
    strcpy(g_ui_map, "custom_maps/does_not_exist");
    assert_true(!strcmp(ui_maps_selected_level_name(), "levels\\ui\\ui"), "missing map falls back");
    assert_true(ui_maps_last_fallback_reason() != NULL, "missing map fallback reason");

    /* Style resolution (auto/map/opence) */
    ui_maps_note_active_load("levels\\ui\\ui", 0);
    strcpy(g_ui_style, "auto");
    assert_true(ui_maps_active_is_custom() == 0, "stock not custom");
    assert_true(ui_maps_use_map_style() == 0, "auto -> opence on stock");
    strcpy(g_ui_style, "map");
    assert_true(ui_maps_use_map_style() == 1, "map -> map on stock");
    strcpy(g_ui_style, "opence");
    assert_true(ui_maps_use_map_style() == 0, "opence -> opence on stock");

    ui_maps_note_active_load("levels\\ui\\ui_beta", 0);
    assert_true(ui_maps_active_is_custom() == 1, "ui_beta is custom");
    strcpy(g_ui_style, "auto");
    assert_true(ui_maps_use_map_style() == 1, "auto -> map on custom xbox");
    strcpy(g_ui_style, "opence");
    assert_true(ui_maps_use_map_style() == 0, "opence -> opence on custom xbox");

    /* Now create dummy bitmaps.map/sounds.map/loc.map in ce_dir and re-test CE selection + disabled CE */
    {
        char rpath[512];
        FILE *rf;
        const char *rnames[3] = {"bitmaps.map", "sounds.map", "loc.map"};
        for (i = 0; i < 3; i++) {
            snprintf(rpath, sizeof(rpath), "%s/%s", ce_dir, rnames[i]);
            rf = fopen(rpath, "wb");
            assert_true(rf != NULL, "create resource file");
            fwrite("stub", 1, 4, rf);
            fclose(rf);
        }
    }
    ui_maps_test_set_roots(maps_dir, ce_dir, ce_inst_dir);
    strcpy(g_ui_map, "custom_maps/ui");
    g_custom_edition = 0;
    assert_true(!strcmp(ui_maps_selected_level_name(), "levels\\ui\\ui"), "disabled CE falls back");
    ui_maps_request_reload();
    assert_true(ui_maps_consume_reload_requested() == 1, "reload requested consumed once");
    assert_true(ui_maps_consume_reload_requested() == 0, "reload consumed clears flag");

    g_custom_edition = 1;
    assert_true(!strcmp(ui_maps_selected_level_name(), "custom_maps\\ui"), "CE ui playable once resources present");
    ui_maps_note_active_load("custom_maps\\ui", 0);
    strcpy(g_ui_style, "auto");
    assert_true(ui_maps_use_map_style() == 1, "auto -> map on CE ui");

    help_ascii("custom_maps/ui", help, sizeof(help));
    assert_true(strstr(help, "Warning:") == NULL, "no warning when CE resources present");

    /* Session load failure fallback */
    ui_maps_note_load_failed("custom_maps\\ui");
    assert_true(!strcmp(ui_maps_selected_level_name(), "levels\\ui\\ui"), "failed CE map falls back to stock");
    ui_maps_request_reload();
    assert_true(ui_maps_consume_reload_requested() == 1, "reload clears failed cache");
    assert_true(!strcmp(ui_maps_selected_level_name(), "custom_maps\\ui"), "after reload attempt retries CE ui");

    /* Empty string -> default */
    strcpy(g_ui_map, "");
    assert_true(!strcmp(ui_maps_selected_level_name(), "levels\\ui\\ui"), "empty string -> stock");

    /* ID normalization */
    {
        char norm[128];
        ui_maps_normalize_id("maps\\ui_beta", norm, sizeof(norm));
        assert_true(!strcmp(norm, "maps/ui_beta"), "normalize backslash maps/ui_beta");
        ui_maps_normalize_id("maps/ui_beta.map", norm, sizeof(norm));
        assert_true(!strcmp(norm, "maps/ui_beta"), "normalize .map suffix");
        ui_maps_normalize_id("d:/maps/ui_beta.map", norm, sizeof(norm));
        assert_true(!strcmp(norm, "maps/ui_beta"), "normalize d:/maps/ prefix");
        ui_maps_normalize_id("levels\\ui\\ui_beta", norm, sizeof(norm));
        assert_true(!strcmp(norm, "maps/ui_beta"), "normalize levels\\ui\\ prefix");
        ui_maps_normalize_id("levels\\ui\\ui", norm, sizeof(norm));
        assert_true(!strcmp(norm, ""), "normalize levels\\ui\\ui -> stock empty");
        ui_maps_normalize_id("ui", norm, sizeof(norm));
        assert_true(!strcmp(norm, ""), "normalize ui -> stock empty");
        ui_maps_normalize_id("maps/ui", norm, sizeof(norm));
        assert_true(!strcmp(norm, ""), "normalize maps/ui -> stock empty");
        ui_maps_normalize_id("custom_maps\\pack\\uui.map", norm, sizeof(norm));
        assert_true(!strcmp(norm, "custom_maps/uui"), "normalize subfolder custom_maps collapse");
        strcpy(norm, "custom_maps\\pack\\UI - Copy.map");
        ui_maps_normalize_id(norm, norm, sizeof(norm));
        assert_true(!strcmp(norm, "custom_maps/UI - Copy"), "normalize in-place aliasing");
    }

    /* High-res Xbox v5 (42 MB OK, 130 MB fallback citing 128 MB) & uncapped CE v609 (140 MB OK) */
    g_custom_edition = 1;
    ui_maps_test_set_roots(maps_dir, ce_dir, ce_inst_dir);
    strcpy(g_ui_map, "maps/ui_hd_42mb");
    assert_true(!strcmp(ui_maps_selected_level_name(), "levels\\ui\\ui_hd_42mb"), "42 MB Xbox v5 UI map allowed under 128 MB limit");
    assert_true(ui_maps_selected_playable("levels\\ui\\ui_hd_42mb", reason, sizeof(reason)), "42 MB Xbox v5 UI map playable");
    help_ascii("maps/ui_hd_42mb", help, sizeof(help));
    assert_true(strstr(help, "Warning:") == NULL, "no warning on 42 MB Xbox v5 UI map");

    strcpy(g_ui_map, "maps/ui_over_128mb");
    assert_true(!strcmp(ui_maps_selected_level_name(), "levels\\ui\\ui"), "130 MB Xbox v5 UI map falls back cleanly");
    {
        const char *fb = ui_maps_last_fallback_reason();
        assert_true(fb != NULL && strstr(fb, "128 MB") != NULL, "fallback reason cites 128 MB limit");
    }
    help_ascii("maps/ui_over_128mb", help, sizeof(help));
    assert_true(strstr(help, "128 MB") != NULL, "help text cites 128 MB limit");

    strcpy(g_ui_map, "custom_maps/ui_ce_140mb");
    assert_true(!strcmp(ui_maps_selected_level_name(), "custom_maps\\ui_ce_140mb"), "140 MB Custom Edition v609 UI map stays uncapped");

    /* Theme-linked ui_map & ui_style override display.ui_map non-destructively, including bare stem lookup */
    strcpy(g_ui_map, "");
    ui_maps_test_set_theme_link("ui_hd_42mb", "map");
    assert_true(!strcmp(ui_maps_selected_level_name(), "levels\\ui\\ui_hd_42mb"), "theme-linked bare stem resolves Xbox UI map");
    assert_true(ui_maps_use_map_style(), "theme-linked ui_style=map overrides display.ui_style");
    ui_maps_test_set_theme_link("custom_maps/nonexistent_theme_ui", "opence");
    assert_true(!strcmp(ui_maps_selected_level_name(), "levels\\ui\\ui"), "missing theme-linked UI map falls back to stock ui.map");
    assert_true(!ui_maps_use_map_style(), "theme-linked ui_style=opence overrides display.ui_style");
    /* Disk path resolution for bundling into theme folders */
    {
        char disk_path[512];
        boolean is_def = 0;
        assert_true(!ui_maps_resolve_disk_path("", disk_path, sizeof(disk_path), &is_def) && is_def,
            "empty id reports stock default");
        assert_true(ui_maps_resolve_disk_path("maps/ui_hd_42mb", disk_path, sizeof(disk_path), &is_def) &&
            !is_def && strstr(disk_path, "ui_hd_42mb.map") != NULL,
            "Xbox custom UI map resolves disk path and is not stock");
        assert_true(ui_maps_resolve_disk_path("custom_maps/ui_ce_140mb", disk_path, sizeof(disk_path), &is_def) &&
            !is_def && strstr(disk_path, "ui_ce_140mb.map") != NULL,
            "CE custom UI map resolves disk path and is not stock");
        assert_true(!ui_maps_resolve_disk_path("maps/ui", disk_path, sizeof(disk_path), &is_def) && is_def,
            "stock ui.map reports is_default=TRUE and FALSE so it is never bundled");
    }

    ui_maps_test_set_theme_link("", "");
    assert_true(!strcmp(ui_maps_selected_level_name(), "levels\\ui\\ui"), "clearing theme link restores user setting (stock ui.map)");

    return 0;
}
"""


def test_ui_maps_compiles_strict_gnu89(tmp_path):
    clang = find_clang()
    if clang is None:
        pytest.skip("clang is needed to compile ui_maps.c")
    for target in target_flag_sets():
        obj = tmp_path / "ui_maps.o"
        cmd = [
            clang, *target, "-std=gnu89", *STRICT_FLAGS, "-DUI_MAPS_TEST",
            f"-I{GAME}", "-c", str(UI_MAPS_C), "-o", str(obj),
        ]
        res = subprocess.run(cmd, capture_output=True, text=True)
        if res.returncode == 0:
            return
    pytest.fail(f"ui_maps.c failed strict -std=gnu89 build:\n{res.stdout}\n{res.stderr}")


def test_ui_maps_discovery_separation_fallback_and_theming(tmp_path):
    clang = find_clang()
    if clang is None:
        pytest.skip("clang is needed to compile ui_maps test driver")

    driver_c = tmp_path / "test_driver.c"
    driver_c.write_text(TEST_DRIVER_C, encoding="utf-8")
    exe = tmp_path / ("test_ui_maps.exe" if sys.platform == "win32" else "test_ui_maps")

    compiled = False
    errors = []
    for target in target_flag_sets():
        cmd = [
            clang, *target, "-std=gnu89", *STRICT_FLAGS, "-DUI_MAPS_TEST",
            f"-I{GAME}", str(FORMATS_C), str(UI_MAPS_C), str(driver_c), "-o", str(exe),
        ]
        res = subprocess.run(cmd, capture_output=True, text=True)
        if res.returncode == 0:
            compiled = True
            break
        errors.append(res.stdout + res.stderr)
    if not compiled:
        pytest.fail("Could not build test_ui_maps driver:\n" + "\n".join(errors))

    maps_dir = tmp_path / "maps"
    ce_dir = tmp_path / "custom_maps"
    ce_inst_dir = tmp_path / "h_maps"

    # Valid Xbox v5 UI maps in maps/ (including unique name with internal name "ui")
    build_synthetic_map(maps_dir / "ui.map", 5, 2, internal_name="ui")
    build_synthetic_map(maps_dir / "ui_beta.map", 5, 2, internal_name="ui")
    build_synthetic_map(maps_dir / "ui_hd_42mb.map", 5, 2, internal_name="ui", reported_file_length=0x02A00000)
    build_synthetic_map(maps_dir / "ui_over_128mb.map", 5, 2, internal_name="ui", reported_file_length=0x08200000)
    build_synthetic_map(maps_dir / "very_long_custom_xbox_ui_map.map", 5, 2, internal_name="ui")
    build_synthetic_map(maps_dir / "sp_level.map", 5, 0, internal_name="a10")
    build_synthetic_map(maps_dir / "mp_level.map", 5, 1, internal_name="bloodgulch")
    # Strict separation: CE / v7 / v13 in maps/ MUST be ignored
    build_synthetic_map(maps_dir / "ce_in_maps.map", 609, 2, internal_name="ui")
    build_synthetic_map(maps_dir / "pc_retail_ui.map", 7, 2, internal_name="ui")
    build_synthetic_map(maps_dir / "mcc_ui.map", 13, 2, internal_name="ui")

    # Valid CE v609 UI maps in custom_maps/, 1-level subfolder, and ce_inst_dir
    build_synthetic_map(
        ce_dir / "ui.map", 609, 2, internal_name="ui",
        resource_groups=["bitm", "snd!", "font"],
    )
    build_synthetic_map(ce_dir / "ui_ce_140mb.map", 609, 2, internal_name="ui", reported_file_length=0x08C00000)
    build_synthetic_map(ce_dir / "uui.map", 609, 2, internal_name="ui")
    build_synthetic_map(ce_dir / "pack" / "cool_ui.map", 609, 2, internal_name="ui")
    build_synthetic_map(ce_dir / "pack" / "sub" / "deep_ui.map", 609, 2, internal_name="ui")
    build_synthetic_map(ce_dir / "super_long_ce_menu_pack.map", 609, 2, internal_name="ui")
    build_synthetic_map(ce_inst_dir / "ce_install_ui.map", 609, 2, internal_name="ui")
    # Strict separation & rejections in custom_maps/
    build_synthetic_map(ce_dir / "xbox_in_ce.map", 5, 2, internal_name="ui")
    build_synthetic_map(ce_dir / "pc_retail_ui.map", 7, 2, internal_name="ui")
    build_synthetic_map(ce_dir / "mcc_ui.map", 13, 2, internal_name="ui")
    build_synthetic_map(ce_dir / "opensauce_ui.map", 609, 2, internal_name="ui", opensauce_flags=1)
    build_synthetic_map(ce_dir / "sp_level.map", 609, 0, internal_name="a10")
    build_synthetic_map(ce_dir / "mp_level.map", 609, 1, internal_name="bloodgulch")

    run = subprocess.run([str(exe), str(maps_dir), str(ce_dir), str(ce_inst_dir)], capture_output=True, text=True)
    if run.returncode != 0:
        pytest.fail(f"test_driver failed (code {run.returncode}):\n{run.stdout}\n{run.stderr}")
