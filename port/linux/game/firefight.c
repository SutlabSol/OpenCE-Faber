/*
FIREFIGHT.C

port: Self-contained Halo: Reach / ODST Firefight core game engine module.
Implements:
- Core firefight_engine vtable and 6 built-in gametype variants
- Set -> Round -> Wave -> Bonus Round state machine
- Configurable Pre-Round Preparation Countdown (5s..60s)
- Configurable Next Wave Start Condition (<=2 Enemies, 100% Clear, 30s..120s Timer)
- Shared Team Lives Pool, Score Bonus Lives, and Last Man Standing / Wipe logic
- Enemy Inter-Faction Diplomacy (Allied vs Players or Classic 3-Way Infighting)
- Progressive Per-Set Enemy Health & Shield Escalation
- Playable Covenant Elite / Heretic Mode vs UNSC Marines & ODSTs
- Granular Skull Progression, Custom Pool, Exclude Mask, and 40-Skull bridge
*/

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "cseries/cseries.h"
#include "ai/actors.h"
#include "ai/actor_definitions.h"
#include "ai/ai.h"
#include "game/cheats.h"
#include "game/game.h"
#include "game/game_allegiance.h"
#include "game/game_engine.h"
#include "game/game_globals.h"
#include "game/players.h"
#include "interface/hud_messaging.h"
#include "items/equipment_definitions.h"
#include "items/weapon_definitions.h"
#include "items/weapons.h"
#include "main/main.h"
#include "math/real_math.h"
#include "memory/data.h"
#include "networking/network_game_globals.h"
#include "objects/damage.h"
#include "objects/objects.h"
#include "physics/physics.h"
#include "scenario/scenario.h"
#include "scenario/scenario_definitions.h"
#include "tag_files/tag_files.h"
#include "tag_files/tag_groups.h"
#include "text/unicode.h"
#include "units/bipeds.h"
#include "units/units.h"

#include "halo_firefight.h"
#include "bots.h"
#include "halo_skulls.h"
#include "campaign_score.h"
#include "campaign_medals.h"
#include "camera/observer.h"

/* ---------- globals */

struct firefight_globals ff_state;
static short g_server_player_scale_percent = 0;

short firefight_server_player_scale_percent_get(
	void)
{
	return g_server_player_scale_percent;
}

void firefight_server_player_scale_percent_set(
	short percent)
{
	g_server_player_scale_percent = (short)PIN(percent, 0, 100);
}

extern struct game_variant global_variant;
boolean network_game_distributed_client(void);
extern boolean tag_index_is_group(long tag_index, long group_tag);
extern boolean network_replay_playing(void);
void ui_play_audio_feedback_sound(short audio_feedback);
int forge_ff_get_map_config_raw(unsigned char *out10, int max_bytes);
int forge_ff_get_trigger_raw(int index, unsigned char *out_active, unsigned char *out_cond, unsigned char *out_act, unsigned char *out_chan, short *out_param);
int forge_ff_get_zone_markers(unsigned char ff_type, float *out_xyz3, float *out_radius, unsigned char *out_channel, int max_count);

static real_point3d g_ff_koth_hills[16];
static real g_ff_koth_radii[16];
static short g_ff_koth_hill_total = 0;
static long g_ff_bonus_score_accum = 0;

struct ff_damage_stamp
{
	long unit_index;
	long attacker_player_index;
	long tick;
};

#define FF_DAMAGE_LOG_SIZE 64
static struct ff_damage_stamp g_ff_damage_log[FF_DAMAGE_LOG_SIZE];
static short g_ff_damage_log_next = 0;

static void firefight_phase2_on_map_init(void);
static void firefight_phase2_on_wave_start(short set_num, short round_num, short wave_num);
static void firefight_phase2_on_wave_clear(void);
static void firefight_phase2_on_bonus_round_start(void);
static void firefight_phase2_update(void);
static void firefight_phase2_on_enemy_killed(long dead_unit_index, long killer_player_index, byte tier, boolean headshot);
static boolean firefight_phase2_allow_player_team_preservation(short team_index);
static void firefight_equip_escalation_weapon(long player_index, long unit_index);
static void firefight_check_bonus_life_threshold(void);

static boolean ff_wname_matches(wchar_t const *name, wchar_t const *target)
{
	if (!name || !target)
		return FALSE;
	return _wcsicmp(name, target) == 0;
}

/* ---------- built-in variant profiles */

struct firefight_builtin_profile
{
	char const *variant_name;
	wchar_t const *display_name;
	short set_limit;
	short starting_lives;
	short bonus_lives_per_round;
	short bonus_lives_per_set;
	short max_lives_cap;
	short generator_count;
	unsigned long custom_skulls;
	byte difficulty;
	byte wave_faction;
	byte generator_fail_mode;
	byte ordnance_drops;
	byte bonus_round_enabled;
	byte progression_skulls;
	byte spawner_mode;
	byte vehicle_drops_enabled;
};

static struct firefight_builtin_profile const built_in_firefight_profiles[NUMBER_OF_BUILT_IN_FIREFIGHT_PROFILES] =
{
	/* 0: Standard Firefight */
	{
		"firefight",
		L"Firefight",
		0, 7, 1, 3, 15, 0,
		0UL,
		_firefight_difficulty_normal,
		_firefight_faction_covenant,
		_firefight_generator_fail_all,
		_firefight_ordnance_per_round,
		TRUE, TRUE, _firefight_spawner_auto, TRUE
	},
	/* 1: Generator Defense */
	{
		"generator_defense",
		L"Generator Defense",
		3, 7, 1, 3, 15, 3,
		0UL,
		_firefight_difficulty_normal,
		_firefight_faction_covenant,
		_firefight_generator_fail_all,
		_firefight_ordnance_per_round,
		TRUE, TRUE, _firefight_spawner_auto, TRUE
	},
	/* 2: Gruntpocalypse */
	{
		"gruntpocalypse",
		L"Gruntpocalypse",
		1, 10, 1, 3, 20, 0,
		(1UL << _firefight_skull_grunt_birthday_party_bit) |
			(1UL << _firefight_skull_catch_bit) |
			(1UL << _firefight_skull_cowbell_bit),
		_firefight_difficulty_heroic,
		_firefight_faction_grunts,
		_firefight_generator_fail_all,
		_firefight_ordnance_per_round,
		TRUE, FALSE, _firefight_spawner_auto, FALSE
	},
	/* 3: Rocketfight */
	{
		"rocketfight",
		L"Rocketfight",
		1, 10, 1, 3, 20, 0,
		(1UL << _firefight_skull_cowbell_bit) |
			(1UL << _firefight_skull_boom_bit),
		_firefight_difficulty_heroic,
		_firefight_faction_mixed,
		_firefight_generator_fail_all,
		_firefight_ordnance_frequent,
		TRUE, TRUE, _firefight_spawner_auto, TRUE
	},
	/* 4: Floodfight */
	{
		"floodfight",
		L"Floodfight",
		0, 7, 1, 3, 15, 0,
		(1UL << _firefight_skull_tough_luck_bit),
		_firefight_difficulty_heroic,
		_firefight_faction_flood,
		_firefight_generator_fail_all,
		_firefight_ordnance_per_round,
		TRUE, TRUE, _firefight_spawner_auto, TRUE
	},
	/* 5: Mythic Firefight */
	{
		"mythic_firefight",
		L"Mythic Firefight",
		0, 5, 1, 2, 10, 0,
		(1UL << _firefight_skull_mythic_bit) |
			(1UL << _firefight_skull_tilt_bit) |
			(1UL << _firefight_skull_thunderstorm_bit) |
			(1UL << _firefight_skull_tough_luck_bit),
		_firefight_difficulty_legendary,
		_firefight_faction_covenant,
		_firefight_generator_fail_all,
		_firefight_ordnance_per_round,
		TRUE, TRUE, _firefight_spawner_auto, TRUE
	},
	/* 6: Sniperfight */
	{
		"sniperfight",
		L"Sniperfight",
		1, 10, 1, 3, 20, 0,
		(1UL << _firefight_skull_catch_bit),
		_firefight_difficulty_heroic,
		_firefight_faction_covenant,
		_firefight_generator_fail_all,
		_firefight_ordnance_per_round,
		TRUE, TRUE, _firefight_spawner_auto, TRUE
	},
	/* 7: Fiesta Fight */
	{
		"fiesta_fight",
		L"Fiesta Fight",
		1, 10, 1, 3, 20, 0,
		(1UL << _firefight_skull_grunt_birthday_party_bit) |
			(1UL << _firefight_skull_cowbell_bit),
		_firefight_difficulty_heroic,
		_firefight_faction_mixed,
		_firefight_generator_fail_all,
		_firefight_ordnance_frequent,
		TRUE, TRUE, _firefight_spawner_auto, TRUE
	},
	/* 8: Boss Rush */
	{
		"boss_rush",
		L"Boss Rush",
		1, 7, 1, 3, 20, 0,
		(1UL << _firefight_skull_thunderstorm_bit) |
			(1UL << _firefight_skull_tough_luck_bit),
		_firefight_difficulty_heroic,
		_firefight_faction_covenant,
		_firefight_generator_fail_all,
		_firefight_ordnance_frequent,
		TRUE, TRUE, _firefight_spawner_auto, TRUE
	},
	/* 9: Low-G Chaos */
	{
		"low_g_chaos",
		L"Low-G Chaos",
		1, 10, 1, 3, 20, 0,
		(1UL << _firefight_skull_cowbell_bit) |
			(1UL << _firefight_skull_boom_bit) |
			(1UL << _firefight_skull_grunt_birthday_party_bit),
		_firefight_difficulty_normal,
		_firefight_faction_mixed,
		_firefight_generator_fail_all,
		_firefight_ordnance_frequent,
		TRUE, FALSE, _firefight_spawner_auto, TRUE
	},
	/* 10: FF KOTH */
	{
		"ff_koth",
		L"FF KOTH",
		2, 7, 1, 3, 20, 0,
		0UL,
		_firefight_difficulty_heroic,
		_firefight_faction_covenant,
		_firefight_generator_fail_all,
		_firefight_ordnance_frequent,
		TRUE, TRUE, _firefight_spawner_auto, TRUE
	},
	/* 11: FF Requisition */
	{
		"ff_requisition",
		L"FF Requisition",
		2, 7, 1, 3, 20, 0,
		0UL,
		_firefight_difficulty_heroic,
		_firefight_faction_covenant,
		_firefight_generator_fail_all,
		_firefight_ordnance_frequent,
		TRUE, TRUE, _firefight_spawner_auto, TRUE
	},
	/* 12: FF Escalation */
	{
		"ff_escalation",
		L"FF Escalation",
		1, 10, 1, 3, 25, 0,
		0UL,
		_firefight_difficulty_normal,
		_firefight_faction_covenant,
		_firefight_generator_fail_all,
		_firefight_ordnance_off,
		TRUE, FALSE, _firefight_spawner_auto, TRUE
	},
	/* 13: FF Versus */
	{
		"ff_versus",
		L"FF Versus",
		2, 7, 1, 3, 20, 0,
		0UL,
		_firefight_difficulty_normal,
		_firefight_faction_covenant,
		_firefight_generator_fail_all,
		_firefight_ordnance_frequent,
		TRUE, TRUE, _firefight_spawner_auto, TRUE
	},
	/* 14: FF AI Director */
	{
		"ff_director",
		L"FF AI Director",
		2, 7, 1, 3, 20, 0,
		0UL,
		_firefight_difficulty_heroic,
		_firefight_faction_covenant,
		_firefight_generator_fail_all,
		_firefight_ordnance_frequent,
		TRUE, TRUE, _firefight_spawner_auto, TRUE
	}
};

/* ---------- skull mapping helpers */

int firefight_map_reach_skull_to_40_skull(
	enum firefight_skull_bit bit)
{
	switch (bit)
	{
	case _firefight_skull_iron_bit:                 return _skull_iron;
	case _firefight_skull_black_eye_bit:            return _skull_black_eye;
	case _firefight_skull_tough_luck_bit:           return _skull_tough_luck;
	case _firefight_skull_catch_bit:                return _skull_catch;
	case _firefight_skull_cloud_bit:                return _skull_fog;
	case _firefight_skull_famine_bit:               return _skull_famine;
	case _firefight_skull_tilt_bit:                 return _skull_ghost;
	case _firefight_skull_mythic_bit:               return _skull_mythic;
	case _firefight_skull_thunderstorm_bit:         return _skull_thunderstorm;
	case _firefight_skull_blind_bit:                return _skull_blind;
	case _firefight_skull_boom_bit:                 return _skull_boom;
	case _firefight_skull_cowbell_bit:              return _skull_sputnik;
	case _firefight_skull_grunt_birthday_party_bit: return _skull_grunt_birthday_party;
	default:                                        return NONE;
	}
}

boolean firefight_active(
	void)
{
	return game_engine != NULL &&
		global_variant.game_engine_index == game_engine_firefight;
}

boolean firefight_uses_versus_teams(
	void)
{
	struct game_variant_options const *opts = game_variant_options_get();
	return firefight_active() && opts &&
		(opts->firefight_submode == _ff_submode_versus || opts->firefight_submode == _ff_submode_director);
}

boolean firefight_block_late_join_spawn(
	long player_index)
{
	if (!firefight_active())
		return FALSE;
	if (firefight_uses_versus_teams() && player_index != NONE)
	{
		struct game_variant_options const *opts = game_variant_options_get();
		struct player_datum *pl = player_try_and_get(player_index);
		if (opts && opts->firefight_submode == _ff_submode_versus && pl && pl->team_index == 1)
			return (ff_state.versus_raider_lives_remaining == 0);
		if (pl && pl->team_index == 1)
			return FALSE;
	}
	return ff_state.shared_lives_remaining == 0;
}

long firefight_player_total_score(
	long player_index)
{
	short abs_idx;
	long camp_pts;
	if (player_index == NONE)
		return 0;
	abs_idx = (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index);
	camp_pts = campaign_score_player_points(player_index);
	if (abs_idx >= 0 && abs_idx < HALO_PORT_MAXIMUM_NETWORK_PLAYERS)
		return MAX(camp_pts, ff_state.player_stats[abs_idx].score);
	return camp_pts;
}

long firefight_team_total_score(
	void)
{
	if (network_game_distributed_client())
		return MAX(ff_state.team_score, campaign_score_team_points());
	return campaign_score_team_points() + g_ff_bonus_score_accum;
}

long firefight_get_team_score(
	long team_index)
{
	long sum = 0;
	if (team_index == 0)
		return firefight_team_total_score();
	if (player_data)
	{
		struct data_iterator iter;
		struct player_datum *pl;
		data_iterator_new(&iter, player_data);
		while ((pl = (struct player_datum *)data_iterator_next(&iter)) != NULL)
		{
			if (!pl->quit_out_of_game && pl->team_index == team_index)
				sum += firefight_player_total_score(iter.datum_index);
		}
	}
	return sum;
}

void firefight_notify_enemy_damaged(
	long unit_index,
	long attacker_player_index)
{
	short i;
	long now_tick;
	if (!firefight_active() || unit_index == NONE || attacker_player_index == NONE)
		return;
	now_tick = game_time_get();
	for (i = 0; i < FF_DAMAGE_LOG_SIZE; i++)
	{
		if (g_ff_damage_log[i].unit_index == unit_index &&
			g_ff_damage_log[i].attacker_player_index == attacker_player_index)
		{
			g_ff_damage_log[i].tick = now_tick;
			return;
		}
	}
	g_ff_damage_log[g_ff_damage_log_next].unit_index = unit_index;
	g_ff_damage_log[g_ff_damage_log_next].attacker_player_index = attacker_player_index;
	g_ff_damage_log[g_ff_damage_log_next].tick = now_tick;
	g_ff_damage_log_next = (short)((g_ff_damage_log_next + 1) % FF_DAMAGE_LOG_SIZE);
}

