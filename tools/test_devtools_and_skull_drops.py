"""Regression tests for Home DevTools hotkey and single-drop-per-mission skull rules (v3.16.2)."""

from pathlib import Path
import re


ROOT = Path(__file__).resolve().parent.parent
FORGE_3D_C = ROOT / "port" / "forge" / "src" / "forge_3d_mode.c"
SKULLS_C = ROOT / "port" / "linux" / "game" / "skulls.c"


def test_devtools_modal_uses_home_hotkey_not_f7():
    src = FORGE_3D_C.read_text(encoding="utf-8", errors="replace")

    # Dev Commands modal must not use VK_F7 anywhere
    assert "VK_F7" not in src
    assert "[F7] CLOSE" not in src
    assert "[HOME] CLOSE" in src

    # Both non-Forge and Forge update branches poll VK_HOME
    assert src.count("GetAsyncKeyState(VK_HOME)") == 2
    assert src.count("_forge_modal_dev_commands") >= 6

    # Non-Forge local session must not steal Home when Credits/UI Editor/Social/Guide are active
    m = re.search(
        r"Handle Dev Commands & F6/Home even in non-Forge.*?if \(!g_forge_session_enabled\)(.*?)return;\s*\}",
        src,
        re.DOTALL,
    )
    assert m is not None
    non_forge_block = m.group(1)
    assert "faber_credits_is_blocking_input()" in non_forge_block
    assert "ui_live_editor_active()" in non_forge_block
    assert "faber_guide_is_open()" in non_forge_block
    assert "faber_social_is_typing()" in non_forge_block


def test_skulls_cannot_drop_twice_in_single_campaign_mission():
    src = SKULLS_C.read_text(encoding="utf-8", errors="replace")

    assert "static boolean s_legendary_carrier_dropped_this_run = FALSE;" in src
    assert "static struct skull_set s_dropped_this_mission;" in src

    # Reset only on level load / new map (running_skulls_reset), not on checkpoint revert
    reset_m = re.search(
        r"static void running_skulls_reset\(void\)\s*\{(.*?)\n\}",
        src,
        re.DOTALL,
    )
    assert reset_m is not None
    reset_body = reset_m.group(1)
    assert "s_legendary_carrier_dropped_this_run = FALSE;" in reset_body
    assert "s_dropped_this_mission = skull_set_none();" in reset_body

    # skull_drop blocks any skull already dropped this mission and records new drops
    drop_m = re.search(
        r"static void skull_drop\(long unit_index, int skull, long left, short odds\)\s*\{(.*?)\n\}",
        src,
        re.DOTALL,
    )
    assert drop_m is not None
    drop_body = drop_m.group(1)
    assert "skull_set_has(&s_dropped_this_mission, skull)" in drop_body
    assert "skull_set_add(&s_dropped_this_mission, skull);" in drop_body

    # Super-Elite promotion is blocked after first drop and Thunderstorm fallback is guarded
    assert "!s_legendary_carrier_dropped_this_run" in src
    assert "s_legendary_carrier_wanted = FALSE;" in src
    assert "s_legendary_carrier_dropped_this_run = TRUE;" in src
    assert "!skull_set_has(&s_dropped_this_mission, candidate)" in src
    assert "carrier_skull == NONE && !skull_set_has(&s_dropped_this_mission, _skull_thunderstorm)" in src
    assert "if (carrier_skull != NONE)" in src
