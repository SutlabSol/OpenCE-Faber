"""Regression checks for standard CTF spawn preservation and Server Browser performance fixes."""

from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def _read(rel: str) -> str:
    return (ROOT / rel).read_text(encoding="utf-8", errors="replace")


def test_non_forge_mode_does_not_overwrite_scenario_spawns():
    src = _read("port/forge/src/forge_3d_mode.c")
    marker = "if (s_non_forge_state_scen != scen)"
    idx = src.index(marker)
    block = src[idx : idx + 500]
    assert "forge_load_saved_map_state_if_present" in block
    assert "forge_init_map_scenario_entities" not in block


def test_forge_spawn_sync_preserves_original_data_and_never_stamps_all_on_type1():
    eng_h = _read("port/forge/include/forge_engine.h")
    assert "orig_spawn_types[4]" in eng_h
    assert "has_orig_spawn_data" in eng_h

    src = _read("port/forge/src/forge_3d_mode.c")
    fn_start = src.index("static void sync_live_player_spawns_to_scenario(void)")
    fn_end = src.index("static char const *forge_ff_spawn_type_label")
    fn = src[fn_start:fn_end]
    assert "inst->has_orig_spawn_data" in fn
    assert "sp->type0 = inst->orig_spawn_types[0];" in fn
    assert "sp->type1 = inst->orig_spawn_types[1];" in fn
    assert "sp->type2 = inst->orig_spawn_types[2];" in fn
    assert "sp->type3 = inst->orig_spawn_types[3];" in fn
    assert "sp->type1 = 12;" not in fn
    assert "sp->type1 = mode_type;" in fn or "sp->type0 = (mode_type != 12) ? mode_type : 13;" in fn


def test_forge_spawn_import_checks_all_four_game_types():
    src = _read("port/forge/src/forge_3d_mode.c")
    fn_start = src.index("/* Load scenario player starting locations")
    fn = src[fn_start : fn_start + 2200]
    assert "t0 == 0 && t1 == 0 && t2 == 0 && t3 == 0" in fn
    assert "inst->orig_spawn_types[3] = t3;" in fn
    assert "inst->has_orig_spawn_data = 1;" in fn


def test_lobby_generation_counter_and_mutations():
    p2p_h = _read("port/linux/src/p2p.h")
    assert "unsigned long p2p_lobby_generation(void);" in p2p_h

    lobby_c = _read("port/linux/src/p2p_lobby.c")
    assert "unsigned long p2p_lobby_generation(void)" in lobby_c
    assert lobby_c.count("lobby_touch();") >= 10


def test_browser_updates_throttled_and_end_always_stops_browsing():
    mf = _read("port/linux/game/menu_functions.c")
    assert "p2p_lobby_generation()" in mf
    assert "lobby_browser.last_poll_time" in mf
    assert "lobby_browser.ui_dirty" in mf

    end_start = mf.index("static void lobby_browser_end(void)")
    end_fn = mf[end_start : end_start + 260]
    assert "if (multiplayer.mode == _multiplayer_mode_server_browser)" not in end_fn
    assert "p2p_lobby_browse(FALSE);" in end_fn

    name_start = mf.index("static void map_display_name(char const *map_name, wchar_t *text)")
    name_fn = mf[name_start : name_start + 2200]
    assert name_fn.count("custom_edition_maps_display_index(map_name)") == 1


def test_custom_edition_display_index_avoids_uncached_disk_scans():
    src = _read("port/linux/game/custom_edition_maps.c")
    fn_start = src.index("short custom_edition_maps_display_index(")
    fn_end = src.index("boolean custom_edition_maps_campaign(")
    fn = src[fn_start:fn_end]
    assert "map_share_game_map_version(level_name, &version)" in fn
    assert fn.index("map_share_game_map_version") < fn.index("custom_edition_map_file_path")


def test_p2p_lock_not_held_for_dtls_keygen_or_brokers_read():
    p2p_c = _read("port/linux/src/p2p.c")
    th_start = p2p_c.index("static DWORD WINAPI p2p_thread(")
    th_head = p2p_c[th_start : th_start + 2200]
    assert "posix_dtls_fingerprint" in th_head
    assert th_head.index("posix_dtls_fingerprint") < th_head.index("pthread_mutex_lock(&p2p_lock)")

    sig_c = _read("port/linux/src/p2p_signal.c")
    st_start = sig_c.index("void p2p_signal_start(void)")
    st_head = sig_c[st_start : st_start + 900]
    unlock_idx = st_head.index("pthread_mutex_unlock(&p2p_lock);")
    brokers_idx = st_head.index("brokers_list(list, sizeof(list));")
    lock_idx = st_head.index("pthread_mutex_lock(&p2p_lock);", brokers_idx)
    assert unlock_idx < brokers_idx < lock_idx