boolean firefight_try_down_player(
	long player_index,
	long unit_index)
{
	struct game_variant_options const *opts = game_variant_options_get();
	struct player_datum *pl;
	struct unit_datum *unit;
	struct data_iterator iter;
	struct player_datum *other;
	short abs_idx;
	boolean has_standing_mate = FALSE;

	if (!firefight_active() || !opts || !opts->firefight_revive_enabled ||
		player_index == NONE || unit_index == NONE)
	{
		return FALSE;
	}
	pl = player_try_and_get(player_index);
	unit = (struct unit_datum *)object_try_and_get_and_verify_type(unit_index, _object_mask_unit);
	if (!pl || !unit || TEST_FLAG(unit->object.flags, _object_outside_of_map_bit) ||
		firefight_phase2_allow_player_team_preservation(pl->team_index))
		return FALSE;

	abs_idx = (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index);
	if (abs_idx < 0 || abs_idx >= HALO_PORT_MAXIMUM_NETWORK_PLAYERS)
		return FALSE;
	if (ff_state.downed_ticks[abs_idx] > 0)
	{
		unit->object.body_vitality = 0.05f;
		unit->object.shield_vitality = 0.0f;
		return TRUE;
	}

	if (player_data)
	{
		data_iterator_new(&iter, player_data);
		while ((other = (struct player_datum *)data_iterator_next(&iter)) != NULL)
		{
			short o_abs = (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(iter.datum_index);
			if (iter.datum_index == player_index || other->quit_out_of_game ||
				firefight_phase2_allow_player_team_preservation(other->team_index))
				continue;
			if (o_abs >= 0 && o_abs < HALO_PORT_MAXIMUM_NETWORK_PLAYERS &&
				ff_state.downed_ticks[o_abs] > 0)
				continue;
			if (other->unit_index != NONE)
			{
				struct unit_datum *ou = unit_try_and_get(other->unit_index);
				if (ou && !TEST_FLAG(ou->object.damage_flags, _object_dead_bit))
				{
					has_standing_mate = TRUE;
					break;
				}
			}
		}
	}
	if (!has_standing_mate)
		return FALSE;

	ff_state.downed_ticks[abs_idx] = 20 * TICKS_PER_SECOND;
	ff_state.revive_progress_ticks[abs_idx] = 0;
	if (unit->object.parent_object_index != NONE)
		unit_exit_seat_end(unit_index);
	unit->object.body_vitality = 0.05f;
	unit->object.shield_vitality = 0.0f;
	firefight_play_audio_cue(_ff_cue_generator_alert);
	return TRUE;
}

boolean firefight_director_camera_override(
	short local_player_index,
	real time_delta_sec,
	struct observer_command *command)
{
	struct game_variant_options const *opts = game_variant_options_get();
	real_vector3d forward, up;
	real cy, sy, cp, sp;
	long lp_player;
	struct player_datum *lp;
	(void)time_delta_sec;

	if (!firefight_active() || !opts || opts->firefight_submode != _ff_submode_director ||
		!ff_state.director_cam_active || !command ||
		!game_engine_in_play() || ff_state.match_won || ff_state.match_lost ||
		network_replay_playing())
	{
		return FALSE;
	}
	lp_player = local_player_get_player_index(local_player_index);
	lp = (lp_player != NONE) ? player_try_and_get(lp_player) : NULL;
	if (!lp || (lp->team_index != 1 && player_data && player_data->count > 1))
		return FALSE;

	cy = (real)cos((double)ff_state.director_cam_yaw);
	sy = (real)sin((double)ff_state.director_cam_yaw);
	cp = (real)cos((double)ff_state.director_cam_pitch);
	sp = (real)sin((double)ff_state.director_cam_pitch);

	forward.i = cy * cp;
	forward.j = sy * cp;
	forward.k = sp;
	up.i = -cy * sp;
	up.j = -sy * sp;
	up.k = cp;

	command->flags = FLAG(_observer_command_valid_bit) | FLAG(_observer_command_ignore_obstructions_bit);
	command->focus_position = ff_state.director_cam_pos;
	command->focus_offset.i = 0.0f;
	command->focus_offset.j = 0.0f;
	command->focus_offset.k = 0.0f;
	command->focus_distance = 0.0f;
	command->field_of_view = 1.45f;
	command->forward = forward;
	command->up = up;
	command->focus_velocity.i = 0.0f;
	command->focus_velocity.j = 0.0f;
	command->focus_velocity.k = 0.0f;
	command->timer = 0.0f;
	return TRUE;
}

struct firefight_globals const *firefight_globals_get(
	void)
{
	return &ff_state;
}

struct firefight_globals *firefight_globals_mutable(
	void)
{
	return &ff_state;
}

unsigned long firefight_active_skulls_get(
	void)
{
	return ff_state.active_skulls;
}

boolean firefight_skull_active(
	enum firefight_skull_bit skull)
{
	if (!firefight_active() || skull < 0 || skull >= NUMBER_OF_FIREFIGHT_SKULLS)
		return FALSE;

	return (ff_state.active_skulls & (1UL << skull)) != 0;
}

boolean firefight_40_skull_active(
	int skull_enum_index)
{
	struct game_variant_options const *opts;
	short bit;

	if (!firefight_active())
		return FALSE;

	opts = game_variant_options_get();
	if (opts && skull_enum_index >= 0 && skull_enum_index < 64)
	{
		unsigned long word_idx = (unsigned long)skull_enum_index >> 5;
		unsigned long bit_mask = 1UL << ((unsigned long)skull_enum_index & 31);

		if ((opts->firefight_starting_skulls[word_idx] & bit_mask) != 0)
			return TRUE;

		/* High-word skulls (>= 32) encoded in unused low-word bits of firefight_starting_skulls[0]
		   by ff_custom_skulls_spinner in menu_functions.c */
		if (skull_enum_index == _skull_scarab && (opts->firefight_starting_skulls[0] & (1UL << 1)) != 0)
			return TRUE;
		if (skull_enum_index == _skull_sputnik && (opts->firefight_starting_skulls[0] & (1UL << 2)) != 0)
			return TRUE;
		if (skull_enum_index == _skull_streaking && (opts->firefight_starting_skulls[0] & (1UL << 8)) != 0)
			return TRUE;
		if (skull_enum_index == _skull_swarm && (opts->firefight_starting_skulls[0] & (1UL << 9)) != 0)
			return TRUE;
	}

	for (bit = 0; bit < NUMBER_OF_FIREFIGHT_SKULLS; bit++)
	{
		if (firefight_map_reach_skull_to_40_skull((enum firefight_skull_bit)bit) == skull_enum_index &&
			(ff_state.active_skulls & (1UL << bit)) != 0)
		{
			return TRUE;
		}
	}
	return FALSE;
}

/* ---------- multipliers & escalation */

static real firefight_compute_set_vitality_scale(
	short set_number)
{
	struct game_variant_options const *opts = game_variant_options_get();
	short step = MAX((short)(set_number - 1), 0);
	real per_set_bonus = 0.25f;

	if (opts)
	{
		switch (opts->firefight_set_escalation)
		{
		case _firefight_escalation_off:     per_set_bonus = 0.00f; break;
		case _firefight_escalation_low:     per_set_bonus = 0.15f; break;
		case _firefight_escalation_medium:  per_set_bonus = 0.25f; break;
		case _firefight_escalation_high:    per_set_bonus = 0.40f; break;
		case _firefight_escalation_extreme: per_set_bonus = 0.60f; break;
		default:                            per_set_bonus = 0.25f; break;
		}
	}

	return 1.0f + (real)step * per_set_bonus;
}

static void firefight_recalculate_skulls_and_multiplier(
	void)
{
	struct game_engine_firefight_variant const *ff = &global_variant.game_engine_variant.firefight;
	struct game_variant_options const *opts = game_variant_options_get();
	unsigned long exclude_mask = opts ? opts->firefight_skull_exclude_mask : 0UL;
	unsigned long custom_mask = opts ? opts->firefight_custom_skulls : 0UL;
	unsigned long combined;
	real mult = 1.0f;

	combined = (ff->custom_skulls | custom_mask | ff_state.round_skulls | ff_state.set_skulls) & ~exclude_mask;
	if (ff_state.in_bonus_round)
	{
		combined |= (1UL << _firefight_skull_grunt_birthday_party_bit) |
			(1UL << _firefight_skull_tough_luck_bit) |
			(1UL << _firefight_skull_catch_bit) |
			(1UL << _firefight_skull_cowbell_bit);
	}
	if (ff_state.active_wave_twist == _ff_twist_explosive_barrage)
	{
		combined |= (1UL << _firefight_skull_catch_bit) | (1UL << _firefight_skull_boom_bit);
	}
	if (ff_state.director_skull_trap_ticks > 0)
	{
		switch (ff_state.director_skull_trap_id)
		{
		case 0: combined |= (1UL << _firefight_skull_catch_bit); break;
		case 1: combined |= (1UL << _firefight_skull_mythic_bit); break;
		case 2: combined |= (1UL << _firefight_skull_black_eye_bit); break;
		default: combined |= (1UL << _firefight_skull_boom_bit); break;
		}
	}
	ff_state.active_skulls = combined;
	ff_state.set_vitality_scale = firefight_compute_set_vitality_scale(ff_state.current_set);

	switch (ff->difficulty)
	{
	case _firefight_difficulty_easy:      mult = 0.5f;  break;
	case _firefight_difficulty_normal:    mult = 1.0f;  break;
	case _firefight_difficulty_heroic:    mult = 2.0f;  break;
	case _firefight_difficulty_legendary: mult = 3.0f;  break;
	default:                              mult = 1.0f;  break;
	}
	mult *= campaign_score_skulls_multiplier();
	mult = MAX(0.0f, mult - bots_score_multiplier_penalty());
	if (ff_state.current_set > 1)
		mult *= (1.0f + 0.15f * (real)(ff_state.current_set - 1));
	if (ff_state.active_wave_twist == _ff_twist_double_score)
		mult *= 2.0f;

	ff_state.active_multiplier = mult;
}

real firefight_score_multiplier_get(
	void)
{
	return ff_state.active_multiplier > 0.0f ? ff_state.active_multiplier : 1.0f;
}

real firefight_set_vitality_scale_get(
	void)
{
	return ff_state.set_vitality_scale > 0.0f ? ff_state.set_vitality_scale : 1.0f;
}

boolean firefight_team_is_hostile_to_players(
	short team_index)
{
	if (!firefight_active())
		return FALSE;
	if (team_index == _game_team_default || team_index == _game_team_player)
		return FALSE;
	if (team_index == _game_team_human)
	{
		return (global_variant.game_engine_variant.firefight.wave_faction == _firefight_faction_unsc_humans) ||
			game_team_is_enemy(_game_team_player, _game_team_human);
	}
	return game_team_is_enemy(_game_team_player, team_index);
}

boolean firefight_is_tracked_enemy_unit(
	long unit_index)
{
	short slot;

	if (!firefight_active() || unit_index == NONE)
		return FALSE;
	for (slot = 0; slot < FIREFIGHT_MAX_TRACKED_ENEMIES; slot++)
	{
		if (ff_state.tracked_enemy_units[slot] == unit_index)
			return TRUE;
	}
	return FALSE;
}

real firefight_enemy_vitality_scale(
	short team_index,
	boolean is_shield)
{
	static real const vitality_mult_table[NUMBER_OF_FIREFIGHT_VITALITY_MODES] = {
		1.0f, 0.5f, 1.5f, 2.0f, 3.0f
	};
	struct game_variant_options const *opts = game_variant_options_get();
	byte mult_idx;
	real custom_scale = 1.0f;

	if (!firefight_team_is_hostile_to_players(team_index))
		return 1.0f;

	if (opts)
	{
		mult_idx = is_shield ? opts->firefight_enemy_shield_mult : opts->firefight_enemy_hp_mult;
		if (mult_idx < NUMBER_OF_FIREFIGHT_VITALITY_MODES)
			custom_scale = vitality_mult_table[mult_idx];
	}

	return firefight_set_vitality_scale_get() * custom_scale;
}

void firefight_apply_unit_vitality_scaling(
	long unit_index)
{
	struct unit_datum *unit;

	if (!firefight_active() || unit_index == NONE)
		return;
	unit = (struct unit_datum *)object_try_and_get_and_verify_type(unit_index, _object_mask_unit);
	if (!unit || unit->unit.player_index != NONE)
		return;
	if (firefight_skull_active(_firefight_skull_tilt_bit) && unit->object.maximum_shield_vitality <= 0.0f)
	{
		unit->object.maximum_shield_vitality = MAX(unit->object.maximum_body_vitality * 0.65f, 45.0f);
		unit->object.shield_vitality = 1.0f;
	}
}

/* ---------- banners & time formatting */

void firefight_announce_banner(
	enum firefight_banner_type type,
	short data,
	short duration_ticks)
{
	ff_state.banner_type = (short)type;
	ff_state.banner_data = data;
	ff_state.banner_timer_ticks = duration_ticks;
	ff_state.banner_total_ticks = duration_ticks;
}

long firefight_session_elapsed_seconds(
	void)
{
	return MAX(ff_state.session_elapsed_ticks / TICKS_PER_SECOND, 0L);
}

void firefight_format_session_time(
	wchar_t *out_buf,
	long count)
{
	long seconds = firefight_session_elapsed_seconds();
	long hours = seconds / 3600;
	long mins = (seconds / 60) % 60;
	long secs = seconds % 60;

	if (!out_buf || count <= 0)
		return;
	if (hours > 0)
		usnprintf(out_buf, count, L"%ld:%02ld:%02ld", hours, mins, secs);
	else
		usnprintf(out_buf, count, L"%02ld:%02ld", mins, secs);
}

/* ---------- faction allegiances & Elite mode */

boolean firefight_elite_mode_active(
	void)
{
	return firefight_active() && ff_state.elite_player_mode;
}

void firefight_setup_faction_allegiances(
	void)
{
	struct game_engine_firefight_variant const *ff = &global_variant.game_engine_variant.firefight;
	struct game_variant_options const *opts = game_variant_options_get();
	boolean allied_enemies = !opts ||
		(opts->firefight_faction_diplomacy == _firefight_diplomacy_allied_against_players);

	if (!firefight_active())
		return;

	/* Playable Elite mode is disabled (no first-person Elite arms / lifepod exit bugs) */
	ff_state.elite_player_mode = FALSE;

	/* Players have player->team_index == 0 (_game_team_default) while player/bot bipeds have
	 * unit->object.owner_team_index == 1 (_game_team_player). Ally _game_team_default with
	 * _game_team_player so aim_assist and motion_sensor treat bots and co-op players as friendlies. */
	game_allegiance_create(_game_team_default, FALSE, _game_team_player, FALSE, 0, 0, FALSE);

	if (ff->wave_faction == _firefight_faction_unsc_humans)
	{
		game_allegiance_remove(_game_team_player, _game_team_human);
		game_allegiance_remove(_game_team_player, _game_team_covenant);
		game_allegiance_remove(_game_team_default, _game_team_human);
		game_allegiance_remove(_game_team_default, _game_team_covenant);
	}
	else
	{
		/* Players are UNSC Spartans allied with UNSC Marines */
		game_allegiance_create(_game_team_player, FALSE, _game_team_human, FALSE, 0, 0, FALSE);
		game_allegiance_remove(_game_team_player, _game_team_covenant);
		game_allegiance_create(_game_team_default, FALSE, _game_team_human, FALSE, 0, 0, FALSE);
		game_allegiance_remove(_game_team_default, _game_team_covenant);
	}
	game_allegiance_remove(_game_team_player, _game_team_flood);
	game_allegiance_remove(_game_team_player, _game_team_sentinel);
	game_allegiance_remove(_game_team_default, _game_team_flood);
	game_allegiance_remove(_game_team_default, _game_team_sentinel);

	if (allied_enemies)
	{
		/* Covenant, Flood, and Sentinels unite against the players */
		game_allegiance_create(_game_team_covenant, FALSE, _game_team_flood, FALSE, 0, 0, FALSE);
		game_allegiance_create(_game_team_covenant, FALSE, _game_team_sentinel, FALSE, 0, 0, FALSE);
		game_allegiance_create(_game_team_flood, FALSE, _game_team_sentinel, FALSE, 0, 0, FALSE);
	}
	else
	{
		/* Classic 3-way faction infighting */
		game_allegiance_remove(_game_team_covenant, _game_team_flood);
		game_allegiance_remove(_game_team_covenant, _game_team_sentinel);
		game_allegiance_remove(_game_team_flood, _game_team_sentinel);
	}
}

long firefight_resolve_player_biped_tag(
	long player_index,
	long default_biped_tag)
{
	(void)player_index;
	return default_biped_tag;
}

static void firefight_give_player_weapon_tag(
	long unit_index,
	long weap_def)
{
	long weap_obj;
	struct object_placement_data placement;

	if (unit_index == NONE || weap_def == NONE)
		return;
	object_placement_data_new(&placement, weap_def, NONE);
	object_get_origin(unit_index, &placement.position);
	weap_obj = object_new(&placement);
	if (weap_obj != NONE)
	{
		if (!unit_add_weapon_to_inventory(unit_index, weap_obj, 1))
			object_delete(weap_obj);
	}
}

static void firefight_give_player_weapon(
	long unit_index,
	char const *weapon_tag_path)
{
	long weap_def;

	if (unit_index == NONE || !weapon_tag_path)
		return;
	weap_def = tag_loaded(WEAPON_DEFINITION_TAG, weapon_tag_path);
	if (weap_def != NONE)
		firefight_give_player_weapon_tag(unit_index, weap_def);
}

static char const *const s_ff_loadout_weapon_paths[] =
{
	"weapons\\assault rifle\\assault rifle",
	"weapons\\pistol\\pistol",
	"weapons\\shotgun\\shotgun",
	"weapons\\sniper rifle\\sniper rifle",
	"weapons\\rocket launcher\\rocket launcher",
	"weapons\\plasma pistol\\plasma pistol",
	"weapons\\plasma rifle\\plasma rifle",
	"weapons\\needler\\mp_needler",
	"weapons\\needler\\needler"
};

static char const *firefight_resolve_loadout_weapon_path(byte weapon_choice, short salt)
{
	switch (weapon_choice)
	{
	case _loadout_weapon_none:
		return NULL;
	case _loadout_weapon_random:
	{
		static char const *const s_fiesta_pool[7] =
		{
			"weapons\\assault rifle\\assault rifle",
			"weapons\\pistol\\pistol",
			"weapons\\shotgun\\shotgun",
			"weapons\\sniper rifle\\sniper rifle",
			"weapons\\rocket launcher\\rocket launcher",
			"weapons\\plasma pistol\\plasma pistol",
			"weapons\\plasma rifle\\plasma rifle"
		};
		static unsigned long s_fiesta_rng = 0x9E3779B9UL;
		short pick;
		s_fiesta_rng = s_fiesta_rng * 1664525UL + 1013904223UL + (unsigned long)game_time_get() + (unsigned long)salt * 97UL;
		pick = (short)((s_fiesta_rng >> 8) % 7);
		return s_fiesta_pool[PIN(pick, 0, 6)];
	}
	case _loadout_weapon_assault_rifle:   return s_ff_loadout_weapon_paths[0];
	case _loadout_weapon_pistol:          return s_ff_loadout_weapon_paths[1];
	case _loadout_weapon_shotgun:         return s_ff_loadout_weapon_paths[2];
	case _loadout_weapon_sniper_rifle:    return s_ff_loadout_weapon_paths[3];
	case _loadout_weapon_rocket_launcher: return s_ff_loadout_weapon_paths[4];
	case _loadout_weapon_plasma_pistol:   return s_ff_loadout_weapon_paths[5];
	case _loadout_weapon_plasma_rifle:    return s_ff_loadout_weapon_paths[6];
	case _loadout_weapon_needler:
		return (tag_loaded(WEAPON_DEFINITION_TAG, s_ff_loadout_weapon_paths[7]) != NONE)
			? s_ff_loadout_weapon_paths[7]
			: s_ff_loadout_weapon_paths[8];
	default:
		return s_ff_loadout_weapon_paths[0];
	}
}

static short firefight_active_enemy_team(void)
{
	byte wf = global_variant.game_engine_variant.firefight.wave_faction;
	if (wf == _firefight_faction_unsc_humans)
		return _game_team_human;
	if (wf == _firefight_faction_flood)
		return _game_team_flood;
	if (wf == _firefight_faction_sentinels)
		return _game_team_sentinel;
	return _game_team_covenant;
}

void firefight_apply_player_spawn_traits(
	long player_index,
	long unit_index)
{
	struct game_variant_options const *opts = game_variant_options_get();
	struct player_datum *player;
	struct unit_datum *unit;
	real speed_mult = 1.0f;
	real shield_mult = 1.0f;
	char const *pri_weap = "weapons\\assault rifle\\assault rifle";
	char const *sec_weap = "weapons\\pistol\\pistol";
	short frag_grens = 4;
	short plasma_grens = 2;
	byte preset = opts ? opts->firefight_player_faction_mode : _firefight_loadout_standard;

	if (!firefight_active() || player_index == NONE || unit_index == NONE)
		return;
	player = player_try_and_get(player_index);
	unit = (struct unit_datum *)object_try_and_get_and_verify_type(unit_index, _object_mask_unit);
	if (!player || !unit)
		return;

	if (opts)
	{
		switch (opts->firefight_player_speed)
		{
		case _firefight_speed_75:  speed_mult = 0.75f; break;
		case _firefight_speed_125: speed_mult = 1.25f; break;
		case _firefight_speed_150: speed_mult = 1.50f; break;
		default:                   speed_mult = 1.00f; break;
		}

		switch (opts->firefight_player_shields)
		{
		case _firefight_shields_none:       shield_mult = 0.0f; break;
		case _firefight_shields_half:       shield_mult = 0.5f; break;
		case _firefight_shields_150:        shield_mult = 1.5f; break;
		case _firefight_shields_overshield: shield_mult = 2.0f; break;
		case _firefight_shields_super:      shield_mult = 4.0f; break;
		default:                            shield_mult = 1.0f; break;
		}
	}
	if (firefight_phase2_allow_player_team_preservation(player->team_index))
		unit->object.owner_team_index = firefight_active_enemy_team();
	if (ff_state.last_man_standing_announced && (!opts || opts->firefight_last_man_boost))
		speed_mult *= 1.20f;
	player->speed_multiplier = speed_mult;
	if (shield_mult <= 0.0f)
	{
		unit->object.maximum_shield_vitality = 0.0f;
		unit->object.shield_vitality = 0.0f;
	}
	else if (shield_mult < 1.0f)
	{
		unit->object.maximum_shield_vitality = MIN(unit->object.maximum_shield_vitality, shield_mult);
		unit->object.shield_vitality = MIN(unit->object.shield_vitality, shield_mult);
	}
	else if (shield_mult > 1.0f)
	{
		unit->object.shield_vitality = shield_mult;
	}

	/* Resolve MCC Arcade Firefight Loadout Preset, Custom Item Options Loadout, or Weapon Set */
	if (preset == _firefight_loadout_rocketfight ||
		(preset == _firefight_loadout_standard && (!opts || opts->loadout != _loadout_custom) &&
			ff_wname_matches(global_variant.human_readable_game_description, L"Rocketfight")))
	{
		pri_weap = "weapons\\rocket launcher\\rocket launcher";
		sec_weap = "weapons\\pistol\\pistol";
		frag_grens = 4;
		plasma_grens = 4;
	}
	else if (preset == _firefight_loadout_sniperfight ||
		(preset == _firefight_loadout_standard && (!opts || opts->loadout != _loadout_custom) &&
			ff_wname_matches(global_variant.human_readable_game_description, L"Sniperfight")))
	{
		pri_weap = "weapons\\sniper rifle\\sniper rifle";
		sec_weap = "weapons\\pistol\\pistol";
	}
	else if (preset == _firefight_loadout_marksman ||
		(preset == _firefight_loadout_standard && (!opts || opts->loadout != _loadout_custom) &&
			ff_wname_matches(global_variant.human_readable_game_description, L"Marksman")))
	{
		pri_weap = "weapons\\pistol\\pistol";
		sec_weap = "weapons\\shotgun\\shotgun";
	}
	else if (preset == _firefight_loadout_plasmafight ||
		(preset == _firefight_loadout_standard && (!opts || opts->loadout != _loadout_custom) &&
			ff_wname_matches(global_variant.human_readable_game_description, L"Plasmafight")))
	{
		pri_weap = "weapons\\plasma rifle\\plasma rifle";
		sec_weap = "weapons\\plasma pistol\\plasma pistol";
		frag_grens = 2;
		plasma_grens = 4;
	}
	else if (preset == _firefight_loadout_fiesta ||
		(preset == _firefight_loadout_standard && (!opts || opts->loadout != _loadout_custom) &&
			(ff_wname_matches(global_variant.human_readable_game_description, L"Fiesta") ||
				ff_wname_matches(global_variant.human_readable_game_description, L"Fiesta Fight"))))
	{
		pri_weap = firefight_resolve_loadout_weapon_path(_loadout_weapon_random, 1);
		sec_weap = firefight_resolve_loadout_weapon_path(_loadout_weapon_random, 4);
		frag_grens = 2;
		plasma_grens = 2;
	}
	else if (opts && opts->loadout == _loadout_custom)
	{
		pri_weap = firefight_resolve_loadout_weapon_path(opts->primary_weapon, 1);
		sec_weap = firefight_resolve_loadout_weapon_path(opts->secondary_weapon, 3);
	}
	else
	{
		switch (global_variant.universal_variant.weapon_set)
		{
		case 1: /* Pistols */
			pri_weap = "weapons\\pistol\\pistol";
			sec_weap = "weapons\\plasma pistol\\plasma pistol";
			break;
		case 2: /* Rifles */
			pri_weap = "weapons\\assault rifle\\assault rifle";
			sec_weap = "weapons\\sniper rifle\\sniper rifle";
			break;
		case 3: /* Plasma */
			pri_weap = "weapons\\plasma rifle\\plasma rifle";
			sec_weap = "weapons\\plasma pistol\\plasma pistol";
			break;
		case 4: /* Sniper */
			pri_weap = "weapons\\sniper rifle\\sniper rifle";
			sec_weap = "weapons\\pistol\\pistol";
			break;
		case 5: /* No Sniping */
			pri_weap = "weapons\\assault rifle\\assault rifle";
			sec_weap = "weapons\\shotgun\\shotgun";
			break;
		case 6: /* Rocket Launchers */
		case 9: /* Heavy Weapons */
			pri_weap = "weapons\\rocket launcher\\rocket launcher";
			sec_weap = "weapons\\pistol\\pistol";
			break;
		case 7: /* Shotguns */
			pri_weap = "weapons\\shotgun\\shotgun";
			sec_weap = "weapons\\pistol\\pistol";
			break;
		default:
			break;
		}
	}

	if (opts && opts->firefight_submode == _ff_submode_escalation)
	{
		firefight_equip_escalation_weapon(player_index, unit_index);
		unit->unit.grenade_counts[_unit_grenade_human_fragmentation] = 2;
		unit->unit.grenade_counts[_unit_grenade_covenant_plasma] = 2;
		return;
	}

	unit_delete_all_weapons(unit_index);
	if (pri_weap)
		firefight_give_player_weapon(unit_index, pri_weap);
	if (sec_weap && (!pri_weap || strcmp(pri_weap, sec_weap) != 0))
		firefight_give_player_weapon(unit_index, sec_weap);
	unit->unit.grenade_counts[_unit_grenade_human_fragmentation] = (char)frag_grens;
	unit->unit.grenade_counts[_unit_grenade_covenant_plasma] = (char)plasma_grens;
}

void firefight_postspawn_player_update(
	long player_index)
{
	struct player_datum *player;

	if (!firefight_active() || player_index == NONE)
		return;
	player = player_try_and_get(player_index);
	if (!player || player->unit_index == NONE)
		return;
	firefight_apply_player_spawn_traits(player_index, player->unit_index);
}

/* ---------- lives & progression helpers */

static void firefight_add_shared_lives(
	short bonus_lives)
{
	if (bonus_lives <= 0 || ff_state.shared_lives_remaining < 0)
		return;
	ff_state.shared_lives_remaining += bonus_lives;
	if (ff_state.max_lives_cap > 0 && ff_state.shared_lives_remaining > ff_state.max_lives_cap)
		ff_state.shared_lives_remaining = ff_state.max_lives_cap;
	ff_state.last_man_standing_announced = FALSE;
}

static short firefight_count_living_players(
	short *out_total_players)
{
	struct game_variant_options const *opts = game_variant_options_get();
	boolean ignore_red_team = FALSE;
	struct data_iterator iter;
	struct player_datum *player;
	short alive = 0;
	short total = 0;

	if (!player_data)
	{
		if (out_total_players)
			*out_total_players = 0;
		return 0;
	}

	if (opts && (opts->firefight_submode == _ff_submode_versus || opts->firefight_submode == _ff_submode_director))
	{
		data_iterator_new(&iter, player_data);
		while ((player = (struct player_datum *)data_iterator_next(&iter)) != NULL)
		{
			if (!player->quit_out_of_game && player->team_index == 0)
			{
				ignore_red_team = TRUE;
				break;
			}
		}
	}

	data_iterator_new(&iter, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iter)) != NULL)
	{
		if (player->quit_out_of_game)
			continue;
		if (ignore_red_team && player->team_index == 1)
			continue;
		total++;
		if (player->unit_index != NONE)
		{
			struct unit_datum *u = (struct unit_datum *)object_try_and_get_and_verify_type(
				player->unit_index, _object_mask_unit);

			if (u && !TEST_FLAG(u->object.damage_flags, _object_dead_bit))
				alive++;
		}
	}
	if (out_total_players)
		*out_total_players = total;
	return alive;
}

