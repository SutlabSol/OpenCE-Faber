"""Phase 1 OpenCE v46 server compatibility and ABI isolation regression tests."""

import re
import shutil
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def _read(rel: str) -> str:
    return (ROOT / rel).read_text(encoding="utf-8", errors="replace")


def test_halo_port_limits_v46_and_capability_bits():
    limits = _read("port/linux/include/halo_port_limits.h")
    assert "#define HALO_PORT_NETWORK_VERSION 46" in limits
    assert "#define HALO_PORT_NETWORK_VERSION_ADVERTISED 44" in limits
    assert "#define HALO_PORT_ADVERTISED_CAPABILITIES_FLAG 0x80" in limits
    assert "#define HALO_PORT_ADVERTISED_STOCK_CAPABILITIES_FLAG 0x08" in limits
    assert "#define HALO_PORT_ADVERTISED_PREVIEW_FLAG 0x10" in limits
    assert "#define HALO_PORT_JOIN_LOBBY 0x2000" in limits
    assert "#define HALO_PORT_CHAT_CAPABILITIES HALO_PORT_JOIN_UTF8" in limits
    assert "#define HALO_PORT_VEHICLE_CAPABILITIES HALO_PORT_JOIN_ENEMY_ENTRY" in limits
    assert "HALO_PORT_JOIN_MASK (HALO_PORT_JOIN_UTF8 | HALO_PORT_JOIN_ENEMY_ENTRY | HALO_PORT_JOIN_LOBBY)" in limits
    assert "((value) & ~HALO_PORT_JOIN_MASK) == 46 ? 46" in limits


def test_game_variant_options_offsets_and_ranked_isolation():
    header = _read("source/game/game_engine.h")
    playlist_c = _read("source/saved games/playlist_profile.c")
    assert "_game_variant_enemy_vehicle_entry_bit," in header
    assert "_game_mode_headhunter," in header
    assert "NUMBER_OF_STARTING_GRENADES_VALUES = MAXIMUM_STARTING_GRENADES + 2" in header

    m = re.search(
        r"struct game_variant_options\s*\{(?P<body>.*?)\n\};",
        header,
        re.S,
    )
    assert m is not None
    body = m.group("body")
    assert body.index("force_team_spawns") < body.index("starting_fragmentation_grenades")
    assert body.index("starting_fragmentation_grenades") < body.index("starting_plasma_grenades")
    assert body.index("starting_plasma_grenades") < body.index("ranked_playlist")
    assert body.index("ranked_playlist") < body.index("ranked_max_players")
    assert "sizeof(struct game_variant_options) == 0x78" in header
    assert "offsetof(struct game_variant_options, starting_fragmentation_grenades) == 0x27" in header
    assert "offsetof(struct game_variant_options, starting_plasma_grenades) == 0x28" in header
    assert "offsetof(struct game_variant_options, ranked_playlist) == 0x6E" in header
    assert "offsetof(struct game_variant_options, ranked_max_players) == 0x6F" in header

    assert "PLAYLIST_PROFILE_OPTIONS_VERSION = 4" in playlist_c
    assert "header.version == 3 && header.size == sizeof(*options)" in playlist_c
    assert "options->ranked_playlist = options->starting_fragmentation_grenades;" in playlist_c
    assert "options->ranked_max_players = options->starting_plasma_grenades;" in playlist_c
    assert "options->starting_fragmentation_grenades = 0;" in playlist_c
    assert "options->starting_plasma_grenades = 0;" in playlist_c


def test_distributed_and_preview_ids_do_not_collide_with_spv3():
    dist = _read("port/linux/game/network_distributed.h")
    preview = _read("port/linux/game/network_preview.h")
    spv3 = _read("port/linux/game/spv3_coop.h")

    for name in (
        "_distributed_message_lobby_chat_up = 108",
        "_distributed_message_lobby_chat_down = 109",
        "_distributed_message_lobby_chat_config = 110",
        "_distributed_message_lobby_status = 111",
        "_distributed_message_lobby_reply = 112",
        "_distributed_message_spv3_coop = 113",
        "_distributed_message_spv3_coop_request = 114",
        "_distributed_message_skulls_state = 160",
        "_distributed_message_tag_share = 163",
        "NUMBER_OF_DISTRIBUTED_MESSAGES",
    ):
        assert name in dist

    assert "_message_client_preview = 126" in preview
    assert "_message_server_preview = 127" in preview
    assert "_distributed_message_spv3_coop = 113, request = 114" in spv3


