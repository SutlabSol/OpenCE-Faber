"""Unit tests for the isolated FaberCE self-updater logic (port/linux/src/updater.c)
and SemVer build number encoding (tools/linux_build.py)."""

import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
sys.path.insert(0, str(ROOT))

from tools import linux_build  # noqa: E402
import mcc_test_support  # noqa: E402
from harness import function  # noqa: E402


HARNESS_C = r"""
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define SDL_strcasecmp _stricmp
#define SDL_strncasecmp _strnicmp
#else
#include <strings.h>
#define SDL_strcasecmp strcasecmp
#define SDL_strncasecmp strncasecmp
#endif

#define UPDATE_PLATFORM "windows"
#define HALO_BUILD_FLAVOR "release"
#define UPDATE_REPOSITORY "SutlabSol/OpenCE-Faber"
#define UPDATE_ASSET "FaberCE-windows-release.zip"
#ifndef HALO_UPDATE_CHANNEL
#define HALO_UPDATE_CHANNEL "stable"
#endif

static const char *stub_faber_repo = "";
static const char *stub_legacy_repo = "";
static const char *stub_channel = "";

static const char *config_string(const char *name)
{
    if (!strcmp(name, "update.faber_repository"))
        return stub_faber_repo;
    if (!strcmp(name, "update.repository"))
        return stub_legacy_repo;
    if (!strcmp(name, "update.channel"))
        return stub_channel;
    return "";
}

static void platform_log(const char *fmt, ...)
{
    (void)fmt;
}

#include "updater_under_test.inc"

#define ASSERT_EQ_LONG(a, b) do { \
    long _a = (a), _b = (b); \
    if (_a != _b) { fprintf(stderr, "line %d: %ld != %ld\n", __LINE__, _a, _b); return 1; } \
} while (0)

#define ASSERT_EQ_INT(a, b) do { \
    int _a = (a), _b = (b); \
    if (_a != _b) { fprintf(stderr, "line %d: %d != %d\n", __LINE__, _a, _b); return 1; } \
} while (0)

#define ASSERT_STR_EQ(a, b) do { \
    const char *_a = (a), *_b = (b); \
    if (strcmp(_a, _b) != 0) { fprintf(stderr, "line %d: '%s' != '%s'\n", __LINE__, _a, _b); return 1; } \
} while (0)

int main(void)
{
    char url[512];
    char tag[64];
    long net_ver = 0;
    char only_halo[2][256];
    char faber_zip[3][256];

    /* 1. SemVer parsing (including -testing / pre-release / +build suffixes) */
    ASSERT_EQ_LONG(parse_release_version_number("v2.6.1"), 20601L);
    ASSERT_EQ_LONG(parse_release_version_number("2.6.10"), 20610L);
    ASSERT_EQ_LONG(parse_release_version_number("v2.7.0"), 20700L);
    ASSERT_EQ_INT(parse_release_version_number("v2.6.10") < parse_release_version_number("v2.7.0"), 1);
    ASSERT_EQ_LONG(parse_release_version_number("v2.10.0"), 21000L);
    ASSERT_EQ_LONG(parse_release_version_number("v3.1.0-testing"), 30100L);
    ASSERT_EQ_LONG(parse_release_version_number("v3.2.0-testing"), 30200L);
    ASSERT_EQ_LONG(parse_release_version_number("v3.2.1-rc.1"), 30201L);
    ASSERT_EQ_LONG(parse_release_version_number("v3.2.0+meta"), 30200L);
    ASSERT_EQ_LONG(parse_release_version_number("v3.2.0-"), 0L);
    ASSERT_EQ_LONG(parse_release_version_number("v3.2.0abc"), 0L);
    ASSERT_EQ_LONG(parse_release_version_number("build-435"), 0L);
    ASSERT_EQ_LONG(parse_release_version_number("build-99999"), 0L);
    ASSERT_EQ_LONG(parse_release_version_number("invalid"), 0L);
    ASSERT_EQ_LONG(parse_release_version_number("2.100.0"), 0L);

    /* 2. Repository & channel isolation */
    stub_legacy_repo = "OpenCommunityEdition/OpenCE";
    stub_faber_repo = "";
    ASSERT_STR_EQ(get_configured_update_repo(), "SutlabSol/OpenCE-Faber");

    stub_faber_repo = "OpenCommunityEdition/OpenCE";
    ASSERT_STR_EQ(get_configured_update_repo(), "SutlabSol/OpenCE-Faber");

    stub_faber_repo = "opencommunityedition/opence";
    ASSERT_STR_EQ(get_configured_update_repo(), "SutlabSol/OpenCE-Faber");

    stub_faber_repo = "MyFork/OpenCE-Faber";
    ASSERT_STR_EQ(get_configured_update_repo(), "MyFork/OpenCE-Faber");

    stub_channel = "";
    ASSERT_STR_EQ(get_configured_update_channel(), "stable");
    stub_channel = "testing";
    ASSERT_STR_EQ(get_configured_update_channel(), "testing");
    stub_channel = "PRERELEASE";
    ASSERT_STR_EQ(get_configured_update_channel(), "testing");
    stub_channel = "stable";
    ASSERT_STR_EQ(get_configured_update_channel(), "stable");
    stub_channel = "bogus";
    ASSERT_STR_EQ(get_configured_update_channel(), "stable");

    /* 2b. Multi-release JSON parsing (/releases?per_page=15 vs /releases/latest) */
    {
        const char *releases_arr =
            "["
            "  {\"tag_name\":\"v9.9.9-testing\",\"draft\":true,\"prerelease\":true,"
            "   \"assets\":[{\"browser_download_url\":\"https://example.com/FaberCE-windows-release.zip\"}],"
            "   \"body\":\"draft release\"},"
            "  {\"tag_name\":\"v3.9.0-testing\",\"draft\":false,\"prerelease\":true,"
            "   \"assets\":[{\"browser_download_url\":\"https://example.com/halo-windows-release.zip\"}],"
            "   \"body\":\"wrong asset\"},"
            "  {\"tag_name\":\"v3.2.5-testing\",\"draft\":false,\"prerelease\":true,"
            "   \"body\":\"Notes with {braces} and \\\"tag_name\\\":\\\"v8.8.8\\\" and \\\"draft\\\":true and Network version: 44\","
            "   \"assets\":[{\"browser_download_url\":\"https://example.com/FaberCE-windows-release.zip\"}]},"
            "  {\"tag_name\":\"v2.27.3\",\"draft\":false,\"prerelease\":false,"
            "   \"body\":\"Stable release\\nNetwork version: 43\","
            "   \"assets\":[{\"browser_download_url\":\"https://example.com/FaberCE-windows-release.zip\"}]}"
            "]";

        ASSERT_EQ_LONG(updater_parse_release_json(releases_arr, 1, tag, sizeof(tag), url, sizeof(url), &net_ver), 30205L);
        ASSERT_STR_EQ(tag, "v3.2.5-testing");
        ASSERT_STR_EQ(url, "https://example.com/FaberCE-windows-release.zip");
        ASSERT_EQ_LONG(net_ver, 44L);

        ASSERT_EQ_LONG(updater_parse_release_json(releases_arr, 0, tag, sizeof(tag), url, sizeof(url), &net_ver), 22703L);
        ASSERT_STR_EQ(tag, "v2.27.3");
        ASSERT_EQ_LONG(net_ver, 43L);
    }
    {
        const char *tie_arr =
            "["
            "  {\"tag_name\":\"v3.3.0-testing\",\"draft\":false,\"prerelease\":true,"
            "   \"assets\":[{\"browser_download_url\":\"https://example.com/pre/FaberCE-windows-release.zip\"}]},"
            "  {\"tag_name\":\"v3.3.0\",\"draft\":false,\"prerelease\":false,"
            "   \"assets\":[{\"browser_download_url\":\"https://example.com/stable/FaberCE-windows-release.zip\"}]}"
            "]";
        ASSERT_EQ_LONG(updater_parse_release_json(tie_arr, 1, tag, sizeof(tag), url, sizeof(url), &net_ver), 30300L);
        ASSERT_STR_EQ(tag, "v3.3.0");
        ASSERT_STR_EQ(url, "https://example.com/stable/FaberCE-windows-release.zip");
    }
    {
        const char *single_pre =
            "{\"tag_name\":\"v3.2.0-testing\",\"draft\":false,\"prerelease\":true,"
            "\"assets\":[{\"browser_download_url\":\"https://example.com/FaberCE-windows-release.zip\"}]}";
        ASSERT_EQ_LONG(updater_parse_release_json(single_pre, 0, tag, sizeof(tag), url, sizeof(url), &net_ver), 0L);
        ASSERT_EQ_LONG(updater_parse_release_json(single_pre, 1, tag, sizeof(tag), url, sizeof(url), &net_ver), 30200L);
        ASSERT_STR_EQ(tag, "v3.2.0-testing");
    }

    /* 3. Asset URL selection */
    ASSERT_EQ_INT(updater_select_asset_url(
        "{\"assets\":["
        "{\"browser_download_url\":\"https://example.com/FaberCE-windows-release-symbols.zip\"},"
        "{\"browser_download_url\":\"https://example.com/FaberCE-windows-debug.zip\"},"
        "{\"browser_download_url\":\"https://example.com/FaberCE-windows-release.zip\"}"
        "]}", url, sizeof(url)), 1);
    ASSERT_STR_EQ(url, "https://example.com/FaberCE-windows-release.zip");

    ASSERT_EQ_INT(updater_select_asset_url(
        "{\"assets\":[{\"browser_download_url\":\"https://example.com/halo-windows-release.zip\"}]}",
        url, sizeof(url)), 0);

    ASSERT_EQ_INT(updater_select_asset_url(
        "{\"assets\":[{\"browser_download_url\":\"https://example.com/FaberCE-windows-release-symbols.zip\"}]}",
        url, sizeof(url)), 0);

    /* 4. zip_name_allowed */
    ASSERT_EQ_INT(zip_name_allowed("FaberCE.exe"), 1);
    ASSERT_EQ_INT(zip_name_allowed("SDL3.dll"), 1);
    ASSERT_EQ_INT(zip_name_allowed("FaberOnlineLite.dll"), 1);
    ASSERT_EQ_INT(zip_name_allowed("brokers.txt"), 1);
    ASSERT_EQ_INT(zip_name_allowed("masters.txt"), 1);
    ASSERT_EQ_INT(zip_name_allowed("init.txt.example"), 1);
    ASSERT_EQ_INT(zip_name_allowed("gametypes/btb_slayer.toml"), 1);
    ASSERT_EQ_INT(zip_name_allowed("Faber_data/ui/forge_ui.xml"), 1);
    ASSERT_EQ_INT(zip_name_allowed("Faber_data/credits.md"), 1);
    ASSERT_EQ_INT(zip_name_allowed("LICENSE.txt"), 1);
    ASSERT_EQ_INT(zip_name_allowed("jsmn-LICENSE.txt"), 1);

    ASSERT_EQ_INT(zip_name_allowed("halo.exe"), 0);
    ASSERT_EQ_INT(zip_name_allowed("HALO.EXE"), 0);
    ASSERT_EQ_INT(zip_name_allowed("halo.pdb"), 0);
    ASSERT_EQ_INT(zip_name_allowed("config.toml"), 0);
    ASSERT_EQ_INT(zip_name_allowed("init.txt"), 0);
    ASSERT_EQ_INT(zip_name_allowed("maps/bloodgulch.map"), 0);
    ASSERT_EQ_INT(zip_name_allowed("custom_maps/bigass.map"), 0);
    ASSERT_EQ_INT(zip_name_allowed("mcc_maps/pack/m.map"), 0);
    ASSERT_EQ_INT(zip_name_allowed("saves/profile/save.bin"), 0);
    ASSERT_EQ_INT(zip_name_allowed("replays/film.ocreplay"), 0);
    ASSERT_EQ_INT(zip_name_allowed("mods/pack/mod.toml"), 0);
    ASSERT_EQ_INT(zip_name_allowed("Faber_data/saves/x.bin"), 0);
    ASSERT_EQ_INT(zip_name_allowed("Faber_data/cached_tags/xbox_cache/a10.map"), 0);
    ASSERT_EQ_INT(zip_name_allowed("Faber_data/cached_tags/xbox_pack.bin"), 0);
    ASSERT_EQ_INT(zip_name_allowed("Faber_data/cached_tags/xbox_pack.idx"), 0);
    ASSERT_EQ_INT(zip_name_allowed("Faber_data/custom_tags/tag.ftag"), 0);
    ASSERT_EQ_INT(zip_name_allowed("Faber_data/custom_bmp/thumb.bmp"), 0);
    ASSERT_EQ_INT(zip_name_allowed("Faber_data/device_identity.txt"), 0);
    ASSERT_EQ_INT(zip_name_allowed("../evil.dll"), 0);
    ASSERT_EQ_INT(zip_name_allowed("bad\\path.txt"), 0);

    /* 5. Mandatory FaberCE.exe payload gate */
    strcpy(only_halo[0], "halo.exe");
    strcpy(only_halo[1], "SDL3.dll");
#ifdef _WIN32
    ASSERT_EQ_INT(updater_zip_has_faber_exe(only_halo, 2), 0);
#endif
    strcpy(faber_zip[0], "SDL3.dll");
    strcpy(faber_zip[1], "Faber_data/credits.md");
    strcpy(faber_zip[2], "FaberCE.exe");
    ASSERT_EQ_INT(updater_zip_has_faber_exe(faber_zip, 3), 1);

    return 0;
}
"""