boolean firefight_player_out_of_lives(
	long player_index)
{
	struct game_variant_options const *opts = game_variant_options_get();
	if (!firefight_active())
		return FALSE;
	if (ff_state.match_lost || ff_state.match_won)
		return TRUE;
	if (opts && opts->firefight_submode == _ff_submode_versus && player_index != NONE)
	{
		struct player_datum *pl = player_try_and_get(player_index);
		if (pl && pl->team_index == 1)
			return (ff_state.versus_raider_lives_remaining == 0);
	}
	return ff_state.shared_lives_remaining == 0;
}

boolean firefight_player_is_out_of_lives(
	long player_index)
{
	return firefight_player_out_of_lives(player_index);
}

long firefight_compute_respawn_timer(
	long dead_player_index)
{
	long base_ticks = global_variant.universal_variant.respawn_time;

	(void)dead_player_index;
	if (base_ticks <= 0)
		base_ticks = 5 * TICKS_PER_SECOND;
	if (ff_state.current_wave == FIREFIGHT_WAVES_PER_ROUND)
		base_ticks += 2 * TICKS_PER_SECOND;
	return MAX(base_ticks, 3 * TICKS_PER_SECOND);
}

long firefight_player_kills(
	long player_index)
{
	short abs_idx;

	if (player_index == NONE)
		return 0;
	abs_idx = (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index);
	if (abs_idx >= 0 && abs_idx < HALO_PORT_MAXIMUM_NETWORK_PLAYERS)
		return ff_state.player_stats[abs_idx].kills;
	return 0;
}

long firefight_player_assists(
	long player_index)
{
	short abs_idx;

	if (player_index == NONE)
		return 0;
	abs_idx = (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index);
	if (abs_idx >= 0 && abs_idx < HALO_PORT_MAXIMUM_NETWORK_PLAYERS)
		return ff_state.player_stats[abs_idx].assists;
	return 0;
}

boolean firefight_spectating_active(
	void)
{
	struct game_variant_options const *opts = game_variant_options_get();
	short total = 0;
	short alive = firefight_count_living_players(&total);

	if (!firefight_active() || alive <= 0 || total <= 1)
		return FALSE;
	if (ff_state.shared_lives_remaining == 0)
		return TRUE;
	if (opts && opts->firefight_submode == _ff_submode_versus && ff_state.versus_raider_lives_remaining == 0)
		return TRUE;
	return FALSE;
}

boolean firefight_should_end_game(
	void)
{
	return firefight_active() && (ff_state.match_won || ff_state.match_lost) && ff_state.phase_timer_ticks <= 0;
}

static long firefight_prep_countdown_ticks(
	short round_num)
{
	struct game_variant_options const *opts = game_variant_options_get();
	byte mode = opts ? opts->firefight_prep_countdown : _firefight_prep_15s;

	(void)round_num;
	switch (mode)
	{
	case _firefight_prep_5s:  return 5 * TICKS_PER_SECOND;
	case _firefight_prep_15s: return 15 * TICKS_PER_SECOND;
	case _firefight_prep_30s: return 30 * TICKS_PER_SECOND;
	case _firefight_prep_45s: return 45 * TICKS_PER_SECOND;
	case _firefight_prep_60s: return 60 * TICKS_PER_SECOND;
	default:                  return 15 * TICKS_PER_SECOND;
	}
}

static long firefight_wave_timer_limit_ticks(
	void)
{
	struct game_variant_options const *opts = game_variant_options_get();

	if (!opts)
		return 0;
	switch (opts->firefight_next_wave_mode)
	{
	case _firefight_next_wave_timer_30s:  return 30 * TICKS_PER_SECOND;
	case _firefight_next_wave_timer_45s:  return 45 * TICKS_PER_SECOND;
	case _firefight_next_wave_timer_60s:  return 60 * TICKS_PER_SECOND;
	case _firefight_next_wave_timer_90s:  return 90 * TICKS_PER_SECOND;
	case _firefight_next_wave_timer_120s: return 120 * TICKS_PER_SECOND;
	default:                              return 0;
	}
}

static void firefight_update_round_and_set_skulls(
	void)
{
	struct game_engine_firefight_variant const *ff = &global_variant.game_engine_variant.firefight;
	struct game_variant_options const *opts = game_variant_options_get();
	byte prog_mode = opts ? opts->firefight_skull_progression_mode : _firefight_skull_prog_standard;
	unsigned long exclude_mask = opts ? opts->firefight_skull_exclude_mask : 0UL;
	unsigned long newly_added = 0;
	unsigned long before = ff_state.active_skulls;

	if (!ff->progression_skulls || prog_mode == _firefight_skull_prog_off)
	{
		ff_state.round_skulls = 0;
		ff_state.set_skulls = 0;
		firefight_recalculate_skulls_and_multiplier();
		return;
	}

	if (prog_mode == _firefight_skull_prog_random_round || prog_mode == _firefight_skull_prog_custom_pool)
	{
		unsigned long pool = (prog_mode == _firefight_skull_prog_custom_pool && opts && opts->firefight_custom_skulls) ?
			opts->firefight_custom_skulls :
			((1UL << NUMBER_OF_FIREFIGHT_SKULLS) - 1UL) & ~(1UL << _firefight_skull_blind_bit);
		short candidates[NUMBER_OF_FIREFIGHT_SKULLS];
		short count = 0;
		short bit;

		pool &= ~exclude_mask;
		for (bit = 0; bit < NUMBER_OF_FIREFIGHT_SKULLS; bit++)
		{
			if ((pool & (1UL << bit)) != 0)
				candidates[count++] = bit;
		}
		ff_state.round_skulls = 0;
		if (count > 0)
		{
			short pick = candidates[(ff_state.current_set * 7 + ff_state.current_round * 3) % count];
			ff_state.round_skulls |= (1UL << pick);
		}
	}
	else
	{
		/* Standard Halo: Reach Round Skull progression (or per-round override) */
		ff_state.round_skulls = 0;
		if (ff_state.current_round == 1)
		{
			if (opts && opts->firefight_round_1_skull > 0 && opts->firefight_round_1_skull <= NUMBER_OF_FIREFIGHT_SKULLS)
				ff_state.round_skulls |= (1UL << (opts->firefight_round_1_skull - 1));
			else if (ff_state.current_set > 1)
				ff_state.round_skulls |= (1UL << _firefight_skull_tough_luck_bit);
		}
		else if (ff_state.current_round == 2)
		{
			if (opts && opts->firefight_round_2_skull > 0 && opts->firefight_round_2_skull <= NUMBER_OF_FIREFIGHT_SKULLS)
				ff_state.round_skulls |= (1UL << (opts->firefight_round_2_skull - 1));
			else
				ff_state.round_skulls |= (1UL << _firefight_skull_catch_bit);
		}
		else if (ff_state.current_round >= 3)
		{
			if (opts && opts->firefight_round_3_skull > 0 && opts->firefight_round_3_skull <= NUMBER_OF_FIREFIGHT_SKULLS)
				ff_state.round_skulls |= (1UL << (opts->firefight_round_3_skull - 1));
			else if (ff_state.current_round == 3)
				ff_state.round_skulls |= (1UL << _firefight_skull_black_eye_bit);
			else if (ff_state.current_round == 4)
				ff_state.round_skulls |= (1UL << _firefight_skull_tough_luck_bit);
			else
				ff_state.round_skulls |= (1UL << _firefight_skull_thunderstorm_bit);
		}

		/* Set Skulls lock on permanently starting Set 2 */
		if (ff_state.current_set >= 2)
			ff_state.set_skulls |= (1UL << _firefight_skull_tilt_bit);
		if (ff_state.current_set >= 3)
			ff_state.set_skulls |= (1UL << _firefight_skull_famine_bit);
		if (ff_state.current_set >= 4)
			ff_state.set_skulls |= (1UL << _firefight_skull_mythic_bit);
		if (ff_state.current_set >= 5)
			ff_state.set_skulls |= (1UL << _firefight_skull_iron_bit);
	}

	firefight_recalculate_skulls_and_multiplier();
	newly_added = ff_state.active_skulls & ~before;
	if (newly_added != 0)
	{
		short bit;

		for (bit = 0; bit < NUMBER_OF_FIREFIGHT_SKULLS; bit++)
		{
			if (newly_added & (1UL << bit))
			{
				firefight_announce_banner(_ff_banner_skull_activated, bit, 4 * TICKS_PER_SECOND);
				break;
			}
		}
	}
}

static void firefight_begin_pre_round(
	short round_num)
{
	struct game_engine_firefight_variant const *ff = &global_variant.game_engine_variant.firefight;
	struct game_variant_options const *opts = game_variant_options_get();

	ff_state.current_round = round_num;
	ff_state.current_wave = 1;
	ff_state.in_bonus_round = FALSE;
	ff_state.phase_state = _ff_phase_pre_round;
	ff_state.phase_timer_ticks = firefight_prep_countdown_ticks(round_num);
	firefight_update_round_and_set_skulls();

	/* Despawn previous round's vehicle (ejecting passengers) and deploy new round's vehicle, ordnance, and friendly AI */
	if (!network_game_distributed_client())
	{
		firefight_despawn_round_vehicles();
		firefight_spawn_scheduled_round_vehicles(round_num, FALSE);
		if (ff->ordnance_drops == _firefight_ordnance_per_round ||
			ff->ordnance_drops == _firefight_ordnance_frequent ||
			(ff->ordnance_drops == _firefight_ordnance_per_set && round_num == 1))
		{
			firefight_spawn_ordnance_drop(round_num >= 4);
		}
		if (opts)
		{
			if (opts->firefight_friendly_ai == _firefight_friendly_ai_round_duo)
				firefight_spawn_friendly_reinforcements(2);
			else if (opts->firefight_friendly_ai == _firefight_friendly_ai_set_squad && round_num == 1)
				firefight_spawn_friendly_reinforcements(4);
			else if (opts->firefight_friendly_ai == _firefight_friendly_ai_odst_specops)
				firefight_spawn_friendly_reinforcements(2);
			else if (opts->firefight_friendly_ai == _firefight_friendly_ai_per_round)
				firefight_spawn_friendly_reinforcements(2);
		}
	}

	firefight_announce_banner(
		round_num == 1 ? _ff_banner_set_start : _ff_banner_round_start,
		round_num == 1 ? ff_state.current_set : round_num,
		4 * TICKS_PER_SECOND);
	if (!network_game_distributed_client())
		firefight_evaluate_map_triggers(_ff_trig_cond_round_start, round_num);
}

static void firefight_begin_wave(
	short wave_num)
{
	boolean is_boss_wave = firefight_wave_will_have_heavy_or_boss(
		ff_state.current_set, ff_state.current_round, wave_num);

	ff_state.current_wave = wave_num;
	ff_state.wave_elapsed_ticks = 0;
	ff_state.straggler_navpoints_active = FALSE;
	ff_state.phase_state = _ff_phase_wave_spawning;
	ff_state.phase_timer_ticks = 2 * TICKS_PER_SECOND;
	ff_state.next_wave_timer_ticks = firefight_wave_timer_limit_ticks();

	/* Frequent ordnance mode (e.g. Rocketfight) also drops resupply before the final wave of a round */
	if (!network_game_distributed_client() && is_boss_wave)
	{
		if (global_variant.game_engine_variant.firefight.ordnance_drops == _firefight_ordnance_frequent)
			firefight_spawn_ordnance_drop(TRUE);
	}

	firefight_announce_banner(
		wave_num == FIREFIGHT_WAVES_PER_ROUND ? _ff_banner_boss_wave : _ff_banner_wave_start,
		wave_num,
		3 * TICKS_PER_SECOND);
	if (!network_game_distributed_client())
		firefight_phase2_on_wave_start(ff_state.current_set, ff_state.current_round, wave_num);
}

