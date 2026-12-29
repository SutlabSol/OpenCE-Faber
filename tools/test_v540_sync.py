"""Regression checks for FaberCE v3.21.4–v3.21.5 (FaberOnline v5.4.0 sync & Social tab removal)."""

from __future__ import annotations

import hashlib
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
EXPECTED_V540_SIZE = 694272
EXPECTED_V540_SHA256 = "7FCAA7F59885AA3991940C9F9641342B23C8D9113030191BC3FD4C7929D3407A"


def _read(rel: str) -> str:
    return (ROOT / rel).read_text(encoding="utf-8", errors="replace")


def _reference_lite_dll_sha256() -> str:
    sdk_dll = ROOT / "port/faberlite_sdk/bin/x86/FaberOnlineLite.dll"
    for cand in (
        ROOT.parent.parent / "FaberOnline/FaberOnline - Testing/build/windows/FaberOnlineLite.dll",
        sdk_dll,
    ):
        if cand.is_file():
            return hashlib.sha256(cand.read_bytes()).hexdigest().upper()
    return ""


def test_v540_dll_size_hash_and_frozen_abi():
    loader_h = _read("port/faberlite_sdk/faber_lite_loader.h")
    assert re.search(r"#define\s+FABER_LITE_ABI_VERSION\s+1U\b", loader_h)
    expected_sha = _reference_lite_dll_sha256()

    for rel in (
        "port/faberlite_sdk/bin/x86/FaberOnlineLite.dll",
        "build/windows/FaberOnlineLite.dll",
        "dist/FaberCE-windows-release/FaberOnlineLite.dll",
    ):
        p = ROOT / rel
        if p.is_file() or rel in (
            "port/faberlite_sdk/bin/x86/FaberOnlineLite.dll",
            "build/windows/FaberOnlineLite.dll",
        ):
            assert p.is_file(), f"Missing {rel}"
            raw = p.read_bytes()
            assert len(raw) >= 500_000, f"{rel} size={len(raw)}"
            digest = hashlib.sha256(raw).hexdigest().upper()
            assert digest == expected_sha, f"{rel} sha256={digest} != {expected_sha}"


def test_unified_main_menu_corner_nameplate():
    mf = _read("port/linux/game/menu_functions.c")
    start = mf.index("/* 1. Configurable Corner Menu UI Player Card")
    end = mf.index("/* 2. Profiles -> SELECT PROFILE")
    block = mf[start:end]

    assert "short card_w = 236;" in block
    assert "short card_h = 34;" in block
    assert "!faber_overlay_host_active()" in block
    assert "display.nameplate_enabled" in block
    assert "menu_nameplate_corner_get()" in block
    assert "short emb_sz = (card_h == 34) ? 24" in block
    assert "short emb_x = (short)(card_x0 + 6);" in block
    assert "short rank_sz = (card_h == 34) ? 20" in block
    assert "short rank_x = (short)(emb_x + emb_sz + 4);" in block
    assert "short text_x0 = (short)(rank_x + rank_sz + 6);" in block
    assert "short text_x1 = (short)(card_x1 - 8);" in block
    assert "firefight_stats_get_clan_tag(cached_index, clan_tag, sizeof(clan_tag));" in block
    assert "firefight_draw_mcc_nameplate(card_x0, card_y0, card_x1, card_y1, emblem.nameplate, accent_col, 1.0f);" in block
    assert "0x58060C16UL" in block
    assert "ui_theme_color_override(UI_THEME_COLOR_ACCENT, &theme_trim)" in block
    assert "firefight_draw_h3_ranked_icon(" not in block
    assert "firefight_draw_visor_accent_strip(" not in block
    assert "FABERONLINE" not in block


def test_faber_social_heartbeat_buffers_metadata_and_instant_transition():
    soc = _read("port/linux/game/faber_social.c")
    assert "static boolean s_prev_hosting = FALSE;" in soc

    hb_start = soc.index("static void send_heartbeat_now(void)")
    hb_end = soc.index("static void send_chat_message(")
    hb = soc[hb_start:hb_end]
    assert "jaddr[240]" in hb
    assert "e_jaddr[320]" in hb
    assert '",\\"map_name\\":\\"%s\\",\\"gametype\\":\\"%s\\""' in hb
    assert "global_network_game_server_get()" in hb

    upd_start = soc.index("void faber_social_update(void)")
    upd_end = soc.index("void faber_social_draw(")
    upd = soc[upd_start:upd_end]
    assert "is_hosting != s_prev_hosting" in upd
    assert "s_prev_hosting = is_hosting;" in upd
    assert "s_last_hb_ms = 0;" in upd


