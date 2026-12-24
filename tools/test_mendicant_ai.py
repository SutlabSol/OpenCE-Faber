"""Regression and compiled C tests for Phase B: MendicantCE Tactical AI integration (v3.21.0)."""

from __future__ import annotations

import json
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent

MENDICANT_RUNTIME_FILES = (
    "mendicant.h",
    "mendicant_internal.h",
    "mendicant_doctrine.h",
    "mendicant_character.h",
    "mendicant_traits.h",
    "mendicant_infer.h",
    "mendicant_main.c",
    "mendicant_config.c",
    "mendicant_bridge.c",
    "mendicant_models.c",
    "mendicant_infer.c",
    "mendicant_command.c",
    "mendicant_units.c",
    "mendicant_combat.c",
    "mendicant_move.c",
    "mendicant_vehicles.c",
    "mendicant_character.c",
    "mendicant_firing.c",
    "mendicant_grenades.c",
    "mendicant_convoy.c",
    "mendicant_spacing.c",
    "mendicant_lanes.c",
    "mendicant_lanes_test.c",
)

SOURCE_HOOK_EXPECTATIONS = {
    "source/ai/ai.c": (
        '#include "mendicant/mendicant.h"',
        "mendicant_dispose_from_old_map();",
        "mendicant_initialize_for_new_map();",
        "mendicant_line_of_fire_vehicles(",
    ),
    "source/ai/actor_types.c": (
        '#include "mendicant/mendicant.h"',
        "mendicant_decide_before(",
        "mendicant_decide_after(",
    ),
    "source/ai/action_fight.c": (
        '#include "mendicant/mendicant.h"',
        "mendicant_select_firing_position(",
    ),
    "source/ai/action_guard.c": (
        '#include "mendicant/mendicant.h"',
        "mendicant_guard_position(",
    ),
    "source/ai/action_uncover.c": (
        '#include "mendicant/mendicant.h"',
        "mendicant_select_firing_position(",
    ),
    "source/ai/action_vehicle.c": (
        '#include "mendicant/mendicant.h"',
        "mendicant_seat_withheld(",
    ),
    "source/ai/actions.c": (
        '#include "mendicant/mendicant.h"',
        "mendicant_action_control_after(",
        "mendicant_veto_berserk(",
        "mendicant_action_charge_setup(",
        "mendicant_handle_lost_contact(",
        "mendicant_grenade_throw_checked(",
        "mendicant_veto_panic(",
        "mendicant_danger_hold(",
        "mendicant_danger_react(",
        "mendicant_danger_avoid(",
    ),
    "source/ai/actor_combat.c": (
        '#include "mendicant/mendicant.h"',
        "mendicant_pause_started(",
        "mendicant_first_burst_delay(",
        "mendicant_burst_geometry(",
        "mendicant_fire_held(",
        "mendicant_combat_update_after(",
    ),
    "source/ai/actor_firing_position.c": (
        '#include "mendicant/mendicant.h"',
        "mendicant_firing_position_avoid(",
        "mendicant_firing_position_bonus(",
    ),
    "source/ai/actor_moving.c": (
        '#include "mendicant/mendicant.h"',
        "mendicant_move_redirect(_mendicant_move_point,",
        "mendicant_move_redirect(_mendicant_move_move_position,",
        "mendicant_move_redirect(_mendicant_move_firing_position,",
        "mendicant_move_redirect(_mendicant_move_prop,",
        "mendicant_move_redirect(_mendicant_move_halt,",
    ),
    "source/ai/actor_perception.c": (
        '#include "mendicant/mendicant.h"',
        "mendicant_target_weight(",
        "mendicant_danger_notice(",
    ),
    "source/game/game.c": (
        '#include "mendicant/mendicant.h"',
        "mendicant_game_tick_begin();",
        "mendicant_ai_update_end();",
        "mendicant_game_tick_end();",
    ),
    "source/game/players.c": (
        '#include "mendicant/mendicant.h"',
        "mendicant_player_actions(",
    ),
    "source/main/main.c": (
        '#include "mendicant/mendicant.h"',
        "mendicant_skip_sound_render()",
        "mendicant_skip_render_frame()",
    ),
    "source/saved games/game_state.c": (
        '#include "mendicant/mendicant.h"',
        "mendicant_game_state_before_save",
        "mendicant_game_state_after_load",
    ),
    "source/units/units.c": (
        '#include "mendicant/mendicant.h"',
        "mendicant_unit_damaged(",
    ),
}