def test_default_faber_build_number_semver():
    import re
    header = (ROOT / "port/forge/include/forge_engine.h").read_text(encoding="utf-8")
    m = re.search(r'#define\s+FORGE_VERSION_STRING\s+"(\d+)\.(\d+)\.(\d+)"', header)
    assert m is not None
    expected = str(int(m.group(1)) * 10000 + int(m.group(2)) * 100 + int(m.group(3)))
    assert linux_build._default_faber_build_number() == expected


def test_updater_suppression_env_flag():
    upd_c = (ROOT / "port/linux/src/updater.c").read_text(encoding="utf-8")
    assert "HALO_DISABLE_SELF_UPDATE" in upd_c
    assert "updater_disabled_by_env" in upd_c
    assert "if (updater_disabled_by_env())" in upd_c
    assert "update: not looked for: disabled by HALO_DISABLE_SELF_UPDATE" in upd_c
    cfg_c = (ROOT / "port/linux/src/port_config.c").read_text(encoding="utf-8")
    assert '"update.channel"' in cfg_c
    assert '"HALO_UPDATE_CHANNEL"' in cfg_c


def test_build_update_channel_detection(monkeypatch):
    monkeypatch.delenv("HALO_UPDATE_CHANNEL", raising=False)
    monkeypatch.delenv("GITHUB_REF_NAME", raising=False)
    monkeypatch.delenv("GITHUB_REF", raising=False)
    branch = subprocess.run(
        ["git", "rev-parse", "--abbrev-ref", "HEAD"],
        cwd=ROOT,
        capture_output=True,
        text=True,
        check=False,
    ).stdout.strip()
    expected = "testing" if "testing" in branch.lower() else "stable"
    assert linux_build.build_update_channel() == expected
    assert f'HALO_UPDATE_CHANNEL=\\"{expected}\\"' in linux_build.updater_defines(True)

    monkeypatch.setenv("HALO_UPDATE_CHANNEL", "stable")
    assert linux_build.build_update_channel() == "stable"
    monkeypatch.setenv("HALO_UPDATE_CHANNEL", "testing")
    assert linux_build.build_update_channel() == "testing"

    monkeypatch.delenv("HALO_UPDATE_CHANNEL", raising=False)
    monkeypatch.setenv("GITHUB_REF_NAME", "main")
    assert linux_build.build_update_channel() == "stable"
    monkeypatch.setenv("GITHUB_REF_NAME", "v3.8.2")
    assert linux_build.build_update_channel() == "stable"
    monkeypatch.setenv("GITHUB_REF_NAME", "v3.8.2-testing")
    assert linux_build.build_update_channel() == "testing"

    monkeypatch.delenv("GITHUB_REF_NAME", raising=False)
    monkeypatch.setenv("GITHUB_REF", "refs/heads/main")
    assert linux_build.build_update_channel() == "stable"
    monkeypatch.setenv("GITHUB_REF", "refs/heads/testing")
    assert linux_build.build_update_channel() == "testing"


def test_updater_c_logic(tmp_path):
    updater_src = (ROOT / "port/linux/src/updater.c").read_text(encoding="latin-1")
    funcs = [
        "updater_repo_allowed",
        "get_configured_update_repo",
        "get_configured_update_channel",
        "updater_str_has_prefix_ci",
        "updater_contains_ci",
        "zip_name_allowed",
        "updater_zip_has_faber_exe",
        "parse_release_version_number",
        "updater_find_bounded",
        "updater_select_asset_url_n",
        "updater_select_asset_url",
        "json_skip_ws",
        "json_skip_string",
        "json_skip_value",
        "updater_extract_release_fields",
        "updater_parse_release_json",
    ]
    extracted = "\n".join(function(updater_src, name) for name in funcs) + "\n"
    (tmp_path / "updater_under_test.inc").write_text(extracted, encoding="utf-8")
    harness_src = tmp_path / "updater_test.c"
    harness_src.write_text(HARNESS_C, encoding="utf-8")
    exe = mcc_test_support.compile_tool(tmp_path, [harness_src])
    result = subprocess.run([str(exe)], capture_output=True, text=True, check=False)
    assert result.returncode == 0, f"stdout={result.stdout}\nstderr={result.stderr}"
