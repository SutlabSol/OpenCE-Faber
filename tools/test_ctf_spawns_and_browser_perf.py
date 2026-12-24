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