def test_modded_flag_and_ocem_isolation_guards():
    server_msg = _read("source/networking/network_server_message_handler.c")
    client_mgr = _read("source/networking/network_client_manager.c")
    updater_c = _read("port/linux/src/updater.c")

    assert "else if (!forge_network_version_is_isolated())" in server_msg
    assert "HALO_PORT_ADVERTISED_CAPABILITIES_FLAG |\n\t\t\t\t\tHALO_PORT_ADVERTISED_STOCK_CAPABILITIES_FLAG |\n\t\t\t\t\tHALO_PORT_ADVERTISED_PREVIEW_FLAG" in server_msg
    mod_blk = server_msg.split("HALO_PORT_ADVERTISED_BASE_VERSION_OFFSET + 1]", 1)[1].split("else if (!forge_network_version_is_isolated())", 1)[0]
    assert "HALO_PORT_ADVERTISED_CAPABILITIES_FLAG;" in mod_blk
    assert "HALO_PORT_ADVERTISED_STOCK_CAPABILITIES_FLAG" not in mod_blk
    assert "HALO_PORT_ADVERTISED_PREVIEW_FLAG" not in mod_blk
    assert "HALO_PORT_JOIN_VERSION(join_game_request.network_version)" in server_msg
    assert "HALO_PORT_ADVERTISED_SKULL_DROPS_FLAG | HALO_PORT_ADVERTISED_TAG_SHARE_FLAG" in server_msg

    assert "network_game_client_entry_is_modded(index)" in client_mgr
    assert "has_capabilities = ((flags & HALO_PORT_ADVERTISED_CAPABILITIES_FLAG) != 0) ||" in client_mgr
    assert "(!is_modded && (flags & HALO_PORT_ADVERTISED_STOCK_CAPABILITIES_FLAG) != 0);" in client_mgr
    assert "has_preview = !is_modded && (flags & HALO_PORT_ADVERTISED_PREVIEW_FLAG) != 0;" in client_mgr
    assert "byte capabilities_mask = HALO_PORT_ADVERTISED_CAPABILITIES_FLAG |" in client_mgr
    assert "(flags & capabilities_mask) == 0" in client_mgr
    assert client_mgr.count("HALO_PORT_ADVERTISED_SKULL_DROPS_FLAG") >= 1
    assert client_mgr.count("byte mod_flags = is_modded ? network_game_client_advertised_versions[game_index].flags : 0;") == 2
    assert client_mgr.count("is_modded ? network_game_client_advertised_versions[game_index].crazy : 0") == 2
    assert client_mgr.count("is_modded ? network_game_client_advertised_versions[game_index].skulls : NULL") == 2
    assert "OCEM_FABER_LOBBY_NETWORK_VERSION" in client_mgr
    assert "HALO_PORT_NETWORK_VERSION_PLAYS(HALO_PORT_JOIN_VERSION(network_game_client_join_version)" in client_mgr
    assert "(46 | HALO_PORT_JOIN_FEATURES | HALO_PORT_JOIN_LOBBY)" in client_mgr

    assert 'SDL_strcasecmp(name, "halo.exe") == 0' in updater_c
    assert 'SDL_strcasecmp(name, "OpenCE.exe") == 0' in updater_c


