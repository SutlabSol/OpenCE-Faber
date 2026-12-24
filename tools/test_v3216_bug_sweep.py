"""Regression checks for FaberCE v3.21.6 (Alt+F1 quit-menu fix & full bug sweep)."""

from __future__ import annotations

from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def _read(rel: str) -> str:
    return (ROOT / rel).read_text(encoding="utf-8", errors="replace")


def test_alt_f1_and_shift_tab_swallowed_and_focus_lost_clears_input():
    plat_h = _read("port/linux/src/platform.h")
    assert "PLATFORM_UI_ED_KEY_SHIFT_TAB" in plat_h

    sdl_c = _read("port/linux/src/sdl_platform.c")
    assert "alt_f1_swallowed" in sdl_c
    assert "shift_tab_swallowed" in sdl_c
    assert sdl_c.index("binding_capture == _binding_capture_waiting") < sdl_c.index("case SDL_SCANCODE_F7:")
    fl = sdl_c[sdl_c.index("case SDL_EVENT_WINDOW_FOCUS_LOST:") : sdl_c.index("case SDL_EVENT_WINDOW_FOCUS_GAINED:")]
    assert "memset(keys_pressed, 0, sizeof(keys_pressed));" in fl
    assert "mouse_buttons_down = 0;" in fl
    assert "case 8:  sc = SDL_SCANCODE_F8; break;" in sdl_c
    assert "case 9:  sc = SDL_SCANCODE_F9; break;" in sdl_c

    xinp = _read("port/linux/src/xinput_sdl.c")
    assert "k[SDL_SCANCODE_F1] && !k[SDL_SCANCODE_LALT] && !k[SDL_SCANCODE_RALT]" in xinp
    assert "k[SDL_SCANCODE_TAB] && !k[SDL_SCANCODE_LSHIFT] && !k[SDL_SCANCODE_RSHIFT]" in xinp

    guide = _read("port/linux/game/faber_guide.c")
    assert "PLATFORM_UI_ED_KEY_SHIFT_TAB" in guide
    assert "faber_social_is_typing()" in guide
    assert "halo_menu_text_typing()" in guide

    lp = _read("port/linux/game/launchpad_mode.c")
    assert "faber_social_is_typing()" in lp
    assert "ui_live_editor_active()" in lp


def test_chat_typing_live_editor_typing_and_browser_fixes():
    ed_h = _read("port/linux/game/ui_live_editor.h")
    ed_c = _read("port/linux/game/ui_live_editor.c")
    assert "int ui_live_editor_is_typing(void);" in ed_h
    assert "int ui_live_editor_is_typing(void)" in ed_c
    assert "!faber_social_has_active_invite()" in ed_c

    xinp = _read("port/linux/src/xinput_sdl.c")
    assert "faber_social_is_typing() || ui_live_editor_is_typing()" in xinp
    assert "faber_social_is_chat_open() || faber_social_is_typing() || faber_social_recently_closed_esc()" in xinp

    mf = _read("port/linux/game/menu_functions.c")
    assert "static short browser_chosen_row(boolean modern)" in mf
    assert "view->selected = browser_chosen_row(TRUE);" in mf
    assert "int newer = lobby_browser.cached_hidden_newer;" in mf
    assert "last_ui_join_stage" in mf
    assert "any_visible_probing" in mf
    assert "platform_halo_key_is_down(_key_escape)" in mf

    soc = _read("port/linux/game/faber_social.c")
    assert "if (srv && show_pres && s_local_status == _social_status_online)" in soc
    assert "faber_social_nameplate_at_corner" in soc
    assert "[F10]" not in soc or "Set a Clan Tag (/clan TAG or [Alt+F1]) first" in soc


def test_forge_spawns_tag_validate_req_skulls_and_recast_fixes():
    fg_c = _read("port/forge/src/forge_3d_mode.c")
    assert "void forge_3d_reset_map_statics(void)" in fg_c
    assert "inst->pad_inst & 0x7Fu" in fg_c
    assert "scen->players.address == s_live_sp_buf" in fg_c
    assert "scen->netgame_flags.address == s_live_nf_buf" in fg_c
    assert "s_dev_modal_just_opened = 1;" in fg_c

    fh_c = _read("port/forge/src/forge_hooks.c")
    assert "forge_3d_reset_map_statics();" in fh_c
    assert "memset(g_forge.live_instances, 0, sizeof(g_forge.live_instances));" in fh_c

    cb_c = _read("port/forge/src/forge_cache_builder.c")
    assert "dst->type1 = read_s16(" in cb_c
    assert "dst->type3 = read_s16(" in cb_c

    ts_c = _read("port/linux/game/tag_schema_scenario.c")
    assert "flag->type != 15" in ts_c
    assert "TAG_SCHEMA_CHECK(netgame_flag_check)" in ts_c

    hud_c = _read("port/linux/game/firefight_hud.c")
    assert "render.camera.window_bounds.y1 - render.camera.window_bounds.y0" in hud_c
    assert "s_req_scale = (full_scale > 0.0f) ? (scale / full_scale) : 1.0f;" in hud_c

    sk_c = _read("port/linux/game/skulls.c")
    init_blk = sk_c[sk_c.index("void skulls_initialize_for_new_map(void)") :]
    assert "running_skulls_reset();" in init_blk
    rev_blk = sk_c[sk_c.index("void skulls_game_state_reverted(void)") : sk_c.index("void skulls_game_state_loaded(void)")]
    assert "s_dropped_this_mission = skull_set_union(run.taken, lying);" in rev_blk

    sp_c = _read("port/linux/game/firefight_spawner.c")
    assert "g_dropship_squad_subtype_count = 0;" in sp_c
    clr_blk = sp_c[sp_c.index("void firefight_spawner_clear_active_wave_enemies(void)") : sp_c.index("void firefight_spawner_rescue_stuck_stragglers(void)")]
    assert "ff_state.active_dropship.payload_deployed = TRUE;" in clr_blk

    net_c = _read("port/linux/game/firefight_network.c")
    assert "ff_sync_countdown_short(&ff_state.downed_ticks[pe.slot], pe.downed_ticks, first);" in net_c

    rh_c = _read("port/linux/game/recast_halo.c")
    assert "s_last_tick_time != NONE && now < s_last_tick_time" in rh_c