def _read(rel: str) -> str:
    return (ROOT / rel).read_text(encoding="utf-8")


def _find_clang() -> str | None:
    return shutil.which("clang") or (
        r"C:\Program Files\LLVM\bin\clang.exe"
        if Path(r"C:\Program Files\LLVM\bin\clang.exe").is_file()
        else None
    )


def test_mendicant_runtime_files_and_weights_present() -> None:
    mendicant_dir = ROOT / "port/linux/game/mendicant"
    for fname in MENDICANT_RUNTIME_FILES:
        assert (mendicant_dir / fname).is_file(), f"Missing runtime file: {fname}"
    assert (mendicant_dir / "README.md").is_file()

    assert (ROOT / "port/linux/src/mendicant_shipped.h").is_file()
    assert (ROOT / "port/linux/src/posix_mendicant.c").is_file()
    shipped_c = _read("port/linux/src/mendicant_shipped.c")
    assert "install_layout.h" not in shipped_c
    assert "Faber_data/%s" in shipped_c

    weights = ROOT / "port/assets/mendicant/models.aibw"
    assert weights.is_file()
    raw = weights.read_bytes()
    assert len(raw) == 6319936
    assert raw[:8] == b"AIBW\x01\x00\x00\x00"

    staged_weights = ROOT / "build/windows/mendicant_models.aibw"
    if staged_weights.is_file():
        assert staged_weights.stat().st_size == 6319936


def test_source_hooks_and_menu_settings_wired() -> None:
    for rel, tokens in SOURCE_HOOK_EXPECTATIONS.items():
        txt = _read(rel)
        for tok in tokens:
            assert tok in txt, f"Missing {tok} in {rel}"

    menu_fn = _read("port/linux/game/menu_functions.c")
    assert "mendicant_settings_changed();" in menu_fn

    cfg_c = _read("port/linux/src/port_config.c")
    assert "_platform_linux = 128" in cfg_c
    for key in (
        '"ai.mendicant.enabled"',
        '"ai.mendicant.models"',
        '"ai.mendicant.discipline"',
        '"ai.mendicant.targeting"',
        '"ai.mendicant.character"',
        '"ai.mendicant.quirks"',
        '"ai.mendicant.convoy"',
        '"ai.mendicant.spacing"',
        '"ai.mendicant.lane_clearing"',
        '"ai.mendicant.fire_log"',
    ):
        assert key in cfg_c, f"Missing setting {key} in port_config.c"
    assert '{ "ai.mendicant.enabled", _config_boolean, "false"' in cfg_c

    gp_xml = _read("port/assets/menus/ce/main_menu.settings_select.player_setup.player_profile_edit.gameplay.xml")
    assert "gameplay/op_tactical_ai" in gp_xml
    assert "tactical_ai_settings_screen" in gp_xml

    manifest = json.loads(_read("port/assets/menus/menus.json"))
    files = set(manifest["files"])
    assert "ce/main_menu.settings_select.player_setup.player_profile_edit.gameplay.tactical_ai.xml" in files
    assert "ce/main_menu.settings_select.player_setup.player_profile_edit.gameplay.tactical_ai.character.xml" in files