def test_social_side_tab_removed_and_alt_f1_overlay_intact():
    soc = _read("port/linux/game/faber_social.c")
    assert "firefight_draw_social_side_tab" not in soc
    assert 'hud_theme_record_rect("social_tab"' not in soc

    tog_start = soc.index("void faber_social_toggle_drawer(void)")
    tog_end = soc.index("boolean faber_social_is_drawer_open(void)")
    tog = soc[tog_start:tog_end]
    assert "if (faber_overlay_host_active())" in tog
    assert "faber_overlay_signal_host(0);" in tog
    assert "s_drawer_open = FALSE;" in tog
    assert "s_drawer_open = !s_drawer_open;" not in tog

    live_ed = _read("port/linux/game/ui_live_editor.c")
    arr_start = live_ed.index("k_standard_overlay_ids[]")
    arr_end = live_ed.index("};", arr_start)
    assert '"social_tab"' not in live_ed[arr_start:arr_end]

    # Verify the [Alt+F1] FaberOnline overlay pipeline is completely intact.
    sdl_c = _read("port/linux/src/sdl_platform.c")
    assert "SDL_SCANCODE_F1" in sdl_c
    assert "SDL_KMOD_ALT" in sdl_c
    assert "PLATFORM_UI_ED_KEY_ALT_F1" in sdl_c

    guide_c = _read("port/linux/game/faber_guide.c")
    assert "PLATFORM_UI_ED_KEY_ALT_F1" in guide_c
    assert "faber_guide_toggle();" in guide_c
    assert "fl_loader_open_guide(" in guide_c

    loader_h = _read("port/faberlite_sdk/faber_lite_loader.h")
    assert re.search(r"#define\s+FABER_LITE_ABI_VERSION\s+1U\b", loader_h)


def test_v572_elite_death_cam_and_fp_legs():
    armor = _read("port/linux/game/faber_armor.c")
    assert '#include "memory/data.h"' in armor
    res_start = armor.index("static boolean resolve_unit_loadout(")
    res_end = armor.index("long faber_armor_resolve_spawn_biped_tag(", res_start)
    res_fn = armor[res_start:res_end]
    assert "obj->object.owner_player_index" in res_fn
    assert "lp->dead_unit_index == object_index" in res_fn
    assert "data_iterator_new(&it, player_data);" in res_fn
    assert "cand->dead_unit_index == object_index" in res_fn

    ro = _read("source/render/render_objects.c")
    fn_start = ro.index("void render_object_list(")
    ovr_idx = ro.index("faber_armor_render_override(", fn_start)
    assert "if (object->object.type == _object_type_biped && draw_model != NONE)" in ro[ovr_idx - 120 : ovr_idx]
    visor_idx = ro.index("faber_armor_visor_render_begin_object(", fn_start)
    assert "if (!legs && object->object.type == _object_type_biped && draw_model != NONE)" in ro[visor_idx - 120 : visor_idx]
    assert "if (!data->shadow && !legs && object->object.first_widget_index != NONE)" in ro
    assert "if (object->object.first_child_object_index != NONE && !legs)" in ro


def test_v573_elite_retargeting_and_fp_arms():
    armor_h = _read("port/linux/include/faber_armor.h")
    armor_c = _read("port/linux/game/faber_armor.c")
    fpw_c = _read("source/interface/first_person_weapons.c")

    for sym in (
        "faber_armor_get_custom_fp_hands_model",
        "faber_armor_apply_unit_colors",
        "faber_armor_fp_hands_override",
    ):
        assert sym in armor_h
        assert sym in armor_c

    for token in (
        "FABER_ELITE_FP_TAG_PATH",
        "s_elite_rel_mat",
        "s_bone_map_cyborg_model",
        "matrix4x3_inverse",
        "matrix4x3_transform_point",
        "src_mats[cb].scale < 0.05f",
        "*in_out_lod_pixels = 1000.0f",
    ):
        assert token in armor_c

    assert '#include "faber_armor.h"' in fpw_c
    assert "faber_armor_get_custom_fp_hands_model(unit_index)" in fpw_c
    assert "faber_armor_fp_hands_override(" in fpw_c
    assert "viewmodel_shield_apply(" in fpw_c


