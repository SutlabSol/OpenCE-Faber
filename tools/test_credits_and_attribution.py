"""Regression checks for FaberCE v2.29.0 source attribution, transitive credits,
Windows license staging, and in-game scrollable Credits UI wiring.

Run:
    python -m pytest -q tools/test_credits_and_attribution.py
"""

from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def _read(rel: str) -> str:
    return (ROOT / rel).read_text(encoding="utf-8")


def test_every_third_party_directory_is_credited_in_docs_and_ingame():
    credits_md = _read("CREDITS.MD")
    credits_c = _read("port/linux/game/faber_credits.c")
    third_party_dirs = sorted(
        p.name for p in (ROOT / "port/third_party").iterdir() if p.is_dir()
    )
    assert len(third_party_dirs) >= 22
    for name in third_party_dirs:
        assert name in credits_md, f"third_party/{name} missing from CREDITS.MD"
        assert name in credits_c, f"third_party/{name} missing from faber_credits.c"


def test_all_direct_and_transitive_attributions_present_in_md_and_c():
    credits_md = _read("CREDITS.MD")
    credits_c = _read("port/linux/game/faber_credits.c")

    required_attributions = [
        "Mota-lev",
        "SutlabSol",
        "OpenCE",
        "Bungie",
        "Gearbox",
        "GulchCE",
        "chestahh",
        "OpenH1",
        "g0atbutt",
        "Chimera",
        "SnowyMouse",
        "Invader",
        "OpenSauce",
        "Kornman00",
        "PeterRichardsonGolf",
        "Nielk1",
        "SDL",
        "WebView2",
        "Kenney",
        "Rose on Toast",
        "Lucide",
        "Cole Bemis",
        "Feather",
        "Roger White",
        "Newtown",
        "Overpass",
        "Delve Withrington",
        "Al. Lopez",
        "AL2009man",
        "Surge AI",
        "Timothy Lottes",
        "Krzysztof Narkowicz",
        "Polyphony Digital",
        "NinjaMilez",
        "MrBruh",
        "Aerocatia",
        "ORION",
        "saulob",
        "pugzysixtyfour",
        "puginatux",
    ]
    for token in required_attributions:
        assert token in credits_md, f"Missing attribution '{token}' in CREDITS.MD"
        assert token in credits_c, f"Missing attribution '{token}' in faber_credits.c"


def test_runtime_tag_catalogs_not_overwritten_by_source_credits():
    faber_cat = _read("Faber_data/credits.md")
    forge_cat = _read("port/forge/assets/credits.md")
    assert "Native Xbox Map Tag Catalog" in faber_cat
    assert "Native Xbox Map Tag Catalog" in forge_cat
    assert "Indexed natively from Xbox maps" in faber_cat
    assert "Indexed natively from Xbox maps" in forge_cat


def test_credits_menu_wiring_and_version_sync():
    eng_h = _read("port/forge/include/forge_engine.h")
    credits_c = _read("port/linux/game/faber_credits.c")
    credits_h = _read("port/linux/include/faber_credits.h")
    uiw_c = _read("source/interface/ui_widget.c")
    int_c = _read("source/interface/interface.c")
    hs_c = _read("source/hs/hs.c")
    lp_mode = _read("port/linux/game/launchpad_mode.c")
    lp_art = _read("port/linux/src/launchpad_art.c")
    lp_xml = _read("port/assets/menus/ce/main_menu.launchpad.xml")
    pe_xml = _read("port/assets/menus/ce/main_menu.settings_select.player_setup.player_profile_edit.xml")
    mt_c = _read("port/linux/game/menu_tags.c")
    mf_c = _read("port/linux/game/menu_functions.c")
    plat_h = _read("port/linux/src/platform.h")
    sdl_c = _read("port/linux/src/sdl_platform.c")
    xin_c = _read("port/linux/src/xinput_sdl.c")
    wb_py = _read("tools/windows_build.py")

    assert '#define FORGE_VERSION_STRING "2.29.0"' in eng_h
    assert '#define FABER_CREDITS_VERSION "2.29.0"' in credits_c

    for sym in (
        "faber_credits_open",
        "faber_credits_close",
        "faber_credits_toggle",
        "faber_credits_is_open",
        "faber_credits_is_blocking_input",
        "faber_credits_update",
        "faber_credits_draw",
        "faber_credits_handle_pointer",
    ):
        assert sym in credits_h and sym in credits_c

    assert "faber_credits_handle_pointer" in uiw_c
    assert "faber_credits_draw()" in uiw_c
    assert "faber_credits_draw()" in int_c
    assert "faber_credits_close()" in lp_mode
    assert '"port credits open"' in mt_c and '"port credits open"' in mf_c
    assert "faber_credits_open()" in mf_c
    assert "hs_credits" in hs_c and '"credits"' in hs_c
    assert "btn_credits_0" in lp_art and "btn_credits_1" in lp_art
    assert "btn_credits" in lp_xml and 'run="port credits open"' in lp_xml
    assert 'run="port credits open"' in pe_xml
    assert "platform_credits_poll_keys" in plat_h and "platform_credits_poll_keys" in sdl_c
    assert "platform_credits_poll_gamepad" in plat_h and "platform_credits_poll_gamepad" in xin_c
    assert "faber_credits_is_blocking_input()" in xin_c

    for lic_dst in (
        "gt7-tone-mapping-LICENSE.txt",
        "kcp-LICENSE.txt",
        "musl-math-COPYRIGHT.txt",
        "qrcodegen-LICENSE.txt",
        "smaa-LICENSE.txt",
        "stb-LICENSE.txt",
        "stb-vorbis-LICENSE.txt",
        "tomlc17-LICENSE.txt",
        "Newtown-LICENSE.txt",
        "Kenney-LICENSE.txt",
    ):
        assert lic_dst in wb_py, f"Missing staged license {lic_dst} in windows_build.py"