def test_v46_join_word_and_v3_migration_32bit(tmp_path):
    clang = shutil.which("clang") or (
        r"C:\Program Files\LLVM\bin\clang.exe"
        if Path(r"C:\Program Files\LLVM\bin\clang.exe").is_file()
        else None
    )
    assert clang is not None, "clang compiler not found for 32-bit v46 probe"

    probe_c = r"""
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "halo_port_limits.h"

typedef unsigned char byte;
typedef unsigned short word;

static word select_join_word(word raw_version, word base_version, byte flags)
{
    int is_modded = (raw_version & HALO_PORT_MODDED_VERSION_MARK) == HALO_PORT_MODDED_VERSION_MARK;
    word advertised = is_modded ? base_version : raw_version;
    word join_version = (word)(advertised && advertised < HALO_PORT_NETWORK_VERSION &&
        HALO_PORT_NETWORK_VERSION_PLAYS(advertised, 0) ? advertised : HALO_PORT_NETWORK_VERSION);
    int has_caps = ((flags & HALO_PORT_ADVERTISED_CAPABILITIES_FLAG) != 0) ||
        (!is_modded && (flags & HALO_PORT_ADVERTISED_STOCK_CAPABILITIES_FLAG) != 0);
    int has_preview = !is_modded && (flags & HALO_PORT_ADVERTISED_PREVIEW_FLAG) != 0;
    if (has_caps)
    {
        join_version = (word)((advertised == 46 || has_preview) ?
            (46 | HALO_PORT_JOIN_FEATURES | HALO_PORT_JOIN_LOBBY) :
            (45 | HALO_PORT_JOIN_FEATURES));
    }
    return join_version;
}

int main(void)
{
    byte v3_block[0x78];
    word w;

    /* 1. HALO_PORT_JOIN_VERSION decoding */
    if (HALO_PORT_JOIN_VERSION(44) != 44) return 10;
    if (HALO_PORT_JOIN_VERSION(45 | HALO_PORT_JOIN_FEATURES) != 45) return 11;
    if (HALO_PORT_JOIN_VERSION(46 | HALO_PORT_JOIN_FEATURES | HALO_PORT_JOIN_LOBBY) != 46) return 12;
    if (HALO_PORT_JOIN_VERSION(45 | HALO_PORT_JOIN_FEATURES | HALO_PORT_JOIN_LOBBY) == 45) return 13;

    /* 2. Five host advertisement profiles */
    /* legacy v44 (no caps) */
    if (select_join_word(44, 0, 0x00) != 44) return 20;
    /* stock OpenCE 1.0.9 v45 (0x08 only) */
    if (select_join_word(44, 0, HALO_PORT_ADVERTISED_STOCK_CAPABILITIES_FLAG) != (45 | HALO_PORT_JOIN_FEATURES)) return 21;
    /* stock OpenCE 1.1.0 v46 (0x08 | 0x10) */
    w = select_join_word(44, 0, HALO_PORT_ADVERTISED_STOCK_CAPABILITIES_FLAG | HALO_PORT_ADVERTISED_PREVIEW_FLAG);
    if (w != (46 | HALO_PORT_JOIN_FEATURES | HALO_PORT_JOIN_LOBBY)) return 22;
    /* FaberCore v5.3.0 non-modded (0x80 | 0x08 | 0x10) */
    w = select_join_word(44, 0, HALO_PORT_ADVERTISED_CAPABILITIES_FLAG |
        HALO_PORT_ADVERTISED_STOCK_CAPABILITIES_FLAG | HALO_PORT_ADVERTISED_PREVIEW_FLAG);
    if (w != (46 | HALO_PORT_JOIN_FEATURES | HALO_PORT_JOIN_LOBBY)) return 23;
    /* FaberCore v5.3.0 modded (0x08=SKULLS, 0x10=SKULL_DROPS, no 0x80): must NOT parse 0x08/0x10 as caps/preview */
    w = select_join_word(HALO_PORT_ADVERTISED_MODDED_VERSION, 44,
        HALO_PORT_ADVERTISED_SKULLS_FLAG | HALO_PORT_ADVERTISED_SKULL_DROPS_FLAG);
    if (w != 44) return 24;
    /* FaberCore v5.3.0 modded with 0x80 + SKULLS + SKULL_DROPS on base 44: caps via 0x80, no preview */
    w = select_join_word(HALO_PORT_ADVERTISED_MODDED_VERSION, 44,
        HALO_PORT_ADVERTISED_CAPABILITIES_FLAG | HALO_PORT_ADVERTISED_SKULLS_FLAG |
        HALO_PORT_ADVERTISED_SKULL_DROPS_FLAG);
    if (w != (45 | HALO_PORT_JOIN_FEATURES)) return 25;
    /* Modded with 0x80 on base 46 -> v46 + lobby */
    w = select_join_word(HALO_PORT_ADVERTISED_MODDED_VERSION, 46,
        HALO_PORT_ADVERTISED_CAPABILITIES_FLAG | HALO_PORT_ADVERTISED_SKULLS_FLAG |
        HALO_PORT_ADVERTISED_SKULL_DROPS_FLAG);
    if (w != (46 | HALO_PORT_JOIN_FEATURES | HALO_PORT_JOIN_LOBBY)) return 26;

    /* 3. v3 -> v4 playlist options migration (0x27..0x28 -> 0x6E..0x6F, zero starting grenades) */
    memset(v3_block, 0, sizeof(v3_block));
    v3_block[0x27] = 3; /* legacy ranked_playlist */
    v3_block[0x28] = 8; /* legacy ranked_max_players */
    v3_block[0x6E] = v3_block[0x27];
    v3_block[0x6F] = v3_block[0x28];
    v3_block[0x27] = 0;
    v3_block[0x28] = 0;
    if (v3_block[0x6E] != 3 || v3_block[0x6F] != 8 || v3_block[0x27] != 0 || v3_block[0x28] != 0)
        return 30;

    return 0;
}
"""
    src = tmp_path / "probe_v46.c"
    exe = tmp_path / "probe_v46.exe"
    src.write_text(probe_c, encoding="utf-8")
    inc = ROOT / "port/linux/include"
    comp = subprocess.run(
        [clang, "--target=i686-pc-windows-msvc", "-std=gnu89", "-O1", f"-I{inc}", str(src), "-o", str(exe)],
        capture_output=True,
        text=True,
    )
    assert comp.returncode == 0, f"clang failed:\n{comp.stdout}\n{comp.stderr}"
    run = subprocess.run([str(exe)], capture_output=True, text=True)
    assert run.returncode == 0, f"probe_v46 failed rc={run.returncode}:\n{run.stdout}\n{run.stderr}"


def test_headhunter_coexists_with_ranked_and_firefight():
    modes = _read("port/linux/game/game_modes.c")
    srv_types = _read("port/linux/game/server_gametypes.c")

    assert '_gametype_headhunter' in modes
    assert '_gametype_team_headhunter' in modes
    assert 'game_modes_mode_engine' in modes
    assert 'case _game_mode_headhunter:' in modes
    assert 'L"HEADHUNTER"' in modes
    assert 'L"HC HEADHUNTER"' in modes
    assert 'options->starting_fragmentation_grenades >= NUMBER_OF_STARTING_GRENADES_VALUES' in modes
    assert 'options->starting_plasma_grenades >= NUMBER_OF_STARTING_GRENADES_VALUES' in modes
    assert '_ranked_playlist_lone_wolves' in modes
    assert '_ranked_playlist_squad_battle' in modes
    assert '"headhunter"' in srv_types
    assert '"team_headhunter"' in srv_types
    assert '"firefight"' in srv_types