/* ---------- kill & melee notifications */

static void firefight_check_bonus_life_threshold(
	void)
{
	while (ff_state.next_bonus_life_score > 0 && ff_state.team_score >= ff_state.next_bonus_life_score)
	{
		struct game_variant_options const *opts = game_variant_options_get();
		long step = (opts && opts->firefight_score_life_threshold > 0) ?
			opts->firefight_score_life_threshold : FIREFIGHT_DEFAULT_SCORE_LIFE_BONUS;

		ff_state.next_bonus_life_score += step;
		firefight_add_shared_lives(1);
		firefight_announce_banner(_ff_banner_bonus_life, 1, 3 * TICKS_PER_SECOND);
	}
}

void firefight_notify_actor_or_unit_killed(
	long actor_index,
	long dead_unit_index,
	long killer_player_index,
	boolean headshot,
	boolean melee,
	boolean explosion,
	boolean splatter)
{
	short slot;
	boolean matched_tracked = FALSE;
	byte tier = 0;

	(void)actor_index;
	(void)splatter;
	if (!firefight_active() || dead_unit_index == NONE)
		return;

	for (slot = 0; slot < FIREFIGHT_MAX_TRACKED_ENEMIES; slot++)
	{
		if (ff_state.tracked_enemy_units[slot] == dead_unit_index)
		{
			tier = ff_state.tracked_enemy_tiers[slot];
			matched_tracked = TRUE;

			ff_state.tracked_enemy_units[slot] = NONE;
			ff_state.tracked_enemy_tiers[slot] = 0;
			if (ff_state.enemies_alive > 0)
				ff_state.enemies_alive--;
			break;
		}
	}

	if (!matched_tracked)
	{
		struct unit_datum *u = unit_try_and_get(dead_unit_index);
		if (!u || u->unit.player_index != NONE ||
			!firefight_team_is_hostile_to_players(u->object.owner_team_index))
			matched_tracked = FALSE;
		else
			matched_tracked = TRUE;
	}

	if (matched_tracked)
	{
		short i;
		long now_tick = game_time_get();
		unsigned long assist_mask[BIT_VECTOR_SIZE_IN_LONGS(HALO_PORT_MAXIMUM_NETWORK_PLAYERS)];
		csmemset(assist_mask, 0, sizeof(assist_mask));

		for (i = 0; i < FF_DAMAGE_LOG_SIZE; i++)
		{
			if (g_ff_damage_log[i].unit_index == dead_unit_index)
			{
				long att = g_ff_damage_log[i].attacker_player_index;
				if (att != NONE && att != killer_player_index &&
					(now_tick - g_ff_damage_log[i].tick) <= 8 * TICKS_PER_SECOND)
				{
					short a_abs = (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(att);
					if (a_abs >= 0 && a_abs < HALO_PORT_MAXIMUM_NETWORK_PLAYERS &&
						!BIT_VECTOR_TEST_FLAG(assist_mask, a_abs))
					{
						BIT_VECTOR_SET_FLAG(assist_mask, a_abs, TRUE);
						ff_state.player_stats[a_abs].assists++;
					}
				}
				g_ff_damage_log[i].unit_index = NONE;
				g_ff_damage_log[i].attacker_player_index = NONE;
			}
		}
	}

	if (matched_tracked && killer_player_index != NONE)
	{
		short abs_idx = (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(killer_player_index);
		struct player_datum *kpl = player_try_and_get(killer_player_index);

		if (abs_idx >= 0 && abs_idx < HALO_PORT_MAXIMUM_NETWORK_PLAYERS)
		{
			ff_state.player_stats[abs_idx].kills++;
			ff_state.player_stats[abs_idx].current_spree++;
			if (ff_state.player_stats[abs_idx].current_spree > ff_state.player_stats[abs_idx].best_spree)
				ff_state.player_stats[abs_idx].best_spree = ff_state.player_stats[abs_idx].current_spree;
			if (tier == _ff_tier_boss_heavy)
				ff_state.player_stats[abs_idx].boss_kills++;
		}
		if (kpl && kpl->local_player_index != NONE)
		{
			firefight_stats_notify_enemy_kill(
				_ff_challenge_cat_firefight,
				headshot,
				melee,
				explosion,
				(tier == _ff_tier_boss_heavy),
				100);
		}
	}

	if (matched_tracked)
		firefight_phase2_on_enemy_killed(dead_unit_index, killer_player_index, tier, headshot);

	firefight_prune_dead_tracked_enemies();
	ff_state.team_score = firefight_team_total_score();
	firefight_check_bonus_life_threshold();
}

void firefight_notify_player_melee_hit(
	long player_index,
	long target_object_index)
{
	if (!firefight_active() || player_index == NONE)
		return;
	firefight_try_trigger_generator_lockdown(player_index);
	(void)target_object_index;
}

/* ---------- built-in variant & options helpers */

boolean firefight_build_variant_by_name(
	char const *name,
	struct game_variant *out_variant)
{
	short i;

	if (!name || !out_variant)
		return FALSE;

	for (i = 0; i < NUMBER_OF_BUILT_IN_FIREFIGHT_PROFILES; i++)
	{
		struct firefight_builtin_profile const *p = &built_in_firefight_profiles[i];

		if (!_stricmp(name, p->variant_name))
		{
			struct game_variant result = { 0 };
			struct game_engine_firefight_variant *ff = &result.game_engine_variant.firefight;

			ustrncpy(result.human_readable_game_description, p->display_name, 11);
			result.human_readable_game_description[11] = 0;
			result.game_engine_index = game_engine_firefight;
			result.flags = 1;
			SET_FLAG(result.universal_variant.flags, _game_variant_draw_object_in_motion_sensor_bit, TRUE);
			SET_FLAG(result.universal_variant.flags, _game_variant_allow_friendly_navpoints_bit, TRUE);
			result.universal_variant.goal_radar = 0;
			result.universal_variant.teams = TRUE;
			result.universal_variant.health = 1.0f;
			result.universal_variant.respawn_time = 5 * TICKS_PER_SECOND;
			result.universal_variant.suicide_penalty = 5 * TICKS_PER_SECOND;
			result.universal_variant.weapon_set = 0;
			result.universal_variant.vehicle_set = 0;

			ff->set_limit = p->set_limit;
			ff->starting_lives = p->starting_lives;
			ff->bonus_lives_per_round = p->bonus_lives_per_round;
			ff->bonus_lives_per_set = p->bonus_lives_per_set;
			ff->max_lives_cap = p->max_lives_cap;
			ff->generator_count = p->generator_count;
			ff->custom_skulls = p->custom_skulls;
			ff->difficulty = p->difficulty;
			ff->wave_faction = p->wave_faction;
			ff->generator_fail_mode = p->generator_fail_mode;
			ff->ordnance_drops = p->ordnance_drops;
			ff->bonus_round_enabled = p->bonus_round_enabled;
			ff->progression_skulls = p->progression_skulls;
			ff->spawner_mode = p->spawner_mode;
			ff->vehicle_drops_enabled = p->vehicle_drops_enabled;

			*out_variant = result;
			return TRUE;
		}
	}
	return FALSE;
}

boolean firefight_get_variant_by_name(
	struct game_variant *out_variant,
	char const *name)
{
	return firefight_build_variant_by_name(name, out_variant);
}

struct game_variant *build_game_variant_firefight(
	struct game_variant *variant)
{
	firefight_build_variant_by_name("firefight", variant);
	return variant;
}

struct game_variant *build_game_variant_generator_defense(
	struct game_variant *variant)
{
	firefight_build_variant_by_name("generator_defense", variant);
	return variant;
}

struct game_variant *build_game_variant_gruntpocalypse(
	struct game_variant *variant)
{
	firefight_build_variant_by_name("gruntpocalypse", variant);
	return variant;
}

struct game_variant *build_game_variant_rocketfight(
	struct game_variant *variant)
{
	firefight_build_variant_by_name("rocketfight", variant);
	return variant;
}

struct game_variant *build_game_variant_floodfight(
	struct game_variant *variant)
{
	firefight_build_variant_by_name("floodfight", variant);
	return variant;
}

struct game_variant *build_game_variant_mythic_firefight(
	struct game_variant *variant)
{
	firefight_build_variant_by_name("mythic_firefight", variant);
	return variant;
}

struct game_variant *build_game_variant_sniperfight(
	struct game_variant *variant)
{
	firefight_build_variant_by_name("sniperfight", variant);
	return variant;
}

struct game_variant *build_game_variant_fiesta_fight(
	struct game_variant *variant)
{
	firefight_build_variant_by_name("fiesta_fight", variant);
	return variant;
}

struct game_variant *build_game_variant_boss_rush(
	struct game_variant *variant)
{
	firefight_build_variant_by_name("boss_rush", variant);
	return variant;
}

struct game_variant *build_game_variant_low_g_chaos(
	struct game_variant *variant)
{
	firefight_build_variant_by_name("low_g_chaos", variant);
	return variant;
}

struct game_variant *build_game_variant_ff_koth(
	struct game_variant *variant)
{
	firefight_build_variant_by_name("ff_koth", variant);
	return variant;
}

struct game_variant *build_game_variant_ff_requisition(
	struct game_variant *variant)
{
	firefight_build_variant_by_name("ff_requisition", variant);
	return variant;
}

struct game_variant *build_game_variant_ff_escalation(
	struct game_variant *variant)
{
	firefight_build_variant_by_name("ff_escalation", variant);
	return variant;
}

struct game_variant *build_game_variant_ff_versus(
	struct game_variant *variant)
{
	firefight_build_variant_by_name("ff_versus", variant);
	return variant;
}

struct game_variant *build_game_variant_ff_director(
	struct game_variant *variant)
{
	firefight_build_variant_by_name("ff_director", variant);
	return variant;
}

void firefight_apply_builtin_options_by_name(
	wchar_t const *display_name,
	struct game_variant_options *options)
{
	if (!display_name || !options)
		return;
	if (ff_wname_matches(display_name, L"Gruntpocalypse"))
	{
		options->firefight_skull_progression_mode = _firefight_skull_prog_off;
		options->firefight_custom_skulls =
			(1UL << _firefight_skull_grunt_birthday_party_bit) |
			(1UL << _firefight_skull_catch_bit) |
			(1UL << _firefight_skull_cowbell_bit);
	}
	else if (ff_wname_matches(display_name, L"Rocketfight"))
	{
		options->firefight_player_faction_mode = _firefight_loadout_rocketfight;
		options->firefight_infinite_ammo = _firefight_ammo_infinite_reserve;
	}
	else if (ff_wname_matches(display_name, L"Sniperfight"))
	{
		options->firefight_player_faction_mode = _firefight_loadout_sniperfight;
		options->firefight_infinite_ammo = _firefight_ammo_infinite_reserve;
	}
	else if (ff_wname_matches(display_name, L"Fiesta Fight"))
	{
		options->firefight_player_faction_mode = _firefight_loadout_fiesta;
		options->firefight_ai_weapon_sandbox = _firefight_ai_weapons_fiesta;
		options->firefight_wave_twists = _ff_twists_frequent;
	}
	else if (ff_wname_matches(display_name, L"Boss Rush"))
	{
		options->firefight_boss_wave_mode = _firefight_boss_rush;
		options->firefight_hvt_bosses = _ff_hvt_every_wave;
		options->firefight_wave_size_scale = _firefight_wave_size_150;
		options->firefight_player_faction_mode = _firefight_loadout_rocketfight;
	}
	else if (ff_wname_matches(display_name, L"Low-G Chaos"))
	{
		options->firefight_skull_progression_mode = _firefight_skull_prog_off;
		options->firefight_player_gravity = _firefight_gravity_50;
		options->firefight_player_speed = _firefight_speed_125;
		options->firefight_wave_twists = _ff_twists_every_wave;
		options->firefight_infinite_ammo = _firefight_ammo_bottomless_clip;
		options->firefight_player_faction_mode = _firefight_loadout_fiesta;
	}
	else if (ff_wname_matches(display_name, L"Mythic Firefight"))
	{
		options->firefight_enemy_hp_mult = _firefight_vitality_200;
		options->firefight_enemy_shield_mult = _firefight_vitality_150;
	}
	else if (ff_wname_matches(display_name, L"FF KOTH"))
	{
		options->firefight_submode = _ff_submode_koth;
		options->firefight_koth_hill_time = _ff_koth_60s;
		options->firefight_hvt_bosses = _ff_hvt_on;
	}
	else if (ff_wname_matches(display_name, L"FF Requisition"))
	{
		options->firefight_submode = _ff_submode_requisition;
		options->firefight_req_start_credits = _ff_req_start_500;
		options->firefight_req_earn_rate = _ff_req_rate_100;
		options->firefight_hvt_bosses = _ff_hvt_on;
	}
	else if (ff_wname_matches(display_name, L"FF Escalation"))
	{
		options->firefight_skull_progression_mode = _firefight_skull_prog_off;
		options->firefight_submode = _ff_submode_escalation;
		options->firefight_escalation_kills = _ff_esc_kills_5;
		options->firefight_escalation_ladder = _ff_esc_ladder_classic;
		options->firefight_infinite_ammo = _firefight_ammo_infinite_reserve;
	}
	else if (ff_wname_matches(display_name, L"FF Versus"))
	{
		options->firefight_submode = _ff_submode_versus;
		options->firefight_versus_raider_lives = _ff_vs_lives_5;
		options->firefight_hvt_bosses = _ff_hvt_on;
	}
	else if (ff_wname_matches(display_name, L"FF AI Director"))
	{
		options->firefight_submode = _ff_submode_director;
		options->firefight_director_budget_rate = _ff_dir_rate_100;
		options->firefight_hvt_bosses = _ff_hvt_on;
	}
}

void firefight_variant_cleanup(
	struct game_variant *variant)
{
	struct game_engine_firefight_variant *ff;

	if (!variant)
		return;
	ff = &variant->game_engine_variant.firefight;
	variant->universal_variant.teams = TRUE;
	SET_FLAG(variant->universal_variant.flags, _game_variant_allow_friendly_navpoints_bit, TRUE);
	if (ff->starting_lives == 0 && ff->difficulty == 0 && ff->set_limit == 0 &&
		ff->bonus_lives_per_round == 0 && ff->bonus_lives_per_set == 0 && ff->max_lives_cap == 0)
		ff->starting_lives = 7;
	if (ff->max_lives_cap < 0)
		ff->max_lives_cap = 15;
	if (ff->difficulty >= NUMBER_OF_FIREFIGHT_DIFFICULTIES)
		ff->difficulty = _firefight_difficulty_normal;
	if (ff->wave_faction >= NUMBER_OF_FIREFIGHT_FACTIONS)
		ff->wave_faction = _firefight_faction_covenant;
	if (ff->generator_count < 0 || ff->generator_count > FIREFIGHT_MAX_GENERATORS)
		ff->generator_count = 0;
}

void firefight_variant_options_default(
	struct game_variant_options *options)
{
	if (!options)
		return;
	options->friendly_fire = _friendly_fire_on;
	options->firefight_custom_skulls = 0UL;
	options->firefight_generator_health = 2000;
	options->firefight_score_life_threshold = FIREFIGHT_DEFAULT_SCORE_LIFE_BONUS;
	options->firefight_round_1_skull = 0;
	options->firefight_round_2_skull = 0;
	options->firefight_round_3_skull = 0;
	options->firefight_faction_diplomacy = _firefight_diplomacy_allied_against_players;
	options->firefight_skull_exclude_mask = (1UL << _firefight_skull_blind_bit);
	options->firefight_starting_skulls[0] = 0UL;
	options->firefight_starting_skulls[1] = 0UL;
	options->firefight_unit_toggles = FIREFIGHT_UNIT_MASK_ALL;
	options->firefight_set_escalation = _firefight_escalation_medium;
	options->firefight_dropship_mode = _firefight_dropship_auto;
	options->firefight_next_wave_mode = _firefight_next_wave_reach_default;
	options->firefight_player_faction_mode = _firefight_player_faction_spartan;
	options->firefight_early_vehicle = _firefight_early_vehicle_warthog;
	options->firefight_late_vehicle = _firefight_late_vehicle_scorpion;
	options->firefight_prep_countdown = _firefight_prep_30s;
	options->firefight_skull_progression_mode = _firefight_skull_prog_standard;
	options->firefight_player_shields = _firefight_shields_normal;
	options->firefight_player_speed = _firefight_speed_100;
	options->firefight_player_gravity = _firefight_gravity_100;
	options->firefight_infinite_ammo = _firefight_ammo_normal;
	options->firefight_last_man_boost = TRUE;
	options->firefight_wave_size_scale = _firefight_wave_size_100;
	options->firefight_boss_wave_mode = _firefight_boss_wave_5_only;
	options->firefight_ai_weapon_sandbox = _firefight_ai_weapons_default;
	options->firefight_friendly_ai = _firefight_friendly_ai_off;
	options->firefight_ragdolls = TRUE;
	options->firefight_submode = _ff_submode_classic;
	options->firefight_bonus_duration_sec = 60;
	options->firefight_enemy_hp_mult = _firefight_vitality_100;
	options->firefight_enemy_shield_mult = _firefight_vitality_100;
	options->firefight_round_1_vehicle = _ff_round_veh_none;
	options->firefight_round_2_vehicle = _ff_round_veh_warthog;
	options->firefight_late_vehicle = _ff_round_veh_scorpion;
	options->firefight_wave_twists = _ff_twists_standard;
	options->firefight_bonus_round_style = _ff_bonus_style_rotating;
	options->firefight_hvt_bosses = _ff_hvt_on;
	options->firefight_combo_scoring = TRUE;
	options->firefight_koth_hill_time = _ff_koth_60s;
	options->firefight_req_start_credits = _ff_req_start_500;
	options->firefight_req_earn_rate = _ff_req_rate_100;
	options->firefight_escalation_kills = _ff_esc_kills_8;
	options->firefight_escalation_ladder = _ff_esc_ladder_classic;
	options->firefight_versus_raider_lives = _ff_vs_lives_unlimited;
	options->firefight_director_budget_rate = _ff_dir_rate_100;
	options->firefight_enemy_vehicle_salvage = TRUE;
	options->firefight_custom_tags_pool = TRUE;
	options->firefight_audio_cues = TRUE;
	options->firefight_straggler_rescue = TRUE;
	options->firefight_map_overrides_mode = FALSE;
	options->firefight_revive_enabled = FALSE;
	csmemset(options->firefight_v3_reserved, 0, sizeof(options->firefight_v3_reserved));
}

/* ---------- engine vtable implementation */

static void firefight_dispose(
	void)
{
	firefight_trigger_wave_twist_restore();
	global_gravity = 0.0035651792f;
	cheat.bottomless_clip = FALSE;
	cheat.infinite_ammo = FALSE;
	ff_state.director_cam_active = FALSE;
	ff_state.req_menu_open = FALSE;
}

static boolean firefight_initialize_for_new_map(
	void)
{
	struct game_engine_firefight_variant const *ff = &global_variant.game_engine_variant.firefight;
	struct game_variant_options const *opts = game_variant_options_get();
	short i;

	csmemset(&ff_state, 0, sizeof(ff_state));
	csmemset(g_ff_damage_log, 0, sizeof(g_ff_damage_log));
	g_ff_damage_log_next = 0;
	firefight_generators_dispose_map();
	if (opts && opts->firefight_unit_toggles == 0)
	{
		struct game_variant_options fixed = *opts;
		fixed.firefight_unit_toggles = FIREFIGHT_UNIT_MASK_ALL;
		game_set_game_variant_options(&fixed);
		opts = game_variant_options_get();
	}

	ff_state.current_set = 1;
	ff_state.current_round = 1;
	ff_state.current_wave = 1;
	ff_state.shared_lives_remaining = ff->starting_lives;
	ff_state.max_lives_cap = ff->max_lives_cap;
	ff_state.next_bonus_life_score = (opts && opts->firefight_score_life_threshold > 0) ?
		opts->firefight_score_life_threshold : FIREFIGHT_DEFAULT_SCORE_LIFE_BONUS;
	ff_state.active_dropship.vehicle_index = NONE;
	ff_state.hvt_unit_index = NONE;
	for (i = 0; i < 14; i++)
		ff_state.esc_ladder_weap_tags[i] = NONE;
	for (i = 0; i < FIREFIGHT_MAX_TRACKED_ENEMIES; i++)
		ff_state.tracked_enemy_units[i] = NONE;
	for (i = 0; i < FIREFIGHT_MAX_SET_VEHICLES; i++)
		ff_state.deployed_set_vehicles[i] = NONE;
	for (i = 0; i < FIREFIGHT_MAX_GENERATORS; i++)
		ff_state.generators[i].object_index = NONE;

	/* Synchronize global campaign difficulty and gravity with Firefight variant options */
	game_difficulty_level_set((short)PIN(ff->difficulty, 0, NUMBER_OF_GAME_DIFFICULTY_LEVELS - 1));
	global_gravity = 0.0035651792f;
	if (opts)
	{
		switch (opts->firefight_player_gravity)
		{
		case _firefight_gravity_50:  global_gravity *= 0.50f; break;
		case _firefight_gravity_75:  global_gravity *= 0.75f; break;
		case _firefight_gravity_150: global_gravity *= 1.50f; break;
		default: break;
		}
	}
	ff_state.baseline_gravity = global_gravity;

	firefight_spawner_initialize_map();
	firefight_phase2_on_map_init();
	firefight_setup_faction_allegiances();
	if (ff->generator_count > 0 && !network_game_distributed_client())
	{
		short max_hp = (opts && opts->firefight_generator_health >= 500) ?
			opts->firefight_generator_health : 2000;
		firefight_generators_initialize(ff->generator_count, max_hp);
	}

	firefight_begin_pre_round(1);
	return TRUE;
}

static void firefight_dispose_from_old_map(
	void)
{
	firefight_trigger_wave_twist_restore();
	global_gravity = 0.0035651792f;
	cheat.bottomless_clip = FALSE;
	cheat.infinite_ammo = FALSE;
	ff_state.director_cam_active = FALSE;
	ff_state.req_menu_open = FALSE;
	g_ff_bonus_score_accum = 0;
	g_ff_koth_hill_total = 0;
	firefight_generators_dispose_map();
	if (ff_state.session_elapsed_ticks > 0 && !ff_state.match_won && !ff_state.match_lost && global_scenario_index != NONE)
	{
		firefight_stats_record_match_end(tag_get_name(global_scenario_index));
		ff_state.session_elapsed_ticks = 0;
	}
	firefight_spawner_dispose_map();
}

static void firefight_player_added(
	long player_index)
{
	struct player_datum *player = player_try_and_get(player_index);
	struct game_variant_options const *opts = game_variant_options_get();
	short slot;

	if (!player)
		return;
	slot = (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index);
	if (slot >= 0 && slot < HALO_PORT_MAXIMUM_NETWORK_PLAYERS)
	{
		long start_cr = 0;
		csmemset(&ff_state.player_stats[slot], 0, sizeof(ff_state.player_stats[slot]));
		ff_state.downed_ticks[slot] = 0;
		ff_state.revive_progress_ticks[slot] = 0;
		ff_state.esc_tier[slot] = 0;
		ff_state.esc_tier_kills[slot] = 0;
		if (opts && opts->firefight_submode == _ff_submode_requisition)
		{
			switch (opts->firefight_req_start_credits)
			{
			case _ff_req_start_0:    start_cr = 0; break;
			case _ff_req_start_1000: start_cr = 1000; break;
			case _ff_req_start_2000: start_cr = 2000; break;
			default:                 start_cr = 500; break;
			}
		}
		ff_state.req_credits[slot] = start_cr;
	}
	if (!firefight_phase2_allow_player_team_preservation(player->team_index))
		player->team_index = 0;
	if (player->unit_index != NONE)
	{
		struct unit_datum *unit = unit_try_and_get(player->unit_index);

		if (unit)
		{
			unit->object.owner_team_index = firefight_phase2_allow_player_team_preservation(player->team_index) ?
				firefight_active_enemy_team() : _game_team_player;
		}
		firefight_apply_player_spawn_traits(player_index, player->unit_index);
	}
}

static void firefight_game_ending(
	void)
{
	ff_state.director_cam_active = FALSE;
	ff_state.req_menu_open = FALSE;
}

static void firefight_game_starting(
	void)
{
}

static void firefight_statistics_append(
	long statistic)
{
	(void)statistic;
}

static void firefight_handle_client_message(
	void *message)
{
	(void)message;
}

static void firefight_handle_server_message(
	void *message)
{
	(void)message;
}

static void firefight_pregame_post_rasterize(
	void)
{
}

static void firefight_post_rasterize_objects(
	void)
{
	firefight_hud_post_rasterize();
}

static void firefight_player_update_each_tick(
	long player_index)
{
	(void)player_index;
}

static void firefight_player_killed_player(
	long killing_player_index,
	long killing_object_index,
	long dead_player_index,
	boolean friendly_fire)
{
	short abs_idx;
	short total_players = 0;
	short living_players;

	(void)killing_player_index;
	(void)killing_object_index;
	(void)friendly_fire;
	if (!firefight_active() || dead_player_index == NONE)
		return;

	abs_idx = (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(dead_player_index);
	if (abs_idx >= 0 && abs_idx < HALO_PORT_MAXIMUM_NETWORK_PLAYERS)
	{
		ff_state.player_stats[abs_idx].deaths++;
		ff_state.player_stats[abs_idx].current_spree = 0;
		ff_state.downed_ticks[abs_idx] = 0;
		ff_state.revive_progress_ticks[abs_idx] = 0;
	}

	{
		struct game_variant_options const *vs_opts = game_variant_options_get();
		if (vs_opts && (vs_opts->firefight_submode == _ff_submode_versus || vs_opts->firefight_submode == _ff_submode_director))
		{
			struct player_datum *dead_pl = player_try_and_get(dead_player_index);
			struct player_datum *kill_pl = (killing_player_index != NONE) ? player_try_and_get(killing_player_index) : NULL;
			boolean is_friendly = (kill_pl && dead_pl && kill_pl->team_index == dead_pl->team_index);
			if (dead_pl && dead_pl->team_index == 1)
			{
				if (vs_opts->firefight_submode == _ff_submode_versus && ff_state.versus_raider_lives_remaining > 0)
					ff_state.versus_raider_lives_remaining--;
				if (kill_pl && !is_friendly && killing_player_index != dead_player_index)
				{
					short k_abs = (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(killing_player_index);
					if (k_abs >= 0 && k_abs < HALO_PORT_MAXIMUM_NETWORK_PLAYERS)
					{
						ff_state.player_stats[k_abs].kills++;
						ff_state.player_stats[k_abs].score += 300L;
						g_ff_bonus_score_accum += 300L;
						ff_state.team_score = firefight_team_total_score();
						firefight_check_bonus_life_threshold();
					}
				}
				return;
			}
			else if (dead_pl && dead_pl->team_index == 0 && kill_pl && !is_friendly && kill_pl->team_index == 1)
			{
				short k_abs = (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(killing_player_index);
				if (k_abs >= 0 && k_abs < HALO_PORT_MAXIMUM_NETWORK_PLAYERS)
				{
					ff_state.player_stats[k_abs].kills++;
					ff_state.player_stats[k_abs].score += 300L;
				}
			}
		}
	}

	if (ff_state.shared_lives_remaining > 0)
		ff_state.shared_lives_remaining--;

	living_players = firefight_count_living_players(&total_players);
	if (ff_state.shared_lives_remaining == 0 && living_players == 1 && !ff_state.last_man_standing_announced)
	{
		struct game_variant_options const *opts = game_variant_options_get();
		ff_state.last_man_standing_announced = TRUE;
		firefight_announce_banner(_ff_banner_last_man_standing, 0, 4 * TICKS_PER_SECOND);
		firefight_play_audio_cue(_ff_cue_last_man);
		if (!opts || opts->firefight_last_man_boost)
		{
			struct data_iterator p_iter;
			struct player_datum *p_dat;
			data_iterator_new(&p_iter, player_data);
			while ((p_dat = (struct player_datum *)data_iterator_next(&p_iter)) != NULL)
			{
				if (!p_dat->quit_out_of_game && p_dat->unit_index != NONE &&
					!firefight_phase2_allow_player_team_preservation(p_dat->team_index))
				{
					struct unit_datum *su = (struct unit_datum *)object_try_and_get_and_verify_type(
						p_dat->unit_index, _object_mask_unit);
					if (su && !TEST_FLAG(su->object.damage_flags, _object_dead_bit))
					{
						su->object.shield_vitality = MAX(su->object.shield_vitality, 1.5f);
						p_dat->speed_multiplier *= 1.20f;
					}
				}
			}
		}
	}
}

static void firefight_apply_tick_player_traits(
	void)
{
	struct game_variant_options const *opts = game_variant_options_get();
	struct data_iterator iter;
	struct player_datum *player;
	byte ammo_mode = opts ? opts->firefight_infinite_ammo : _firefight_ammo_normal;

	cheat.bottomless_clip = (ammo_mode == _firefight_ammo_bottomless_clip);
	cheat.infinite_ammo = (ammo_mode != _firefight_ammo_normal);

	if (!player_data)
		return;

	data_iterator_new(&iter, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iter)) != NULL)
	{
		struct unit_datum *unit;

		if (player->team_index != 0 && !firefight_phase2_allow_player_team_preservation(player->team_index))
			player->team_index = 0;
		if (player->unit_index == NONE)
			continue;
		unit = (struct unit_datum *)object_try_and_get_and_verify_type(player->unit_index, _object_mask_unit);
		if (!unit)
			continue;
		if (!TEST_FLAG(unit->object.damage_flags, _object_dead_bit))
			ff_state.any_player_has_spawned = TRUE;
		if (unit->object.owner_team_index != _game_team_player &&
			!firefight_phase2_allow_player_team_preservation(player->team_index))
		{
			unit->object.owner_team_index = _game_team_player;
		}
		{
			real base_speed = 1.0f;
			if (opts)
			{
				switch (opts->firefight_player_speed)
				{
				case _firefight_speed_75:  base_speed = 0.75f; break;
				case _firefight_speed_125: base_speed = 1.25f; break;
				case _firefight_speed_150: base_speed = 1.50f; break;
				default:                   base_speed = 1.00f; break;
				}
			}
			if (ff_state.active_wave_twist == _ff_twist_speed_frenzy)
				base_speed *= 1.20f;
			if (firefight_phase2_allow_player_team_preservation(player->team_index))
				unit->object.owner_team_index = firefight_active_enemy_team();
			else if (ff_state.last_man_standing_announced && (!opts || opts->firefight_last_man_boost))
				base_speed *= 1.20f;
			{
				short p_abs = (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(iter.datum_index);
				if (p_abs >= 0 && p_abs < HALO_PORT_MAXIMUM_NETWORK_PLAYERS && ff_state.downed_ticks[p_abs] > 0)
				{
					if (TEST_FLAG(unit->object.flags, _object_outside_of_map_bit))
					{
						ff_state.downed_ticks[p_abs] = 0;
						ff_state.revive_progress_ticks[p_abs] = 0;
						unit_kill(player->unit_index);
						continue;
					}
					if (unit->object.parent_object_index != NONE)
						unit_exit_seat_end(player->unit_index);
					base_speed *= 0.25f;
					unit->object.shield_vitality = 0.0f;
					unit->object.shield_stun_ticks = TICKS_PER_SECOND;
					SET_FLAG(unit->unit.control_flags, _unit_control_crouch_modifier_bit, TRUE);
					unit->unit.control_flags &= ~(
						FLAG(_unit_control_jump_bit) |
						FLAG(_unit_control_action_bit) |
						FLAG(_unit_control_use_equipment_bit) |
						FLAG(_unit_control_weapon_reload_bit) |
						FLAG(_unit_control_weapon_primary_trigger_bit) |
						FLAG(_unit_control_weapon_secondary_trigger_bit) |
						FLAG(_unit_control_throw_grenade_bit) |
						FLAG(_unit_control_swap_weapons_bit));
				}
			}
			player->speed_multiplier = base_speed;
		}

		if (!network_game_distributed_client() && ammo_mode != _firefight_ammo_normal && (game_time_get() % 15) == 0)
		{
			short slot;

			for (slot = 0; slot < 4; slot++)
			{
				long weap_idx = unit->unit.weapon_object_indices[slot];
				struct weapon_datum *weap;
				struct weapon_definition *weap_def;
				short m;

				if (weap_idx == NONE)
					continue;
				weap = (struct weapon_datum *)object_try_and_get_and_verify_type(weap_idx, _object_mask_weapon);
				if (!weap)
					continue;
				weap->weapon.age = 0.0f;
				weap->weapon.heat = 0.0f;
				weap_def = weapon_definition_get(weap->definition_index);
				if (!weap_def)
					continue;
				for (m = 0; m < weap_def->weapon.magazines.count && m < 2; m++)
				{
					struct weapon_magazine_definition *mag_def = TAG_BLOCK_GET_ELEMENT(
						&weap_def->weapon.magazines, m, struct weapon_magazine_definition);
					if (!mag_def)
						continue;
					if (mag_def->rounds_total_maximum > 0 &&
						weap->weapon.magazines[m].rounds_total < mag_def->rounds_total_maximum)
					{
						weap->weapon.magazines[m].rounds_total = mag_def->rounds_total_maximum;
					}
					if (ammo_mode == _firefight_ammo_bottomless_clip &&
						mag_def->rounds_loaded_maximum > 0)
					{
						weap->weapon.magazines[m].rounds_loaded = mag_def->rounds_loaded_maximum;
						weap->weapon.magazines[m].state = 0;
						weap->weapon.magazines[m].state_timer = 0;
					}
				}
			}
		}
	}
}

static void firefight_update(
	void)
{
	struct game_engine_firefight_variant const *ff = &global_variant.game_engine_variant.firefight;
	struct game_variant_options const *opts = game_variant_options_get();
	short total_players = 0;
	short living_players;

	if (!firefight_active())
		return;

	/* Feature 4: Total Session Game Time Counter (advances every tick while match is active) */
	if (!ff_state.match_won && !ff_state.match_lost)
		ff_state.session_elapsed_ticks++;

	if (ff_state.banner_timer_ticks > 0)
		ff_state.banner_timer_ticks--;
	if (ff_state.ordnance_navpoint_ticks > 0)
		ff_state.ordnance_navpoint_ticks--;

	firefight_apply_tick_player_traits();

	if (network_game_distributed_client())
	{
		short g;
		short ps;
		if (ff_state.phase_timer_ticks > 0)
			ff_state.phase_timer_ticks--;
		if (ff_state.next_wave_timer_ticks > 0)
			ff_state.next_wave_timer_ticks--;
		if (ff_state.combo_timer_ticks > 0)
			ff_state.combo_timer_ticks--;
		if (ff_state.director_skull_trap_ticks > 0)
			ff_state.director_skull_trap_ticks--;
		for (g = 0; g < ff_state.generator_count && g < FIREFIGHT_MAX_GENERATORS; g++)
		{
			if (ff_state.generators[g].lockdown_ticks > 0)
				ff_state.generators[g].lockdown_ticks--;
		}
		for (ps = 0; ps < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; ps++)
		{
			if (ff_state.downed_ticks[ps] > 0)
				ff_state.downed_ticks[ps]--;
		}
		return;
	}
	if (ff_state.session_elapsed_ticks <= 2)
	{
		firefight_cleanup_natural_multiplayer_sandbox(ff_state.session_elapsed_ticks == 1);
		if (ff_state.session_elapsed_ticks == 2 &&
			ff_state.current_set == 1 &&
			ff_state.current_round == 1 &&
			ff_state.deployed_set_vehicle_count == 0)
		{
			firefight_spawn_scheduled_round_vehicles(1, FALSE);
		}
	}
	if (ff_state.session_elapsed_ticks == 5 &&
		(ff->ordnance_drops == _firefight_ordnance_per_round ||
			ff->ordnance_drops == _firefight_ordnance_frequent ||
			ff->ordnance_drops == _firefight_ordnance_per_set))
	{
		firefight_spawn_ordnance_drop(FALSE);
	}
	firefight_update_dropships_and_vehicles();
	firefight_generators_update();
	firefight_prune_dead_tracked_enemies();
	ff_state.team_score = firefight_team_total_score();
	firefight_phase2_update();
	firefight_check_bonus_life_threshold();

	/* Update Downed / Revive timers */
	if (player_data && opts && opts->firefight_revive_enabled)
	{
		short standing_t0 = 0;
		short downed_t0 = 0;
		boolean slot_active[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];
		short si;
		struct data_iterator d_iter;
		struct player_datum *d_pl;

		csmemset(slot_active, 0, sizeof(slot_active));
		data_iterator_new(&d_iter, player_data);
		while ((d_pl = (struct player_datum *)data_iterator_next(&d_iter)) != NULL)
		{
			short d_abs = (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(d_iter.datum_index);
			struct unit_datum *du;
			if (d_abs < 0 || d_abs >= HALO_PORT_MAXIMUM_NETWORK_PLAYERS)
				continue;
			if (d_pl->quit_out_of_game || firefight_phase2_allow_player_team_preservation(d_pl->team_index))
			{
				ff_state.downed_ticks[d_abs] = 0;
				ff_state.revive_progress_ticks[d_abs] = 0;
				continue;
			}
			slot_active[d_abs] = TRUE;
			du = (d_pl->unit_index != NONE) ? unit_try_and_get(d_pl->unit_index) : NULL;
			if (!du || TEST_FLAG(du->object.damage_flags, _object_dead_bit))
			{
				ff_state.downed_ticks[d_abs] = 0;
				ff_state.revive_progress_ticks[d_abs] = 0;
				continue;
			}
			if (ff_state.downed_ticks[d_abs] > 0)
			{
				real_point3d dpos;
				boolean being_revived = FALSE;
				long reviver_player = NONE;
				struct data_iterator r_iter;
				struct player_datum *r_pl;

				downed_t0++;
				object_get_origin(d_pl->unit_index, &dpos);
				data_iterator_new(&r_iter, player_data);
				while ((r_pl = (struct player_datum *)data_iterator_next(&r_iter)) != NULL)
				{
					short r_abs = (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(r_iter.datum_index);
					struct unit_datum *ru;
					real_point3d rpos;
					if (r_iter.datum_index == d_iter.datum_index || r_pl->quit_out_of_game ||
						firefight_phase2_allow_player_team_preservation(r_pl->team_index) ||
						r_abs < 0 || r_abs >= HALO_PORT_MAXIMUM_NETWORK_PLAYERS ||
						ff_state.downed_ticks[r_abs] > 0)
						continue;
					ru = (r_pl->unit_index != NONE) ? unit_try_and_get(r_pl->unit_index) : NULL;
					if (!ru || TEST_FLAG(ru->object.damage_flags, _object_dead_bit))
						continue;
					object_get_origin(r_pl->unit_index, &rpos);
					if (distance3d(&dpos, &rpos) <= 2.8f &&
						TEST_FLAG(ru->unit.control_flags, _unit_control_action_bit))
					{
						being_revived = TRUE;
						reviver_player = r_iter.datum_index;
						break;
					}
				}
				if (being_revived)
				{
					ff_state.revive_progress_ticks[d_abs]++;
					if (ff_state.revive_progress_ticks[d_abs] >= 3 * TICKS_PER_SECOND)
					{
						short r_abs = (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(reviver_player);
						ff_state.downed_ticks[d_abs] = 0;
						ff_state.revive_progress_ticks[d_abs] = 0;
						du->object.body_vitality = 0.65f;
						if (opts && opts->firefight_player_shields == _firefight_shields_none)
							du->object.shield_vitality = 0.0f;
						else if (opts && opts->firefight_player_shields == _firefight_shields_half)
							du->object.shield_vitality = 0.5f;
						else
							du->object.shield_vitality = 1.0f;
						if (r_abs >= 0 && r_abs < HALO_PORT_MAXIMUM_NETWORK_PLAYERS)
						{
							ff_state.player_stats[r_abs].score += 100L;
							g_ff_bonus_score_accum += 100L;
						}
						firefight_play_audio_cue(_ff_cue_req_buy);
					}
				}
				else
				{
					if (ff_state.revive_progress_ticks[d_abs] > 0)
						ff_state.revive_progress_ticks[d_abs]--;
					ff_state.downed_ticks[d_abs]--;
					if (ff_state.downed_ticks[d_abs] <= 0)
					{
						ff_state.downed_ticks[d_abs] = 0;
						ff_state.revive_progress_ticks[d_abs] = 0;
						unit_kill(d_pl->unit_index);
					}
				}
			}
			else
			{
				standing_t0++;
			}
		}

		for (si = 0; si < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; si++)
		{
			if (!slot_active[si])
			{
				ff_state.downed_ticks[si] = 0;
				ff_state.revive_progress_ticks[si] = 0;
			}
		}

		if (standing_t0 == 0 && downed_t0 > 0)
		{
			data_iterator_new(&d_iter, player_data);
			while ((d_pl = (struct player_datum *)data_iterator_next(&d_iter)) != NULL)
			{
				short d_abs = (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(d_iter.datum_index);
				if (!d_pl->quit_out_of_game && !firefight_phase2_allow_player_team_preservation(d_pl->team_index) &&
					d_abs >= 0 && d_abs < HALO_PORT_MAXIMUM_NETWORK_PLAYERS &&
					ff_state.downed_ticks[d_abs] > 0 && d_pl->unit_index != NONE)
				{
					ff_state.downed_ticks[d_abs] = 0;
					ff_state.revive_progress_ticks[d_abs] = 0;
					unit_kill(d_pl->unit_index);
				}
			}
		}
	}

	/* Check wipe / defeat condition */
	living_players = firefight_count_living_players(&total_players);
	if (!ff_state.match_lost && !ff_state.match_won && ff_state.any_player_has_spawned &&
		total_players > 0 && living_players == 0 &&
		(ff_state.shared_lives_remaining == 0 || firefight_skull_active(_firefight_skull_iron_bit)))
	{
		ff_state.shared_lives_remaining = 0;
		ff_state.wipe_defeat_timer_ticks++;
		if (ff_state.wipe_defeat_timer_ticks >= 3 * TICKS_PER_SECOND)
		{
			ff_state.match_lost = TRUE;
			ff_state.director_cam_active = FALSE;
			ff_state.req_menu_open = FALSE;
			ff_state.phase_state = _ff_phase_defeat;
			ff_state.phase_timer_ticks = 5 * TICKS_PER_SECOND;
			firefight_announce_banner(_ff_banner_defeat, 0, 5 * TICKS_PER_SECOND);
			firefight_play_audio_cue(_ff_cue_defeat);
			if (global_scenario_index != NONE)
				firefight_stats_record_match_end(tag_get_name(global_scenario_index));
			return;
		}
	}
	else
	{
		ff_state.wipe_defeat_timer_ticks = 0;
	}

	if (ff_state.phase_timer_ticks > 0)
		ff_state.phase_timer_ticks--;

	switch (ff_state.phase_state)
	{
	case _ff_phase_pre_set:
	case _ff_phase_pre_round:
		if (ff_state.phase_timer_ticks <= 0)
			firefight_begin_wave(1);
		break;

	case _ff_phase_wave_spawning:
		if (ff_state.phase_timer_ticks <= 0)
		{
			short spawned = firefight_spawn_wave(
				ff_state.current_set,
				ff_state.current_round,
				ff_state.current_wave,
				FALSE);

			ff_state.enemies_total_in_wave = spawned;
			ff_state.phase_state = _ff_phase_wave_active;
			{
				byte hvt_mode = opts ? opts->firefight_hvt_bosses : _ff_hvt_on;
				boolean is_boss = firefight_wave_will_have_heavy_or_boss(
					ff_state.current_set, ff_state.current_round, ff_state.current_wave);
				if ((hvt_mode == _ff_hvt_every_wave) || (hvt_mode == _ff_hvt_on && is_boss))
					firefight_spawner_spawn_hvt_boss(ff_state.current_set, ff_state.current_round, ff_state.current_wave);
			}
		}
		break;

	case _ff_phase_wave_active:
	{
		boolean advance_wave = FALSE;
		byte wave_mode = opts ? opts->firefight_next_wave_mode : _firefight_next_wave_reach_default;

		ff_state.wave_elapsed_ticks++;
		if (ff_state.next_wave_timer_ticks > 0)
			ff_state.next_wave_timer_ticks--;

		if (ff_state.enemies_alive > 0 && ff_state.enemies_alive <= FIREFIGHT_STRAGGLER_THRESHOLD)
			ff_state.straggler_navpoints_active = TRUE;

		if (ff_state.enemies_alive <= 0 && firefight_queued_enemies_count() <= 0)
		{
			advance_wave = TRUE;
		}
		else if (ff_state.current_wave < FIREFIGHT_WAVES_PER_ROUND &&
			firefight_queued_enemies_count() <= 0)
		{
			if (wave_mode == _firefight_next_wave_reach_default &&
				ff_state.enemies_alive <= FIREFIGHT_REINFORCEMENT_THRESHOLD &&
				ff_state.wave_elapsed_ticks >= 10 * TICKS_PER_SECOND)
			{
				advance_wave = TRUE;
			}
			else if (wave_mode >= _firefight_next_wave_timer_30s &&
				ff_state.next_wave_timer_ticks <= 0)
			{
				advance_wave = TRUE;
			}
		}

		if (advance_wave)
		{
			ff_state.phase_state = _ff_phase_wave_clear;
			ff_state.phase_timer_ticks = 3 * TICKS_PER_SECOND;
			firefight_phase2_on_wave_clear();
		}
		break;
	}

	case _ff_phase_wave_clear:
		if (ff_state.phase_timer_ticks <= 0)
		{
			if (ff_state.current_wave < FIREFIGHT_WAVES_PER_ROUND)
			{
				firefight_begin_wave((short)(ff_state.current_wave + 1));
			}
			else if (ff_state.current_round < FIREFIGHT_ROUNDS_PER_SET)
			{
				firefight_add_shared_lives(ff->bonus_lives_per_round);
				firefight_begin_pre_round((short)(ff_state.current_round + 1));
			}
			else if (ff->bonus_round_enabled && !ff_state.in_bonus_round)
			{
				short bonus_secs = (opts && opts->firefight_bonus_duration_sec >= 15) ?
					opts->firefight_bonus_duration_sec : 60;
				/* Enter configured Bonus Round (despawn Round 5 vehicle first, ejecting passengers) */
				firefight_despawn_round_vehicles();
				ff_state.in_bonus_round = TRUE;
				ff_state.phase_state = _ff_phase_bonus_round;
				ff_state.phase_timer_ticks = bonus_secs * TICKS_PER_SECOND;
				firefight_phase2_on_bonus_round_start();
				firefight_recalculate_skulls_and_multiplier();
				firefight_spawn_wave(ff_state.current_set, ff_state.current_round, 1, TRUE);
				firefight_announce_banner(_ff_banner_bonus_round, ff_state.active_bonus_style, 4 * TICKS_PER_SECOND);
			}
			else
			{
				ff_state.in_bonus_round = FALSE;
				ff_state.phase_state = _ff_phase_set_complete;
				ff_state.phase_timer_ticks = 5 * TICKS_PER_SECOND;
				firefight_despawn_round_vehicles();
				firefight_despawn_set_vehicles();
				firefight_add_shared_lives(ff->bonus_lives_per_set);
				skulls_unlock_next_by_milestone("Firefight set completed");
				firefight_announce_banner(_ff_banner_set_complete, ff_state.current_set, 4 * TICKS_PER_SECOND);
			}
		}
		break;

	case _ff_phase_bonus_round:
		if (ff_state.enemies_alive <= 4 && ff_state.phase_timer_ticks > 8 * TICKS_PER_SECOND)
			firefight_spawn_wave(ff_state.current_set, ff_state.current_round, 1, TRUE);
		if (ff_state.phase_timer_ticks <= 0)
		{
			ff_state.in_bonus_round = FALSE;
			firefight_spawner_clear_active_wave_enemies();
			firefight_recalculate_skulls_and_multiplier();
			ff_state.phase_state = _ff_phase_set_complete;
			ff_state.phase_timer_ticks = 5 * TICKS_PER_SECOND;
			firefight_despawn_set_vehicles();
			firefight_add_shared_lives(ff->bonus_lives_per_set);
			skulls_unlock_next_by_milestone("Firefight set completed");
			firefight_announce_banner(_ff_banner_set_complete, ff_state.current_set, 4 * TICKS_PER_SECOND);
		}
		break;

	case _ff_phase_set_complete:
		if (ff_state.phase_timer_ticks <= 0)
		{
			if (ff->set_limit > 0 && ff_state.current_set >= ff->set_limit)
			{
				ff_state.match_won = TRUE;
				ff_state.director_cam_active = FALSE;
				ff_state.req_menu_open = FALSE;
				ff_state.phase_state = _ff_phase_victory;
				ff_state.phase_timer_ticks = 5 * TICKS_PER_SECOND;
				firefight_announce_banner(_ff_banner_victory, ff_state.current_set, 5 * TICKS_PER_SECOND);
				firefight_play_audio_cue(_ff_cue_victory);
				campaign_score_level_won();
				if (global_scenario_index != NONE)
					firefight_stats_record_match_end(tag_get_name(global_scenario_index));
			}
			else
			{
				ff_state.current_set++;
				firefight_begin_pre_round(1);
			}
		}
		break;

	case _ff_phase_victory:
	case _ff_phase_defeat:
	default:
		break;
	}
}

static long firefight_get_player_score(
	long player_index,
	enum get_score_type score_type)
{
	if (score_type == _get_score_team)
	{
		struct player_datum *pl = (player_index != NONE) ? player_try_and_get(player_index) : NULL;
		return firefight_get_team_score(pl ? pl->team_index : 0);
	}
	return firefight_player_total_score(player_index);
}

static wchar_t *firefight_format_player_score(
	long player_index,
	wchar_t *out_str)
{
	if (out_str)
		usnprintf(out_str, 64, L"%ld", firefight_player_total_score(player_index));
	return out_str;
}

static wchar_t *firefight_format_score_name(
	wchar_t *out_str)
{
	if (out_str)
		ustrcpy(out_str, L"Score");
	return out_str;
}

static wchar_t *firefight_format_team_name(
	long team_index,
	wchar_t *out_str)
{
	long sum = 0;
	if (team_index == 0)
	{
		sum = firefight_team_total_score();
	}
	else if (player_data)
	{
		struct data_iterator iter;
		struct player_datum *pl;
		data_iterator_new(&iter, player_data);
		while ((pl = (struct player_datum *)data_iterator_next(&iter)) != NULL)
		{
			if (!pl->quit_out_of_game && pl->team_index == team_index)
				sum += firefight_player_total_score(iter.datum_index);
		}
	}
	if (out_str)
		usnprintf(out_str, 64, L"%ld", sum);
	return out_str;
}

static boolean firefight_allow_pick_up(
	long unit_index,
	long weapon_index)
{
	struct game_variant_options const *opts = game_variant_options_get();
	(void)unit_index;
	(void)weapon_index;
	if (firefight_active() && opts && opts->firefight_submode == _ff_submode_escalation)
		return FALSE;
	return TRUE;
}

static void firefight_player_damaged_player(
	long damaging_player_index,
	long dead_player_index,
	boolean damage_type)
{
	(void)damaging_player_index;
	(void)dead_player_index;
	(void)damage_type;
}

static boolean firefight_format_message(
	long player_index,
	long message,
	long message_data,
	wchar_t *buffer,
	long buffer_size)
{
	(void)player_index;
	(void)message;
	(void)message_data;
	(void)buffer;
	(void)buffer_size;
	return FALSE;
}

static void firefight_prespawn_player_update(
	long player_index)
{
	struct player_datum *player = player_try_and_get(player_index);

	if (player && !firefight_phase2_allow_player_team_preservation(player->team_index))
		player->team_index = 0;
}

static boolean firefight_test_flag(
	long flag)
{
	return flag == 1;
}

static long firefight_did_player_win(
	long player_index)
{
	if (firefight_uses_versus_teams() && player_index != NONE)
	{
		struct player_datum *pl = player_try_and_get(player_index);
		if (pl && pl->team_index == 1)
			return ff_state.match_lost ? 1 : 0;
	}
	return ff_state.match_won ? 1 : 0;
}

struct game_engine firefight_engine =
{
	"firefight",
	game_engine_firefight,
	firefight_dispose,
	firefight_initialize_for_new_map,
	firefight_dispose_from_old_map,
	firefight_player_added,
	firefight_game_ending,
	firefight_game_starting,
	firefight_statistics_append,
	firefight_handle_client_message,
	firefight_handle_server_message,
	firefight_pregame_post_rasterize,
	firefight_post_rasterize_objects,
	firefight_player_update_each_tick,
	NULL,
	NULL,
	NULL,
	firefight_update,
	firefight_get_player_score,
	firefight_format_player_score,
	firefight_format_score_name,
	firefight_format_team_name,
	firefight_allow_pick_up,
	firefight_player_damaged_player,
	firefight_player_killed_player,
	firefight_format_message,
	NULL,
	firefight_prespawn_player_update,
	NULL,
	NULL,
	NULL,
	firefight_test_flag,
	NULL,
	firefight_did_player_win
};

/* ---------- Phase 2: KOTH, HVT Bosses, Wave Twists, Combo, Map Triggers & Audio */

char const *firefight_wave_twist_name(byte twist_id)
{
	static char const *const names[NUMBER_OF_FF_WAVE_TWISTS] = {
		"NONE",
		"LOW GRAVITY SURGE",
		"BLACKOUT / CLOAK",
		"HEAVY ARMOR",
		"SPEED FRENZY",
		"EXPLOSIVE BARRAGE",
		"ORDNANCE RAIN",
		"CHAMPION SQUAD",
		"DOUBLE SCORE"
	};
	return (twist_id < NUMBER_OF_FF_WAVE_TWISTS) ? names[twist_id] : "NONE";
}

char const *firefight_hvt_title_name(short title_id)
{
	static char const *const names[NUMBER_OF_FF_HVT_TITLES] = {
		"WARLORD 'VADUM",
		"ALPHA HUNTER",
		"CARRIER PRIME",
		"MONITOR GUARDIAN",
		"COMMANDER KEYES",
		"ZEALOT FIELD MASTER",
		"SPEC-OPS COMMANDER",
		"FLOOD JUGGERNAUT",
		"SENTINEL ENFORCER",
		"HERETIC LEADER"
	};
	return (title_id >= 0 && title_id < NUMBER_OF_FF_HVT_TITLES) ? names[title_id] : "HIGH-VALUE TARGET";
}

char const *firefight_bonus_style_name(byte style_id)
{
	static char const *const names[NUMBER_OF_FIREFIGHT_BONUS_STYLES] = {
		"ROTATING",
		"GRUNTPOCALYPSE",
		"SNIPER PINATA",
		"FLOOD FRENZY",
		"BANSHEE SWARM",
		"ELITE ZEALOT DUEL",
		"VEHICLE STAMPEDE"
	};
	return (style_id < NUMBER_OF_FIREFIGHT_BONUS_STYLES) ? names[style_id] : "GRUNTPOCALYPSE";
}

void firefight_play_audio_cue(short cue_id)
{
	struct game_variant_options const *opts = game_variant_options_get();
	short sound_idx = 0;
	long mp_sound = NONE;

	if (!network_game_distributed_client())
	{
		ff_state.audio_cue_seq++;
		ff_state.audio_cue_id = (byte)cue_id;
	}
	if (opts && !opts->firefight_audio_cues)
		return;
	switch (cue_id)
	{
	case _ff_cue_boss_incoming:
		sound_idx = 2;
		mp_sound = 0x1D; /* _multiplayer_sound_countdown_for_respawn */
		break;
	case _ff_cue_generator_alert:
		sound_idx = 2;
		break;
	case _ff_cue_defeat:
		sound_idx = 2;
		mp_sound = 0x1; /* _multiplayer_sound_game_over */
		break;
	case _ff_cue_hvt_slain:
		sound_idx = 0;
		mp_sound = 0x10; /* _multiplayer_sound_killtacular_kill */
		break;
	case _ff_cue_koth_captured:
		sound_idx = 0;
		mp_sound = 0x1B; /* _multiplayer_sound_teleporter_activate */
		break;
	case _ff_cue_victory:
		sound_idx = 0;
		mp_sound = 0x11; /* _multiplayer_sound_running_riot */
		break;
	case _ff_cue_tier_up:
		sound_idx = 0;
		mp_sound = 0x1F; /* _multiplayer_sound_respawn */
		break;
	case _ff_cue_last_man:
		sound_idx = 2;
		mp_sound = 0x12; /* _multiplayer_sound_killing_spree */
		break;
	case _ff_cue_bonus_round:
		sound_idx = 0;
		mp_sound = 0xE; /* _multiplayer_sound_double_kill */
		break;
	case _ff_cue_req_buy:
		sound_idx = 4; /* click */
		break;
	default:
		sound_idx = 1;
		break;
	}
	if (mp_sound != NONE)
		game_engine_play_multiplayer_sound(mp_sound);
	else
		ui_play_audio_feedback_sound(sound_idx);
}

void firefight_trigger_wave_twist_restore(void)
{
	if (ff_state.baseline_gravity > 0.0f)
		global_gravity = ff_state.baseline_gravity;
	if (ff_state.active_wave_twist != _ff_twist_none)
	{
		ff_state.active_wave_twist = _ff_twist_none;
		firefight_recalculate_skulls_and_multiplier();
	}
}

void firefight_evaluate_map_triggers(short event_type, short event_param)
{
	int t;

	for (t = 0; t < 16; t++)
	{
		unsigned char active = 0, cond = 0, act = 0, chan = 0;
		short param = 0;
		real_point3d zone_pt;
		boolean have_zone = FALSE;
		zone_pt.x = 0.0f; zone_pt.y = 0.0f; zone_pt.z = 0.0f;

		if (!forge_ff_get_trigger_raw(t, &active, &cond, &act, &chan, &param))
			continue;
		if (!active || cond != (unsigned char)event_type)
			continue;
		if ((cond == _ff_trig_cond_player_enter_zone ||
			 cond == _ff_trig_cond_wave_start ||
			 cond == _ff_trig_cond_round_start ||
			 cond == _ff_trig_cond_boss_wave ||
			 cond == _ff_trig_cond_generator_lost) &&
			chan != 0 && (short)chan != event_param)
		{
			continue;
		}
		if ((ff_state.map_triggers_fired_mask & (1U << t)) != 0 &&
			cond != _ff_trig_cond_wave_start &&
			cond != _ff_trig_cond_round_start)
		{
			continue;
		}
		ff_state.map_triggers_fired_mask |= (1U << t);

		{
			float xyz[96];
			float rads[32];
			unsigned char chans[32];
			int n = forge_ff_get_zone_markers(14, xyz, rads, chans, 32);
			int m;
			for (m = 0; m < n; m++)
			{
				if (chans[m] == chan || chan == 0)
				{
					zone_pt.x = xyz[m * 3 + 0];
					zone_pt.y = xyz[m * 3 + 1];
					zone_pt.z = xyz[m * 3 + 2];
					have_zone = TRUE;
					break;
				}
			}
		}

		switch (act)
		{
		case _ff_trig_act_spawn_ordnance:
			firefight_spawn_ordnance_drop(param > 0);
			break;
		case _ff_trig_act_spawn_squad:
			firefight_spawner_spawn_custom_trigger_squad(have_zone ? &zone_pt : NULL, param > 0 ? param : 4, FALSE);
			break;
		case _ff_trig_act_spawn_boss:
			firefight_spawner_spawn_hvt_boss(ff_state.current_set, ff_state.current_round, ff_state.current_wave);
			break;
		case _ff_trig_act_activate_twist:
			firefight_trigger_wave_twist_restore();
			ff_state.active_wave_twist = (byte)PIN(param > 0 ? param : 1, 1, NUMBER_OF_FF_WAVE_TWISTS - 1);
			if (ff_state.active_wave_twist == _ff_twist_low_grav && ff_state.baseline_gravity > 0.0f)
				global_gravity = ff_state.baseline_gravity * 0.45f;
			firefight_recalculate_skulls_and_multiplier();
			firefight_announce_banner(_ff_banner_wave_twist, ff_state.active_wave_twist, 4 * TICKS_PER_SECOND);
			break;
		case _ff_trig_act_bonus_life:
			firefight_add_shared_lives(param > 0 ? param : 1);
			firefight_announce_banner(_ff_banner_bonus_life, param > 0 ? param : 1, 3 * TICKS_PER_SECOND);
			break;
		case _ff_trig_act_grant_req:
		{
			short p;
			long cr = (param > 0) ? (long)param : 250L;
			for (p = 0; p < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; p++)
				ff_state.req_credits[p] += cr;
			break;
		}
		case _ff_trig_act_banner_alert:
			firefight_announce_banner(_ff_banner_trigger_event, param, 4 * TICKS_PER_SECOND);
			break;
		default:
			break;
		}
	}
}

static void firefight_phase2_on_map_init(void)
{
	struct game_variant_options const *opts = game_variant_options_get();
	unsigned char cfg[10];
	short p;

	ff_state.director_cam_active = FALSE;
	g_ff_bonus_score_accum = 0;
	g_ff_koth_hill_total = 0;
	ff_state.map_triggers_fired_mask = 0;

	/* Apply authored [FirefightMapConfig] if enabled & map defaults take precedence */
	csmemset(cfg, 0, sizeof(cfg));
	if (forge_ff_get_map_config_raw(cfg, sizeof(cfg)) && cfg[0] != 0)
	{
		if (!opts || !opts->firefight_map_overrides_mode || cfg[9] != 0)
		{
			struct game_variant_options updated;
			if (opts)
			{
				updated = *opts;
				updated.firefight_submode = cfg[1];
				updated.firefight_wave_twists = cfg[6];
				updated.firefight_hvt_bosses = cfg[7];
				updated.firefight_bonus_round_style = cfg[8];
				game_set_game_variant_options(&updated);
				opts = game_variant_options_get();
			}
			global_variant.game_engine_variant.firefight.wave_faction = cfg[2];
			global_variant.game_engine_variant.firefight.difficulty = cfg[3];
			game_difficulty_level_set((short)PIN(cfg[3], 0, NUMBER_OF_GAME_DIFFICULTY_LEVELS - 1));
			if (cfg[4] <= 10)
				global_variant.game_engine_variant.firefight.set_limit = cfg[4];
			if ((signed char)cfg[5] != 0)
				ff_state.shared_lives_remaining = (signed char)cfg[5];
		}
	}

	/* Initialize KOTH hills if _ff_submode_koth */
	if (opts && opts->firefight_submode == _ff_submode_koth)
	{
		g_ff_koth_hill_total = firefight_spawner_collect_markers_by_type(
			9, g_ff_koth_hills, g_ff_koth_radii, 16);
		if (g_ff_koth_hill_total == 0)
		{
			struct scenario *scen = global_scenario_try_and_get();
			if (scen)
			{
				short i;
				for (i = 0; i < scen->players.count && g_ff_koth_hill_total < 4; i += 2)
				{
					struct player_starting_location *loc = TAG_BLOCK_GET_ELEMENT(
						&scen->players, i, struct player_starting_location);
					if (loc)
					{
						g_ff_koth_hills[g_ff_koth_hill_total] = loc->position;
						g_ff_koth_radii[g_ff_koth_hill_total] = 6.5f;
						g_ff_koth_hill_total++;
					}
				}
			}
		}
		if (g_ff_koth_hill_total > 0)
		{
			ff_state.koth_active = TRUE;
			ff_state.koth_hill_index = 0;
			ff_state.koth_hill_count = g_ff_koth_hill_total;
			ff_state.koth_hill_pos = g_ff_koth_hills[0];
			ff_state.koth_hill_radius = (g_ff_koth_radii[0] >= 1.5f) ? g_ff_koth_radii[0] : 6.5f;
			ff_state.koth_progress_ticks = 0;
			ff_state.koth_captures = 0;
			ff_state.koth_target_ticks = (opts->firefight_koth_hill_time == _ff_koth_120s) ? (120 * TICKS_PER_SECOND) :
				((opts->firefight_koth_hill_time == _ff_koth_90s) ? (90 * TICKS_PER_SECOND) : (60 * TICKS_PER_SECOND));
		}
	}

	/* Initialize Requisition Credits, Escalation Ladder, Versus Lives, Director Budget */
	{
		long start_cr = 500;
		if (opts)
		{
			switch (opts->firefight_req_start_credits)
			{
			case _ff_req_start_0:    start_cr = 0; break;
			case _ff_req_start_1000: start_cr = 1000; break;
			case _ff_req_start_2000: start_cr = 2000; break;
			default:                 start_cr = 500; break;
			}
		}
		for (p = 0; p < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; p++)
		{
			ff_state.req_credits[p] = 0;
			ff_state.esc_tier[p] = 0;
			ff_state.esc_tier_kills[p] = 0;
		}
		if (player_data && opts && opts->firefight_submode == _ff_submode_requisition)
		{
			struct data_iterator p_iter;
			struct player_datum *pl;
			data_iterator_new(&p_iter, player_data);
			while ((pl = (struct player_datum *)data_iterator_next(&p_iter)) != NULL)
			{
				short p_slot = (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(p_iter.datum_index);
				if (!pl->quit_out_of_game && p_slot >= 0 && p_slot < HALO_PORT_MAXIMUM_NETWORK_PLAYERS)
					ff_state.req_credits[p_slot] = start_cr;
			}
		}
		if (opts && opts->firefight_submode == _ff_submode_escalation)
		{
			unsigned long seed = (unsigned long)(game_time_get() + 0xA3C5UL);
			for (p = 0; p < 14; p++)
				ff_state.esc_ladder_weap_tags[p] = firefight_spawner_find_esc_weapon_tag(p, opts->firefight_escalation_ladder, seed);
		}
		ff_state.versus_raider_lives_remaining = -1;
		if (opts && opts->firefight_submode == _ff_submode_versus)
		{
			switch (opts->firefight_versus_raider_lives)
			{
			case _ff_vs_lives_3:  ff_state.versus_raider_lives_remaining = 3; break;
			case _ff_vs_lives_5:  ff_state.versus_raider_lives_remaining = 5; break;
			case _ff_vs_lives_10: ff_state.versus_raider_lives_remaining = 10; break;
			default:              ff_state.versus_raider_lives_remaining = -1; break;
			}
		}
		ff_state.director_max_budget = 1000;
		ff_state.director_budget = 500;
	}
}

static void firefight_phase2_on_wave_start(short set_num, short round_num, short wave_num)
{
	struct game_variant_options const *opts = game_variant_options_get();
	byte twist_mode = opts ? opts->firefight_wave_twists : _ff_twists_standard;
	boolean is_boss = firefight_wave_will_have_heavy_or_boss(set_num, round_num, wave_num);

	firefight_trigger_wave_twist_restore();

	if (twist_mode != _ff_twists_off)
	{
		unsigned long roll = (unsigned long)(game_time_get() * 1103515245UL + (unsigned long)wave_num * 97UL + (unsigned long)round_num * 31UL);
		short pct = (short)((roll >> 8) % 100UL);
		short threshold = (twist_mode == _ff_twists_every_wave) ? 100 :
			((twist_mode == _ff_twists_frequent) ? 65 : 35);
		if (pct < threshold)
		{
			byte tid = (byte)(((roll >> 16) % (NUMBER_OF_FF_WAVE_TWISTS - 1)) + 1);
			ff_state.active_wave_twist = tid;
			if (tid == _ff_twist_low_grav && ff_state.baseline_gravity > 0.0f)
				global_gravity = ff_state.baseline_gravity * 0.45f;
			else if (tid == _ff_twist_ordnance_rain)
			{
				firefight_spawn_ordnance_drop(FALSE);
				firefight_spawn_ordnance_drop(TRUE);
			}
			firefight_recalculate_skulls_and_multiplier();
			firefight_announce_banner(_ff_banner_wave_twist, tid, 4 * TICKS_PER_SECOND);
		}
	}

	firefight_evaluate_map_triggers(_ff_trig_cond_wave_start, wave_num);
	if (is_boss)
		firefight_evaluate_map_triggers(_ff_trig_cond_boss_wave, wave_num);
	firefight_play_audio_cue(is_boss ? _ff_cue_boss_incoming : _ff_cue_wave_start);
}

static void firefight_phase2_on_wave_clear(void)
{
	struct game_variant_options const *opts = game_variant_options_get();
	short p;
	long rate_pct = 100;

	firefight_trigger_wave_twist_restore();
	if (opts && opts->firefight_submode == _ff_submode_requisition)
	{
		switch (opts->firefight_req_earn_rate)
		{
		case _ff_req_rate_50:  rate_pct = 50; break;
		case _ff_req_rate_150: rate_pct = 150; break;
		case _ff_req_rate_200: rate_pct = 200; break;
		default:               rate_pct = 100; break;
		}
		if (player_data)
		{
			struct data_iterator iter;
			struct player_datum *pl;
			data_iterator_new(&iter, player_data);
			while ((pl = (struct player_datum *)data_iterator_next(&iter)) != NULL)
			{
				p = (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(iter.datum_index);
				if (!pl->quit_out_of_game && p >= 0 && p < HALO_PORT_MAXIMUM_NETWORK_PLAYERS)
					ff_state.req_credits[p] += (150L * rate_pct) / 100L;
			}
		}
	}
}

static void firefight_phase2_on_bonus_round_start(void)
{
	struct game_variant_options const *opts = game_variant_options_get();
	byte cfg_style = opts ? opts->firefight_bonus_round_style : _ff_bonus_style_rotating;

	firefight_trigger_wave_twist_restore();
	if (cfg_style == _ff_bonus_style_rotating)
	{
		ff_state.active_bonus_style = (byte)((ff_state.bonus_style_rotation_idx % 6) + 1);
		ff_state.bonus_style_rotation_idx++;
	}
	else
	{
		ff_state.active_bonus_style = (byte)PIN(cfg_style, 1, NUMBER_OF_FIREFIGHT_BONUS_STYLES - 1);
	}
	firefight_play_audio_cue(_ff_cue_bonus_round);
}

static void firefight_phase2_update(void)
{
	struct game_variant_options const *opts = game_variant_options_get();

	/* 1. Kill-Streak Combo decay timer (6s window) */
	if (ff_state.combo_timer_ticks > 0)
	{
		ff_state.combo_timer_ticks--;
		if (ff_state.combo_timer_ticks == 0)
		{
			ff_state.combo_tier = 0;
			ff_state.combo_kill_count = 0;
			ff_state.combo_multiplier = 1.0f;
		}
	}

	/* 2. HVT Boss vitality tracking & fallback death check */
	if (ff_state.hvt_active && ff_state.hvt_unit_index != NONE)
	{
		struct unit_datum *hu = (struct unit_datum *)object_try_and_get_and_verify_type(
			ff_state.hvt_unit_index, _object_mask_unit);
		if (!hu || TEST_FLAG(hu->object.damage_flags, _object_dead_bit) || hu->object.body_vitality <= 0.0f)
		{
			real_point3d dpos;
			if (hu)
				object_get_origin(ff_state.hvt_unit_index, &dpos);
			else if (ff_state.wave_spawn_zone_count > 0)
				dpos = ff_state.wave_spawn_zones[0];
			else
				csmemset(&dpos, 0, sizeof(dpos));

			ff_state.hvt_active = FALSE;
			ff_state.hvt_unit_index = NONE;
			ff_state.hvt_world_pos_valid = FALSE;
			ff_state.hvt_total_slain++;
			g_ff_bonus_score_accum += 1500L;
			firefight_spawner_drop_hvt_loot(&dpos);
			firefight_announce_banner(_ff_banner_hvt_slain, ff_state.hvt_title_id, 4 * TICKS_PER_SECOND);
			firefight_evaluate_map_triggers(_ff_trig_cond_hvt_slain, 1);
			firefight_play_audio_cue(_ff_cue_hvt_slain);
		}
		else
		{
			ff_state.hvt_hp_frac = PIN(hu->object.body_vitality, 0.0f, 1.0f);
			ff_state.hvt_shd_frac = PIN(hu->object.shield_vitality, 0.0f, 1.0f);
			object_get_origin(ff_state.hvt_unit_index, &ff_state.hvt_world_pos);
			ff_state.hvt_world_pos_valid = TRUE;
		}
	}
	else
	{
		ff_state.hvt_world_pos_valid = FALSE;
	}

	/* 3. KOTH Hill capture / contest / rotation */
	if (ff_state.koth_active && ff_state.koth_hill_count > 0)
	{
		boolean player_in = FALSE;
		boolean enemy_in = FALSE;
		short i;

		if (player_data)
		{
			struct data_iterator iter;
			struct player_datum *pl;
			data_iterator_new(&iter, player_data);
			while ((pl = (struct player_datum *)data_iterator_next(&iter)) != NULL)
			{
				if (pl->unit_index != NONE && (!opts || opts->firefight_submode != _ff_submode_versus || pl->team_index == 0))
				{
					struct unit_datum *pu = unit_try_and_get(pl->unit_index);
					if (pu && !TEST_FLAG(pu->object.damage_flags, _object_dead_bit))
					{
						real_point3d ppos;
						object_get_origin(pl->unit_index, &ppos);
						if (distance3d(&ppos, &ff_state.koth_hill_pos) <= ff_state.koth_hill_radius)
						{
							player_in = TRUE;
							break;
						}
					}
				}
			}
		}

		for (i = 0; i < FIREFIGHT_MAX_TRACKED_ENEMIES; i++)
		{
			long e_idx = ff_state.tracked_enemy_units[i];
			struct unit_datum *eu;
			real_point3d epos;
			if (e_idx == NONE)
				continue;
			eu = unit_try_and_get(e_idx);
			if (!eu || TEST_FLAG(eu->object.damage_flags, _object_dead_bit))
				continue;
			object_get_origin(e_idx, &epos);
			if (distance3d(&epos, &ff_state.koth_hill_pos) <= ff_state.koth_hill_radius)
			{
				enemy_in = TRUE;
				break;
			}
		}

		ff_state.koth_contested = (player_in && enemy_in);
		if (player_in && !enemy_in)
		{
			ff_state.koth_progress_ticks++;
			if ((ff_state.koth_progress_ticks % TICKS_PER_SECOND) == 0)
				g_ff_bonus_score_accum += 50L;
			if (ff_state.koth_progress_ticks >= ff_state.koth_target_ticks)
			{
				ff_state.koth_captures++;
				ff_state.koth_progress_ticks = 0;
				firefight_add_shared_lives(1);
				firefight_spawn_ordnance_drop(TRUE);
				ff_state.koth_hill_index = (short)((ff_state.koth_hill_index + 1) % ff_state.koth_hill_count);
				ff_state.koth_hill_pos = g_ff_koth_hills[ff_state.koth_hill_index];
				ff_state.koth_hill_radius = (g_ff_koth_radii[ff_state.koth_hill_index] >= 1.5f) ?
					g_ff_koth_radii[ff_state.koth_hill_index] : 6.5f;
				firefight_announce_banner(_ff_banner_koth_captured, ff_state.koth_captures, 4 * TICKS_PER_SECOND);
				firefight_evaluate_map_triggers(_ff_trig_cond_hill_captured, ff_state.koth_captures);
				firefight_play_audio_cue(_ff_cue_koth_captured);
			}
		}
	}

	/* 4. 20s Anti-Stuck Straggler Rescue & Zone Triggers every 1s */
	if ((ff_state.session_elapsed_ticks % TICKS_PER_SECOND) == 0)
	{
		if (ff_state.phase_state == _ff_phase_wave_active && (!opts || opts->firefight_straggler_rescue))
			firefight_spawner_rescue_stuck_stragglers();

		if (player_data)
		{
			float xyz[96], rads[32];
			unsigned char chans[32];
			int nz = forge_ff_get_zone_markers(14, xyz, rads, chans, 32);
			if (nz > 0)
			{
				struct data_iterator iter;
				struct player_datum *pl;
				data_iterator_new(&iter, player_data);
				while ((pl = (struct player_datum *)data_iterator_next(&iter)) != NULL)
				{
					real_point3d ppos;
					int zi;
					if (pl->unit_index == NONE)
						continue;
					object_get_origin(pl->unit_index, &ppos);
					for (zi = 0; zi < nz; zi++)
					{
						real_point3d zp;
						zp.x = xyz[zi * 3]; zp.y = xyz[zi * 3 + 1]; zp.z = xyz[zi * 3 + 2];
						if (distance3d(&ppos, &zp) <= (rads[zi] >= 1.5f ? rads[zi] : 6.0f))
							firefight_evaluate_map_triggers(_ff_trig_cond_player_enter_zone, (short)chans[zi]);
					}
				}
			}
		}
	}

	/* 5. AI Director Threat Budget regen & 20s Skull Trap expiration */
	if (ff_state.director_skull_trap_ticks > 0)
	{
		ff_state.director_skull_trap_ticks--;
		if (ff_state.director_skull_trap_ticks == 0)
			firefight_recalculate_skulls_and_multiplier();
	}
	if (opts && opts->firefight_submode == _ff_submode_director && (ff_state.session_elapsed_ticks % 15) == 0)
	{
		short gain = 12;
		switch (opts->firefight_director_budget_rate)
		{
		case _ff_dir_rate_75:  gain = 9; break;
		case _ff_dir_rate_150: gain = 18; break;
		case _ff_dir_rate_200: gain = 24; break;
		default:               gain = 12; break;
		}
		ff_state.director_budget = (short)MIN((int)ff_state.director_max_budget, (int)ff_state.director_budget + gain);
	}

	ff_state.team_score = firefight_team_total_score();
	firefight_check_bonus_life_threshold();
}

static void firefight_phase2_on_enemy_killed(long dead_unit_index, long killer_player_index, byte tier, boolean headshot)
{
	struct game_variant_options const *opts = game_variant_options_get();
	short abs_idx = (killer_player_index != NONE) ?
		(short)DATUM_INDEX_TO_ABSOLUTE_INDEX(killer_player_index) : NONE;

	/* 1. Kill-Streak Combo (x1.0 .. x4.0) */
	if (!opts || opts->firefight_combo_scoring)
	{
		ff_state.combo_kill_count++;
		ff_state.combo_timer_ticks = 6 * TICKS_PER_SECOND;
		ff_state.combo_tier = (short)MIN(5, ff_state.combo_kill_count / 3);
		ff_state.combo_multiplier = 1.0f + (real)ff_state.combo_tier * 0.5f;
		if (ff_state.combo_tier >= 5)
			ff_state.combo_multiplier = 4.0f;
	}
	else
	{
		ff_state.combo_tier = 0;
		ff_state.combo_multiplier = 1.0f;
	}

	if (abs_idx >= 0 && abs_idx < HALO_PORT_MAXIMUM_NETWORK_PLAYERS)
	{
		long base_pts = (tier == _ff_tier_boss_heavy) ? 250L : ((tier == _ff_tier_commander) ? 100L : 50L);
		long add_pts = (long)((real)base_pts * MAX(1.0f, ff_state.combo_multiplier) + (headshot ? 25.0f : 0.0f));
		ff_state.player_stats[abs_idx].score += add_pts;
		g_ff_bonus_score_accum += (add_pts - base_pts);

		/* Requisition Credit award */
		if (opts && opts->firefight_submode == _ff_submode_requisition)
		{
			long base_cr = (tier == _ff_tier_boss_heavy) ? 200L : ((tier == _ff_tier_commander) ? 100L : ((tier == _ff_tier_infantry) ? 50L : 25L));
			long rate_pct = 100;
			if (opts->firefight_req_earn_rate == _ff_req_rate_50) rate_pct = 50;
			else if (opts->firefight_req_earn_rate == _ff_req_rate_150) rate_pct = 150;
			else if (opts->firefight_req_earn_rate == _ff_req_rate_200) rate_pct = 200;
			if (dead_unit_index == ff_state.hvt_unit_index)
				base_cr += 500L;
			ff_state.req_credits[abs_idx] += (base_cr * rate_pct) / 100L;
		}

		/* Escalation tier progression */
		if (opts && opts->firefight_submode == _ff_submode_escalation)
		{
			short req_k = firefight_escalation_required_kills();
			ff_state.esc_tier_kills[abs_idx]++;
			if (ff_state.esc_tier_kills[abs_idx] >= req_k)
			{
				struct player_datum *kpl = player_try_and_get(killer_player_index);
				ff_state.esc_tier_kills[abs_idx] = 0;
				ff_state.esc_tier[abs_idx]++;
				if (ff_state.esc_tier[abs_idx] >= 14)
				{
					g_ff_bonus_score_accum += 2500L;
					ff_state.player_stats[abs_idx].score += 2500L;
					firefight_add_shared_lives(1);
					if (global_variant.game_engine_variant.firefight.set_limit == 1)
					{
						ff_state.match_won = TRUE;
						ff_state.phase_state = _ff_phase_victory;
						ff_state.phase_timer_ticks = 5 * TICKS_PER_SECOND;
						firefight_announce_banner(_ff_banner_victory, 0, 5 * TICKS_PER_SECOND);
						firefight_play_audio_cue(_ff_cue_victory);
						campaign_score_level_won();
						if (global_scenario_index != NONE)
							firefight_stats_record_match_end(tag_get_name(global_scenario_index));
						return;
					}
					ff_state.esc_tier[abs_idx] = 0;
				}
				firefight_announce_banner(_ff_banner_escalation_tier, ff_state.esc_tier[abs_idx], 3 * TICKS_PER_SECOND);
				firefight_play_audio_cue(_ff_cue_tier_up);
				if (kpl && kpl->unit_index != NONE)
					firefight_equip_escalation_weapon(killer_player_index, kpl->unit_index);
			}
		}
	}

	/* 2. Direct HVT death check */
	if (ff_state.hvt_active && dead_unit_index == ff_state.hvt_unit_index)
	{
		real_point3d dpos;
		object_get_origin(dead_unit_index, &dpos);
		ff_state.hvt_active = FALSE;
		ff_state.hvt_unit_index = NONE;
		ff_state.hvt_world_pos_valid = FALSE;
		ff_state.hvt_total_slain++;
		g_ff_bonus_score_accum += 1500L;
		firefight_spawner_drop_hvt_loot(&dpos);
		firefight_announce_banner(_ff_banner_hvt_slain, ff_state.hvt_title_id, 4 * TICKS_PER_SECOND);
		firefight_evaluate_map_triggers(_ff_trig_cond_hvt_slain, 1);
		firefight_play_audio_cue(_ff_cue_hvt_slain);
	}
}

static boolean firefight_phase2_allow_player_team_preservation(short team_index)
{
	struct game_variant_options const *opts = game_variant_options_get();
	return (opts && (opts->firefight_submode == _ff_submode_versus || opts->firefight_submode == _ff_submode_director) && team_index == 1);
}

static void firefight_equip_escalation_weapon(long player_index, long unit_index)
{
	struct game_variant_options const *opts = game_variant_options_get();
	short slot = (player_index != NONE) ? (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index) : 0;
	short tier = (slot >= 0 && slot < HALO_PORT_MAXIMUM_NETWORK_PLAYERS) ?
		(short)PIN(ff_state.esc_tier[slot], 0, 13) : 0;
	long weap_tag = ff_state.esc_ladder_weap_tags[tier];
	byte ladder = opts ? opts->firefight_escalation_ladder : _ff_esc_ladder_classic;

	if (unit_index == NONE)
		return;
	if (weap_tag != NONE && !tag_index_is_group(weap_tag, WEAPON_DEFINITION_TAG))
		weap_tag = NONE;
	if (weap_tag == NONE)
	{
		weap_tag = firefight_spawner_find_esc_weapon_tag(tier, ladder, 0xA3C5UL);
		ff_state.esc_ladder_weap_tags[tier] = weap_tag;
	}
	if (weap_tag == NONE)
		return;

	unit_delete_all_weapons(unit_index);
	firefight_give_player_weapon_tag(unit_index, weap_tag);
	{
		long pistol_tag = tag_loaded(WEAPON_DEFINITION_TAG, "weapons\\pistol\\pistol");
		if (tier == 13 && pistol_tag != NONE && pistol_tag != weap_tag)
			firefight_give_player_weapon_tag(unit_index, pistol_tag);
	}
}

short firefight_escalation_required_kills(void)
{
	struct game_variant_options const *opts = game_variant_options_get();
	if (!opts)
		return 5;
	switch (opts->firefight_escalation_kills)
	{
	case _ff_esc_kills_8:  return 8;
	case _ff_esc_kills_10: return 10;
	case _ff_esc_kills_15: return 15;
	default:               return 5;
	}
}

void firefight_escalation_get_weapon_name(short tier_idx, char *out_name, size_t name_sz)
{
	short tier = (short)PIN(tier_idx, 0, 13);
	long tag_idx = ff_state.esc_ladder_weap_tags[tier];
	if (!out_name || name_sz == 0)
		return;
	if (tag_idx != NONE && tag_index_is_group(tag_idx, WEAPON_DEFINITION_TAG))
	{
		char const *raw = tag_get_name(tag_idx);
		if (raw && raw[0])
		{
			char const *leaf = strrchr(raw, '\\');
			snprintf(out_name, name_sz, "%.28s", leaf ? (leaf + 1) : raw);
			return;
		}
	}
	snprintf(out_name, name_sz, "TIER %d WEAPON", (int)tier + 1);
}

short firefight_req_tab_item_count(short tab)
{
	switch (tab)
	{
	case 0: /* 6 stock + up to 4 [C] custom weapons */
	{
		short extra = 0;
		for (extra = 0; extra < 4; extra++)
		{
			if (firefight_spawner_get_custom_weapon_tag(extra, NULL, 0) == NONE)
				break;
		}
		return (short)(6 + extra);
	}
	case 1: return 4; /* Gear */
	case 2: return 6; /* Vehicles */
	case 3: return 4; /* Strikes */
	default: return 0;
	}
}

boolean firefight_req_get_item_info(short tab, short item_idx, char *out_name, size_t name_sz, long *out_cost)
{
	static char const *const weap_names[6] = {
		"Magnum Pistol", "Assault Rifle", "Shotgun", "Sniper Rifle", "Rocket Launcher", "Fuel Rod / Cannon"
	};
	static long const weap_costs[6] = { 100, 150, 250, 400, 600, 750 };
	static char const *const gear_names[4] = {
		"Full Ammo & Grenades", "Health + Overshield", "Active Camouflage", "Emergency Shield Charge"
	};
	static long const gear_costs[4] = { 100, 300, 350, 200 };
	static char const *const veh_names[6] = {
		"Chain Warthog", "Rocket Warthog", "Covenant Ghost", "Scorpion Tank", "Banshee", "Wraith"
	};
	static long const veh_costs[6] = { 450, 650, 400, 1200, 900, 1100 };
	static char const *const strike_names[4] = {
		"ODST Pelican Drop", "Orbital MAC Strike", "+1 Team Bonus Life", "Heavy Ordnance Crate"
	};
	static long const strike_costs[4] = { 800, 1000, 1500, 500 };

	if (out_name && name_sz > 0)
		out_name[0] = '\0';
	if (out_cost)
		*out_cost = 0;

	switch (tab)
	{
	case 0:
		if (item_idx >= 0 && item_idx < 6)
		{
			if (out_name) snprintf(out_name, name_sz, "%s", weap_names[item_idx]);
			if (out_cost) *out_cost = weap_costs[item_idx];
			return TRUE;
		}
		else if (item_idx >= 6 && item_idx < 10)
		{
			char cname[40];
			if (firefight_spawner_get_custom_weapon_tag((short)(item_idx - 6), cname, sizeof(cname)) != NONE)
			{
				if (out_name) snprintf(out_name, name_sz, "%s", cname);
				if (out_cost) *out_cost = 500;
				return TRUE;
			}
		}
		return FALSE;
	case 1:
		if (item_idx < 0 || item_idx >= 4) return FALSE;
		if (out_name) snprintf(out_name, name_sz, "%s", gear_names[item_idx]);
		if (out_cost) *out_cost = gear_costs[item_idx];
		return TRUE;
	case 2:
		if (item_idx < 0 || item_idx >= 6) return FALSE;
		if (out_name) snprintf(out_name, name_sz, "%s", veh_names[item_idx]);
		if (out_cost) *out_cost = veh_costs[item_idx];
		return TRUE;
	case 3:
		if (item_idx < 0 || item_idx >= 4) return FALSE;
		if (out_name) snprintf(out_name, name_sz, "%s", strike_names[item_idx]);
		if (out_cost) *out_cost = strike_costs[item_idx];
		return TRUE;
	default:
		return FALSE;
	}
}

boolean firefight_handle_req_purchase(long player_index, short tab, short item_idx)
{
	struct game_variant_options const *opts = game_variant_options_get();
	short slot;
	long cost = 0;
	char name_buf[48];
	long custom_tag = NONE;

	if (!firefight_active() || (opts && opts->firefight_submode != _ff_submode_requisition))
		return FALSE;
	if (player_index == NONE)
		return FALSE;
	slot = (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index);
	if (slot < 0 || slot >= HALO_PORT_MAXIMUM_NETWORK_PLAYERS)
		return FALSE;

	if (!firefight_req_get_item_info(tab, item_idx, name_buf, sizeof(name_buf), &cost))
		return FALSE;
	if (ff_state.req_credits[slot] < cost)
		return FALSE;

	if (tab == 3 && item_idx == 2) /* +1 Team Life */
	{
		ff_state.req_credits[slot] -= cost;
		firefight_add_shared_lives(1);
		firefight_announce_banner(_ff_banner_req_purchased, (short)(tab * 16 + item_idx), 3 * TICKS_PER_SECOND);
		firefight_play_audio_cue(_ff_cue_req_buy);
		return TRUE;
	}

	if (tab == 0 && item_idx >= 6)
		custom_tag = firefight_spawner_get_custom_weapon_tag((short)(item_idx - 6), NULL, 0);

	if (!firefight_spawner_deliver_req_item(player_index, tab, item_idx, custom_tag))
		return FALSE;

	ff_state.req_credits[slot] -= cost;
	firefight_announce_banner(_ff_banner_req_purchased, (short)(tab * 16 + item_idx), 3 * TICKS_PER_SECOND);
	firefight_play_audio_cue(_ff_cue_req_buy);
	return TRUE;
}

boolean firefight_handle_director_command(short action_idx, real x, real y, real z)
{
	static short const dir_costs[8] = { 40, 60, 100, 160, 140, 220, 260, 120 };
	static short const trap_skulls[4] = {
		_firefight_skull_catch_bit,
		_firefight_skull_mythic_bit,
		_firefight_skull_black_eye_bit,
		_firefight_skull_boom_bit
	};
	struct game_variant_options const *opts = game_variant_options_get();
	short cost;
	real_point3d pt;

	if (!firefight_active() || !opts || opts->firefight_submode != _ff_submode_director)
		return FALSE;
	if (action_idx < 0 || action_idx >= 8)
		return FALSE;
	cost = dir_costs[action_idx];
	if (ff_state.director_budget < cost)
		return FALSE;

	if (action_idx == 7)
	{
		static byte trap_rot = 0;
		short trap_slot = (short)(trap_rot % 4);
		short skull_id = trap_skulls[trap_slot];
		trap_rot++;
		ff_state.director_budget -= cost;
		ff_state.director_skull_trap_id = trap_slot;
		ff_state.director_skull_trap_ticks = 20 * TICKS_PER_SECOND;
		firefight_recalculate_skulls_and_multiplier();
		firefight_announce_banner(_ff_banner_skull_activated, skull_id, 4 * TICKS_PER_SECOND);
		firefight_play_audio_cue(_ff_cue_boss_incoming);
		return TRUE;
	}

	if (!(x == x && y == y && z == z) ||
		fabsf(x) > 4096.0f || fabsf(y) > 4096.0f || fabsf(z) > 4096.0f)
	{
		return FALSE;
	}
	pt.x = x;
	pt.y = y;
	pt.z = z;

	/* Enforce >= 12.0 wu clearance from all living Blue/Spartan defenders */
	if (player_data)
	{
		struct data_iterator iter;
		struct player_datum *pl;
		data_iterator_new(&iter, player_data);
		while ((pl = (struct player_datum *)data_iterator_next(&iter)) != NULL)
		{
			if (!pl->quit_out_of_game && pl->team_index == 0 && pl->unit_index != NONE)
			{
				struct unit_datum *u = (struct unit_datum *)object_try_and_get_and_verify_type(
					pl->unit_index, _object_mask_unit);
				if (u && !TEST_FLAG(u->object.damage_flags, _object_dead_bit))
				{
					real_point3d ppos;
					object_get_origin(pl->unit_index, &ppos);
					if (distance3d(&ppos, &pt) < 12.0f)
						return FALSE;
				}
			}
		}
	}

	/* Enforce exclusion outside 'ffsp' type 15 Director Exclusion Zones */
	{
		float xyz[96], rads[32];
		unsigned char chans[32];
		int n_ex = forge_ff_get_zone_markers(15, xyz, rads, chans, 32);
		int ei;
		for (ei = 0; ei < n_ex; ei++)
		{
			real_point3d ep;
			real r = (rads[ei] >= 1.5f) ? rads[ei] : 6.0f;
			ep.x = xyz[ei * 3]; ep.y = xyz[ei * 3 + 1]; ep.z = xyz[ei * 3 + 2];
			if (distance3d(&pt, &ep) <= r)
				return FALSE;
		}
	}

	if (!firefight_spawner_spawn_director_unit_or_vehicle(action_idx, &pt))
		return FALSE;

	ff_state.director_budget -= cost;
	firefight_announce_banner(_ff_banner_director_drop, action_idx, 3 * TICKS_PER_SECOND);
	firefight_play_audio_cue(_ff_cue_boss_incoming);
	return TRUE;
}