def test_browse_disposes_orphaned_host_server():
    src = _read("source/interface/ui_widget_event_handler_functions.c")
    fn_start = src.index("boolean ui_widget_port_browse(")
    fn = src[fn_start : fn_start + 450]
    assert "global_network_game_server_get()" in fn
    assert "dispose_global_network_game_server();" in fn
    assert "dispose_global_network_game_client();" in fn


def test_custom_edition_flg1_cache_is_multi_entry():
    src = _read("port/linux/game/custom_edition_cache.c")
    assert "CUSTOM_EDITION_FLG1_CACHE_SIZE 256" in src
    assert "custom_edition_flg1_cache[CUSTOM_EDITION_FLG1_CACHE_SIZE]" in src
    assert "flg1_cache_slot(" in src
    assert "csmemset(custom_edition_flg1_cache, 0, sizeof(custom_edition_flg1_cache));" in src


def test_p2p_lobby_snapshot_lock_and_nonblocking_reads():
    lobby_c = _read("port/linux/src/p2p_lobby.c")
    assert "lobby_snapshot_lock" in lobby_c
    assert "lobby_snapshot_publish(" in lobby_c
    assert "p2p_lobby_master_batch_begin(void)" in lobby_c
    assert "p2p_lobby_master_batch_end(void)" in lobby_c
    assert "lobby_consume_shown(void)" in lobby_c

    for fn_name in ("p2p_lobby_games(", "p2p_lobby_hidden_games(", "p2p_lobby_shown("):
        start = lobby_c.index(fn_name)
        body = lobby_c[start : start + 500]
        assert "lobby_snapshot_lock" in body
        assert "p2p_lock" not in body

    brokers_start = lobby_c.index("int p2p_lobby_brokers_reached(void)")
    brokers_body = lobby_c[brokers_start : brokers_start + 120]
    assert "p2p_lock" not in brokers_body
    assert "p2p_signal_connected()" in brokers_body

    upd_start = lobby_c.index("static void update_browsing(void)")
    upd_end = lobby_c.index("void p2p_lobby_probed(", upd_start)
    upd_body = lobby_c[upd_start:upd_end]
    unlock_idx = upd_body.index("pthread_mutex_unlock(&p2p_lock);")
    hash_idx = upd_body.index("signing_key_hash(listing.key, key_hash)")
    relock_idx = upd_body.index("pthread_mutex_lock(&p2p_lock);", hash_idx)
    assert unlock_idx < hash_idx < relock_idx

    ml = _read("port/linux/src/master_list.c")
    assert "p2p_lobby_master_batch_begin();" in ml
    assert "p2p_lobby_master_batch_end();" in ml

    disc = _read("port/linux/src/p2p_discord.c")
    d_start = disc.index("posix_discord_connect();")
    d_window = disc[d_start - 80 : d_start + 80]
    assert "pthread_mutex_unlock(&p2p_lock);" in d_window
    assert "pthread_mutex_lock(&p2p_lock);" in d_window


def test_stock_xbox_map_lookup_and_browser_dirty_gating():
    ui_src = _read("source/interface/ui_widget_event_handler_functions.c")
    assert "short ui_widget_port_xbox_multiplayer_maps(" in ui_src

    mf = _read("port/linux/game/menu_functions.c")
    for fn_name in (
        "static void map_display_name(",
        "static int lobby_browser_map_state(",
        "short menu_map_display_index(",
        "static void lobby_map_show(",
    ):
        start = mf.index(fn_name)
        body = mf[start : start + 1400]
        assert "ui_widget_port_xbox_multiplayer_maps(&names)" in body

    spv3_start = mf.index("static char const *browser_resolve_spv3_map(")
    spv3_body = mf[spv3_start : spv3_start + 450]
    assert "custom_edition_map_file_present(" not in spv3_body

    mod_start = mf.index("static void lobby_browser_modern_update(struct widget_instance *list)")
    mod_end = mf.index("static void lobby_browser_update(struct widget_instance *list)", mod_start)
    mod_body = mf[mod_start:mod_end]
    assert "if (modern_ui_dirty)" in mod_body
    assert "browser_layout(list, view, layout_dirty);" in mod_body

    cls_start = mod_end
    cls_end = mf.index("static boolean lobby_browser_join(", cls_start)
    cls_body = mf[cls_start:cls_end]
    arrows_idx = cls_body.index("lobby_browser_sort_arrows(list);")
    focus_idx = cls_body.index("browser_focus(list, browser_chosen_row(FALSE));")
    assert arrows_idx < focus_idx
    assert "last_ui_column" in cls_body

    ml = _read("port/linux/game/menu_lobby.c")
    assert "menu_map_thumbnail_index(view->map_display_index," in ml