def test_host_authoritative_forge_and_firefight_gates() -> None:
    main_c = _read("port/linux/game/mendicant/mendicant_main.c")
    cmd_c = _read("port/linux/game/mendicant/mendicant_command.c")
    int_h = _read("port/linux/game/mendicant/mendicant_internal.h")

    assert "network_game_distributed_client()" in main_c
    assert "_game_connection_film_playback" in main_c
    assert "_scenario_type_main_menu" in main_c
    assert "mendicant_mp_has_actors()" in main_c
    assert "(!game_engine_running() || mendicant_mp_has_actors())" in main_c
    assert "MENDICANT_SYNTHETIC_HUMAN_KEY" in int_h
    assert "MENDICANT_SYNTHETIC_HOSTILE_HUMAN_KEY" in int_h
    assert "MENDICANT_SYNTHETIC_HUMAN_KEY" in cmd_c
    assert "MENDICANT_SYNTHETIC_HOSTILE_HUMAN_KEY" in cmd_c
    assert "target->members[0].actor->meta.encounter_index != NONE" in cmd_c


def test_mendicant_infer_traits_and_bridge_abi_compiled(tmp_path: Path) -> None:
    clang = _find_clang()
    if clang is None:
        pytest.skip("clang compiler not found")

    weights_path = ROOT / "port/assets/mendicant/models.aibw"
    mendicant_dir = ROOT / "port/linux/game/mendicant"
    harness = tmp_path / "test_mendicant_c.c"
    bridge_abi = tmp_path / "test_mendicant_bridge_abi.c"
    exe = tmp_path / "test_mendicant_c.exe"

    bridge_abi.write_text(
        r"""
#include <stddef.h>

typedef unsigned char boolean;
typedef float real;
typedef struct { float x, y, z; } real_point3d;
typedef struct { float i, j; } real_vector2d;
struct unit_datum;
#define HALO_PORT_MAXIMUM_NETWORK_PLAYERS 16

#include "mendicant_internal.h"

/* Verify model_bridge ABI size and layout under MSVC 32-bit packing & -malign-double */
typedef char model_bridge_size_check[sizeof(struct model_bridge) == 34948 ? 1 : -1];
typedef char model_bridge_step_mask_check[offsetof(struct model_bridge, step_mask) == 33316 ? 1 : -1];

int mendicant_bridge_abi_ok(void) {
    return sizeof(struct model_bridge) == 34948 ? 1 : 0;
}
""",
        encoding="utf-8",
    )

    harness.write_text(
        r"""
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mendicant_infer.h"
#include "mendicant_doctrine.h"
#include "mendicant_traits.h"

extern int mendicant_bridge_abi_ok(void);

/* Compute expected FNV-1a doctrine hash verbatim from mendicant_units.c */
static unsigned long hash_text(unsigned long hash, char const *text) {
    for (; *text; text++)
        hash = ((hash ^ (unsigned char)*text) * 0x01000193UL) & 0xFFFFFFFFUL;
    return hash;
}

static unsigned long compute_doctrine_hash(void) {
    unsigned long hash = 0x811C9DC5UL;
    int i;
    for (i = 0; i < CHAINS; i++) {
        if (i) hash = hash_text(hash, "|");
        hash = hash_text(hash, chain_names[i]);
        hash = hash_text(hash, chain_side[i] == SIDE_COVENANT ? ":covenant" : ":marines");
    }
    hash = hash_text(hash, "#");
    for (i = 0; i < STEPS; i++) {
        if (i) hash = hash_text(hash, "|");
        hash = hash_text(hash, step_names[i]);
    }
    return hash;
}

int main(int argc, char **argv) {
    FILE *fp;
    long sz;
    unsigned char *buf;
    struct mendicant_infer_weights w;
    static struct mendicant_infer_workspace work;
    float plan_features[MENDICANT_INFER_PLAN_FEATURES];
    float logits[MENDICANT_INFER_MAX_DECISIONS];
    float team[MENDICANT_INFER_TEAM_FEATURES];
    float cands[MENDICANT_INFER_CANDIDATES * MENDICANT_INFER_FEATURES];
    float scores[MENDICANT_INFER_CANDIDATES];
    float stance_logits[MENDICANT_INFER_STANCES];
    struct mendicant_traits t1, t2, t_hunter;
    unsigned long dhash = compute_doctrine_hash();
    int err, i;

    if (argc < 2) return 2;
    fp = fopen(argv[1], "rb");
    if (!fp) return 3;
    fseek(fp, 0, SEEK_END);
    sz = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    buf = (unsigned char *)malloc((size_t)sz);
    if (!buf) return 4;
    if (fread(buf, 1, (size_t)sz, fp) != (size_t)sz) return 5;
    fclose(fp);

    memset(&w, 0, sizeof(w));
    err = mendicant_infer_load(&w, buf, (unsigned long)sz, dhash);
    free(buf);
    if (err != _mendicant_infer_ok) {
        fprintf(stderr, "mendicant_infer_load failed: %s\n", mendicant_infer_error_string(err));
        return 6;
    }
    if (w.chains != CHAINS || w.decisions == 0 || w.decisions > MENDICANT_INFER_MAX_DECISIONS) {
        return 7;
    }

    memset(plan_features, 0, sizeof(plan_features));
    memset(logits, 0, sizeof(logits));
    if (w.has_strategy[_mendicant_infer_covenant]) {
        mendicant_infer_strategy_logits(&w.strategy[_mendicant_infer_covenant], &work, plan_features, logits);
        for (i = 0; i < (int)w.decisions; i++) {
            if (!isfinite(logits[i])) return 8;
        }
    }

    memset(team, 0, sizeof(team));
    memset(cands, 0, sizeof(cands));
    if (w.has_squad[_mendicant_infer_marines]) {
        float side_out = 0.0f;
        mendicant_infer_squad_scores(&w.squad[_mendicant_infer_marines], team, cands, 1, scores, &side_out);
        for (i = 0; i < MENDICANT_INFER_CANDIDATES; i++) {
            if (!isfinite(scores[i])) return 9;
        }
    }
    if (w.has_stance[_mendicant_infer_covenant]) {
        mendicant_infer_stance_logits(&w.squad[_mendicant_infer_covenant], cands, team, stance_logits);
        for (i = 0; i < MENDICANT_INFER_STANCES; i++) {
            if (!isfinite(stance_logits[i])) return 10;
        }
    }
    mendicant_infer_free(&w);

    memset(&t1, 0, sizeof(t1));
    memset(&t2, 0, sizeof(t2));
    memset(&t_hunter, 0, sizeof(t_hunter));
    mendicant_traits_draw(&t1, MENDICANT_KIND_ELITE_MAJOR, 0x12345678ULL, 1.0f, MENDICANT_QUIRKS_NORMAL);
    mendicant_traits_draw(&t2, MENDICANT_KIND_ELITE_MAJOR, 0x12345678ULL, 1.0f, MENDICANT_QUIRKS_NORMAL);
    if (memcmp(&t1, &t2, sizeof(t1)) != 0) return 11;
    for (i = 0; i < MENDICANT_TRAITS; i++) {
        if (t1.trait[i] > 255) return 12;
    }

    mendicant_traits_draw(&t_hunter, MENDICANT_KIND_NONE, 0x99887766ULL, 1.5f, MENDICANT_QUIRKS_LOUD);
    if (t_hunter.quirk != MENDICANT_QUIRK_NONE) return 13;
    for (i = 0; i < MENDICANT_TRAITS; i++) {
        if (t_hunter.trait[i] != 128 && t_hunter.trait[i] != 127) return 14;
    }
    if (!mendicant_bridge_abi_ok()) return 15;
    return 0;
}
""",
        encoding="utf-8",
    )

    cmd = [
        clang,
        "--target=i686-pc-windows-msvc",
        "-std=gnu89",
        "-malign-double",
        "-ffp-contract=off",
        "-D_CRT_SECURE_NO_WARNINGS",
        f"-I{mendicant_dir}",
        str(harness),
        str(bridge_abi),
        str(mendicant_dir / "mendicant_infer.c"),
        "-o",
        str(exe),
    ]
    res = subprocess.run(cmd, capture_output=True, text=True)
    assert res.returncode == 0, f"clang failed:\n{res.stdout}\n{res.stderr}"

    run_res = subprocess.run([str(exe), str(weights_path)], capture_output=True, text=True)
    assert run_res.returncode == 0, f"C inference/traits test failed rc={run_res.returncode}: {run_res.stderr}"
