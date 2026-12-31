/*
HALO_FIREFIGHT.H

port: Halo: Reach Firefight public API header, expanded variant/settings
structures, enums, state machine globals, and minimal hook declarations for
the self-contained C modules in port/linux/game/:
- firefight.c
- firefight_spawner.c
- firefight_generators.c
- firefight_hud.c
- firefight_stats.c
- firefight_network.c
*/

#ifndef __HALO_FIREFIGHT_H
#define __HALO_FIREFIGHT_H
#pragma once

#include "cseries/cseries.h"
#include "math/real_math.h"
#include "halo_port_limits.h"

/* ---------- constants & enums */

/* Halo: Reach Firefight 13 core progression skulls (mapped onto the 40-skull engine) */
enum firefight_skull_bit
{
	_firefight_skull_iron_bit = 0,
	_firefight_skull_black_eye_bit,
	_firefight_skull_tough_luck_bit,
	_firefight_skull_catch_bit,
	_firefight_skull_cloud_bit,
	_firefight_skull_famine_bit,
	_firefight_skull_tilt_bit,
	_firefight_skull_mythic_bit,
	_firefight_skull_thunderstorm_bit,
	_firefight_skull_blind_bit,
	_firefight_skull_boom_bit,
	_firefight_skull_cowbell_bit,
	_firefight_skull_grunt_birthday_party_bit,
	NUMBER_OF_FIREFIGHT_SKULLS
};

enum
{
	_firefight_difficulty_easy = 0,
	_firefight_difficulty_normal,
	_firefight_difficulty_heroic,
	_firefight_difficulty_legendary,
	NUMBER_OF_FIREFIGHT_DIFFICULTIES
};

/* Feature 1 & 6: Expanded Enemy Faction Toggles */
enum
{
	_firefight_faction_covenant = 0,       /* Covenant Only (Default) */
	_firefight_faction_mixed,              /* All Combined */
	_firefight_faction_flood,              /* Flood Only */
	_firefight_faction_grunts,             /* Grunts Only */
	_firefight_faction_elites_heavies,     /* Elites & Heavies */
	_firefight_faction_sentinels,          /* Sentinels Only */
	_firefight_faction_covenant_flood,     /* Covenant + Flood */
	_firefight_faction_covenant_sentinels, /* Covenant + Sentinels */
	_firefight_faction_flood_sentinels,    /* Flood + Sentinels */
	_firefight_faction_unsc_humans,        /* UNSC Humans */
	NUMBER_OF_FIREFIGHT_FACTIONS
};

/* Feature 1: Enemy Inter-Faction Diplomacy */
enum
{
	_firefight_diplomacy_allied_against_players = 0, /* Default: Covenant/Flood/Sentinels ally vs players */
	_firefight_diplomacy_classic_infighting,         /* Classic 3-Way Infighting */
	NUMBER_OF_FIREFIGHT_DIPLOMACY_MODES
};

/* Feature 1: Progressive Per-Set Enemy Health & Shield Escalation */
enum
{
	_firefight_escalation_off = 0,     /* +0% per Set */
	_firefight_escalation_low,         /* +15% per Set */
	_firefight_escalation_medium,      /* +25% per Set (Default) */
	_firefight_escalation_high,        /* +40% per Set */
	_firefight_escalation_extreme,     /* +60% per Set */
	NUMBER_OF_FIREFIGHT_ESCALATION_MODES
};

/* Feature 2: Granular Per-Unit Enemy Type Toggle Bits (12 unit classes) */
enum firefight_unit_toggle_bit
{
	_ff_unit_covenant_grunts_bit = 0,
	_ff_unit_covenant_jackals_bit,
	_ff_unit_covenant_elites_bit,
	_ff_unit_covenant_specops_stealth_bit,
	_ff_unit_covenant_zealots_bit,
	_ff_unit_covenant_hunters_bit,
	_ff_unit_flood_infection_bit,
	_ff_unit_flood_combat_bit,
	_ff_unit_flood_carrier_bit,
	_ff_unit_sentinels_bit,
	_ff_unit_human_marines_bit,
	_ff_unit_human_odst_heavies_bit,
	NUMBER_OF_FIREFIGHT_UNIT_TOGGLES,
	FIREFIGHT_UNIT_MASK_ALL = ((1 << NUMBER_OF_FIREFIGHT_UNIT_TOGGLES) - 1)
};

/* Feature 3: Dropship Insertion Mode */
enum
{
	_firefight_dropship_auto = 0,      /* Auto (Outdoor Maps) */
	_firefight_dropship_frequent,      /* Frequent */
	_firefight_dropship_boss_only,     /* Boss Waves Only */
	_firefight_dropship_off,           /* Off */
	NUMBER_OF_FIREFIGHT_DROPSHIP_MODES
};

/* Feature 3: Next Wave Start Condition */
enum
{
	_firefight_next_wave_reach_default = 0, /* <= 2 Enemies Remaining (Reach Default) */
	_firefight_next_wave_clear_all,         /* All Enemies Killed (100% Wave Clear) */
	_firefight_next_wave_timer_30s,         /* 30s Timer Or Wave Clear */
	_firefight_next_wave_timer_45s,         /* 45s Timer Or Wave Clear */
	_firefight_next_wave_timer_60s,         /* 60s Timer Or Wave Clear */
	_firefight_next_wave_timer_90s,         /* 90s Timer Or Wave Clear */
	_firefight_next_wave_timer_120s,        /* 120s Timer Or Wave Clear */
	NUMBER_OF_FIREFIGHT_NEXT_WAVE_MODES
};

/* Feature 6: Player Faction / MCC Arcade Loadout Preset Mode */
enum
{
	_firefight_player_faction_spartan = 0, /* UNSC Spartan / Standard Loadout (Default) */
	_firefight_player_faction_elite,       /* Legacy alias */
	NUMBER_OF_FIREFIGHT_PLAYER_FACTION_MODES
};

enum
{
	_firefight_loadout_standard = 0,       /* Assault Rifle + Magnum */
	_firefight_loadout_marksman,           /* Magnum + Shotgun */
	_firefight_loadout_sniperfight,        /* Sniper Rifle + Magnum */
	_firefight_loadout_rocketfight,        /* Rocket Launcher + Magnum */
	_firefight_loadout_plasmafight,        /* Plasma Rifle + Plasma Pistol */
	_firefight_loadout_fiesta,             /* Random 2 Weapons Every Spawn */
	NUMBER_OF_FIREFIGHT_LOADOUT_PRESETS
};

/* Unified Round Vehicle Selector (0..6 across R1, R2, R3/5) */
enum
{
	_ff_round_veh_none = 0,
	_ff_round_veh_warthog,
	_ff_round_veh_rocket_warthog,
	_ff_round_veh_ghost,
	_ff_round_veh_scorpion,
	_ff_round_veh_banshee,
	_ff_round_veh_wraith,
	NUMBER_OF_FIREFIGHT_ROUND_VEHICLES
};

/* Legacy Feature 7 enums (kept for compile compatibility) */
enum
{
	_firefight_early_vehicle_none = 0,
	_firefight_early_vehicle_warthog = 1,
	_firefight_early_vehicle_ghost = 3,
	_firefight_early_vehicle_rocket_warthog = 2,
	NUMBER_OF_FIREFIGHT_EARLY_VEHICLES = NUMBER_OF_FIREFIGHT_ROUND_VEHICLES
};

enum
{
	_firefight_late_vehicle_none = 0,
	_firefight_late_vehicle_scorpion = 4,
	_firefight_late_vehicle_wraith = 6,
	_firefight_late_vehicle_banshee = 5,
	_firefight_late_vehicle_warthog = 1,
	NUMBER_OF_FIREFIGHT_LATE_VEHICLES = NUMBER_OF_FIREFIGHT_ROUND_VEHICLES
};

/* Feature 7: Pre-Round Preparation Countdown */
enum
{
	_firefight_prep_5s = 0,            /* 5s (Fast) */
	_firefight_prep_15s,               /* 15s */
	_firefight_prep_30s,               /* 30s (Default with Vehicles) */
	_firefight_prep_45s,               /* 45s */
	_firefight_prep_60s,               /* 60s */
	NUMBER_OF_FIREFIGHT_PREP_MODES
};

/* Feature 8: Skull Progression Mode */
enum
{
	_firefight_skull_prog_standard = 0,     /* Standard Reach Progression */
	_firefight_skull_prog_random_round,     /* Random Skull Each Round */
	_firefight_skull_prog_custom_pool,      /* Custom Rotation Pool */
	_firefight_skull_prog_off,              /* Off */
	NUMBER_OF_FIREFIGHT_SKULL_PROG_MODES
};

/* Feature 8: Player Trait & Sandbox Modifiers */
enum
{
	_firefight_shields_normal = 0,     /* 1x */
	_firefight_shields_none,           /* 0x */
	_firefight_shields_overshield,     /* 2x */
	_firefight_shields_super,          /* 4x */
	_firefight_shields_half,           /* 0.5x */
	_firefight_shields_150,            /* 1.5x */
	NUMBER_OF_FIREFIGHT_SHIELD_MODES
};

enum
{
	_firefight_vitality_100 = 0,
	_firefight_vitality_50,
	_firefight_vitality_150,
	_firefight_vitality_200,
	_firefight_vitality_300,
	NUMBER_OF_FIREFIGHT_VITALITY_MODES
};

enum
{
	_firefight_submode_classic = 0,
	_ff_submode_classic = 0,
	_ff_submode_koth,
	_ff_submode_requisition,
	_ff_submode_escalation,
	_ff_submode_versus,
	_ff_submode_director,
	NUMBER_OF_FIREFIGHT_SUBMODES
};

enum
{
	_ff_twists_off = 0,
	_ff_twists_standard,
	_ff_twists_frequent,
	_ff_twists_every_wave,
	NUMBER_OF_FIREFIGHT_WAVE_TWIST_MODES
};

enum
{
	_ff_bonus_style_rotating = 0,
	_ff_bonus_style_gruntpocalypse,
	_ff_bonus_style_sniper_pinata,
	_ff_bonus_style_flood_frenzy,
	_ff_bonus_style_banshee_swarm,
	_ff_bonus_style_zealot_duel,
	_ff_bonus_style_vehicle_stampede,
	NUMBER_OF_FIREFIGHT_BONUS_STYLES
};

enum
{
	_ff_hvt_off = 0,
	_ff_hvt_on,
	_ff_hvt_every_wave,
	NUMBER_OF_FIREFIGHT_HVT_MODES
};

enum
{
	_ff_koth_60s = 0,
	_ff_koth_90s,
	_ff_koth_120s,
	NUMBER_OF_FIREFIGHT_KOTH_TIMES
};

enum
{
	_ff_req_start_0 = 0,
	_ff_req_start_500,
	_ff_req_start_1000,
	_ff_req_start_2000,
	NUMBER_OF_FIREFIGHT_REQ_STARTS
};

enum
{
	_ff_req_rate_100 = 0,
	_ff_req_rate_50,
	_ff_req_rate_150,
	_ff_req_rate_200,
	NUMBER_OF_FIREFIGHT_REQ_RATES
};

enum
{
	_ff_esc_kills_5 = 0,
	_ff_esc_kills_8,
	_ff_esc_kills_10,
	_ff_esc_kills_15,
	NUMBER_OF_FIREFIGHT_ESC_KILLS
};

enum
{
	_ff_esc_ladder_classic = 0,
	_ff_esc_ladder_reverse,
	_ff_esc_ladder_random,
	_ff_esc_ladder_custom_c,
	NUMBER_OF_FIREFIGHT_ESC_LADDERS
};

enum
{
	_ff_vs_lives_unlimited = 0,
	_ff_vs_lives_3,
	_ff_vs_lives_5,
	_ff_vs_lives_10,
	NUMBER_OF_FIREFIGHT_VS_LIVES
};

enum
{
	_ff_dir_rate_100 = 0,
	_ff_dir_rate_75,
	_ff_dir_rate_150,
	_ff_dir_rate_200,
	NUMBER_OF_FIREFIGHT_DIR_RATES
};

enum
{
	_firefight_speed_100 = 0,
	_firefight_speed_75,
	_firefight_speed_125,
	_firefight_speed_150,
	NUMBER_OF_FIREFIGHT_SPEED_MODES
};

enum
{
	_firefight_gravity_100 = 0,
	_firefight_gravity_50,
	_firefight_gravity_75,
	_firefight_gravity_150,
	NUMBER_OF_FIREFIGHT_GRAVITY_MODES
};

enum
{
	_firefight_ammo_normal = 0,
	_firefight_ammo_infinite_reserve,
	_firefight_ammo_bottomless_clip,
	NUMBER_OF_FIREFIGHT_AMMO_MODES
};

enum
{
	_firefight_wave_size_100 = 0,      /* Normal (100%) */
	_firefight_wave_size_50,           /* Small (50%) */
	_firefight_wave_size_150,          /* Large (150%) */
	_firefight_wave_size_200,          /* Horde (200%) */
	NUMBER_OF_FIREFIGHT_WAVE_SIZE_MODES
};

enum
{
	_firefight_boss_wave_5_only = 0,   /* Wave 5 Only (Default) */
	_firefight_boss_every_3rd,         /* Every 3rd Wave */
	_firefight_boss_rush,              /* Boss Rush (All Waves) */
	NUMBER_OF_FIREFIGHT_BOSS_MODES
};

enum
{
	_firefight_ai_weapons_default = 0, /* Default Faction Weapons */
	_firefight_ai_weapons_promoted,    /* Promoted Tier Weapons */
	_firefight_ai_weapons_fiesta,      /* Fiesta Randomizer (All Weapons) */
	NUMBER_OF_FIREFIGHT_AI_WEAPON_MODES
};

enum
{
	_firefight_friendly_ai_off = 0,    /* Off */
	_firefight_friendly_ai_round_duo,  /* 2 Allied Units per Set */
	_firefight_friendly_ai_set_squad,  /* 4 Allied Squad per Set */
	_firefight_friendly_ai_odst_specops, /* ODST / SpecOps Heavies */
	_firefight_friendly_ai_per_round,  /* Per Round Duo */
	NUMBER_OF_FIREFIGHT_FRIENDLY_AI_MODES
};

enum
{
	_firefight_generator_fail_all = 0,
	_firefight_generator_fail_any,
	NUMBER_OF_FIREFIGHT_GENERATOR_FAIL_MODES
};

enum
{
	_firefight_ordnance_off = 0,
	_firefight_ordnance_per_set,
	_firefight_ordnance_per_round,
	_firefight_ordnance_frequent,
	NUMBER_OF_FIREFIGHT_ORDNANCE_MODES
};

enum
{
	_firefight_spawner_auto = 0,
	_firefight_spawner_mp_squads,
	NUMBER_OF_FIREFIGHT_SPAWNER_MODES
};

enum
{
	FIREFIGHT_ROUNDS_PER_SET = 5,
	FIREFIGHT_WAVES_PER_ROUND = 3,
	FIREFIGHT_MAX_GENERATORS = 3,
	FIREFIGHT_MAX_TRACKED_ENEMIES = 32,
	FIREFIGHT_MAX_SET_VEHICLES = 8,
	FIREFIGHT_MAX_SPAWN_ZONES_PER_WAVE = 3,
	FIREFIGHT_BONUS_ROUND_TICKS = 60 * 30, /* 60 seconds at 30 Hz */
	FIREFIGHT_STRAGGLER_THRESHOLD = 3,
	FIREFIGHT_REINFORCEMENT_THRESHOLD = 2,
	FIREFIGHT_DEFAULT_SCORE_LIFE_BONUS = 10000,
	NUMBER_OF_BUILT_IN_FIREFIGHT_PROFILES = 15
};

enum firefight_phase_state
{
	_ff_phase_pre_set = 0,
	_ff_phase_pre_round,
	_ff_phase_wave_spawning,
	_ff_phase_wave_active,
	_ff_phase_wave_clear,
	_ff_phase_bonus_round,
	_ff_phase_set_complete,
	_ff_phase_victory,
	_ff_phase_defeat,
	NUMBER_OF_FIREFIGHT_PHASES
};

enum firefight_banner_type
{
	_ff_banner_none = 0,
	_ff_banner_set_start,
	_ff_banner_round_start,
	_ff_banner_wave_start,
	_ff_banner_boss_wave,
	_ff_banner_reinforcements,
	_ff_banner_bonus_round,
	_ff_banner_set_complete,
	_ff_banner_skull_activated,
	_ff_banner_last_man_standing,
	_ff_banner_generator_under_attack,
	_ff_banner_generator_locked_down,
	_ff_banner_generator_destroyed,
	_ff_banner_ordnance_drop,
	_ff_banner_heavy_ordnance_drop,
	_ff_banner_dropship_inbound,
	_ff_banner_vehicle_deployed,
	_ff_banner_bonus_life,
	_ff_banner_victory,
	_ff_banner_defeat,
	_ff_banner_hvt_incoming,
	_ff_banner_hvt_slain,
	_ff_banner_wave_twist,
	_ff_banner_koth_moved,
	_ff_banner_koth_captured,
	_ff_banner_trigger_event,
	_ff_banner_req_purchased,
	_ff_banner_escalation_tier,
	_ff_banner_director_drop,
	NUMBER_OF_FIREFIGHT_BANNERS
};

enum firefight_wave_twist_id
{
	_ff_twist_none = 0,
	_ff_twist_low_grav = 1,
	_ff_twist_blackout = 2,
	_ff_twist_heavy_armor = 3,
	_ff_twist_speed_frenzy = 4,
	_ff_twist_explosive_barrage = 5,
	_ff_twist_ordnance_rain = 6,
	_ff_twist_champion_squad = 7,
	_ff_twist_double_score = 8,
	NUMBER_OF_FF_WAVE_TWISTS = 9
};

enum firefight_hvt_title_id
{
	_ff_hvt_title_warlord = 0,
	_ff_hvt_title_alpha_hunter,
	_ff_hvt_title_carrier_prime,
	_ff_hvt_title_monitor,
	_ff_hvt_title_commander_keyes,
	_ff_hvt_title_zealot_master,
	_ff_hvt_title_specops_cmd,
	_ff_hvt_title_juggernaut,
	_ff_hvt_title_enforcer,
	_ff_hvt_title_heretic,
	NUMBER_OF_FF_HVT_TITLES
};

enum firefight_trigger_event_type
{
	_ff_trig_cond_none = 0,
	_ff_trig_cond_wave_start = 1,
	_ff_trig_cond_round_start = 2,
	_ff_trig_cond_boss_wave = 3,
	_ff_trig_cond_hvt_slain = 4,
	_ff_trig_cond_hill_captured = 5,
	_ff_trig_cond_player_enter_zone = 6,
	_ff_trig_cond_generator_lost = 7,
	NUMBER_OF_FF_TRIGGER_CONDS
};

enum firefight_trigger_action_type
{
	_ff_trig_act_none = 0,
	_ff_trig_act_spawn_ordnance = 1,
	_ff_trig_act_spawn_squad = 2,
	_ff_trig_act_spawn_boss = 3,
	_ff_trig_act_activate_twist = 4,
	_ff_trig_act_bonus_life = 5,
	_ff_trig_act_grant_req = 6,
	_ff_trig_act_banner_alert = 7,
	NUMBER_OF_FF_TRIGGER_ACTS
};

enum firefight_audio_cue_id
{
	_ff_cue_wave_start = 0,
	_ff_cue_boss_incoming,
	_ff_cue_hvt_slain,
	_ff_cue_bonus_round,
	_ff_cue_last_man,
	_ff_cue_koth_captured,
	_ff_cue_generator_alert,
	_ff_cue_victory,
	_ff_cue_defeat,
	_ff_cue_req_buy,
	_ff_cue_tier_up
};

enum firefight_enemy_tier
{
	_ff_tier_fodder = 0,     /* Grunts, Flood Infection, Crewmen */
	_ff_tier_infantry,       /* Jackals, Flood Combat, Sentinels, Marines */
	_ff_tier_commander,      /* Elites, Flood Carriers, ODSTs */
	_ff_tier_boss_heavy,     /* Hunters, Elite Zealots, Stealth Elites, Rocket ODSTs */
	NUMBER_OF_FIREFIGHT_ENEMY_TIERS
};

enum firefight_unit_subtype
{
	_ff_sub_grunt = 0,
	_ff_sub_jackal,
	_ff_sub_elite_minor,
	_ff_sub_elite_major,
	_ff_sub_elite_stealth,
	_ff_sub_elite_zealot,
	_ff_sub_hunter,
	_ff_sub_other,
	NUMBER_OF_FF_UNIT_SUBTYPES
};

/* ---------- structures */

/* Halo: Reach Firefight core variant rules (24 bytes = 0x18 bytes,
fitting inside union game_engine_variant so verify_game_variant_size == 0x68) */
struct game_engine_firefight_variant
{
	short set_limit;              /* 0 = Unlimited, 1..10 sets */
	short starting_lives;         /* 0, 3, 5, 7, 10, 15, 20, -1 = Unlimited */
	short bonus_lives_per_round;  /* 0..5 (default 1) */
	short bonus_lives_per_set;    /* 0..10 (default 3) */
	short max_lives_cap;          /* 0 = Unlimited, 5..50 (default 10) */
	short generator_count;        /* 0 = Off, 1..3 = Alpha/Beta/Gamma Generators */
	unsigned long custom_skulls;  /* bitmask of enum firefight_skull_bit locked ON */
	byte difficulty;              /* enum _firefight_difficulty_* */
	byte wave_faction;            /* enum _firefight_faction_* */
	byte generator_fail_mode;     /* enum _firefight_generator_fail_* */
	byte ordnance_drops;          /* enum _firefight_ordnance_* */
	byte bonus_round_enabled;     /* boolean: 60s Grunt Birthday bonus round after Round 3 */
	byte progression_skulls;      /* boolean / mode: auto-enable Round/Set skulls */
	byte spawner_mode;            /* enum _firefight_spawner_* */
	byte vehicle_drops_enabled;   /* boolean: vehicle drop enabled */
};

typedef struct game_engine_firefight_variant firefight_variant;
typedef char verify_firefight_variant_size[sizeof(struct game_engine_firefight_variant) == 0x18 ? 1 : -1];

struct firefight_generator_state
{
	long object_index;
	real_point3d position;
	short health;
	short max_health;
	short shield;
	short max_shield;
	short lockdown_ticks;
	short cooldown_ticks;
	short under_attack_ticks;
	boolean active;
	boolean alive;
};

struct firefight_dropship_flight
{
	long vehicle_index;
	real_point3d drop_zone;
	real_point3d start_position;
	real_point3d hover_position;
	real_point3d exit_position;
	real approach_angle;
	short phase; /* 0 = inactive, 1 = approach (0..90), 2 = hover & unload (90..150), 3 = departure (150..240) */
	short elapsed_ticks;
	short timer_ticks;
	short squad_to_spawn;
	short forced_team;
	byte wave_faction;
	boolean is_boss_wave;
	boolean is_pelican;
	boolean payload_deployed;
};

typedef struct firefight_dropship_flight firefight_dropship_state;
#define firefight_dropship_state firefight_dropship_flight

struct firefight_player_stats
{
	long score;
	short kills;
	short boss_kills;
	short assists;
	short deaths;
	short current_spree;
	short best_spree;
	short multikill_count;
	long last_kill_tick;
};

struct firefight_globals
{
	/* Progression state */
	short current_set;
	short current_round;
	short current_wave;
	short phase_state;
	long phase_timer_ticks;
	long wave_elapsed_ticks;
	long session_elapsed_ticks;    /* Feature 4: Total Session Game Time Counter */
	long next_wave_timer_ticks;    /* Feature 3: Countdown to next wave (if timer trigger active) */
	boolean in_bonus_round;
	boolean match_won;
	boolean match_lost;
	boolean elite_player_mode;     /* Feature 6: Covenant Elite / Heretic Mode */

	/* Shared lives pool */
	short shared_lives_remaining; /* -1 = Unlimited */
	short max_lives_cap;
	boolean last_man_standing_announced;
	short wipe_defeat_timer_ticks;

	/* Skulls, Escalation & Scoring */
	unsigned long active_skulls;
	unsigned long round_skulls;
	unsigned long set_skulls;
	long team_score;
	long next_bonus_life_score;
	real active_multiplier;
	real set_vitality_scale;       /* Feature 1: Per-Set Enemy Health/Shield Escalation */

	/* Enemy tracking & multi-zone wave spawner */
	short enemies_alive;
	short enemies_queued;
	short enemies_total_in_wave;
	boolean using_mp_squad_spawner;
	boolean straggler_navpoints_active;
	long tracked_enemy_units[FIREFIGHT_MAX_TRACKED_ENEMIES];
	byte tracked_enemy_tiers[FIREFIGHT_MAX_TRACKED_ENEMIES];
	real_point3d wave_spawn_zones[FIREFIGHT_MAX_SPAWN_ZONES_PER_WAVE];
	short wave_spawn_zone_count;

	/* Dropships & Set-Tracked Vehicles (Features 3 & 7) */
	struct firefight_dropship_state active_dropship;
	long deployed_set_vehicles[FIREFIGHT_MAX_SET_VEHICLES];
	short deployed_set_vehicle_count;

	/* Generator defense & Ordnance */
	short generator_count;
	short generators_alive;
	struct firefight_generator_state generators[FIREFIGHT_MAX_GENERATORS];
	real_point3d last_ordnance_position;
	short ordnance_navpoint_ticks;
	boolean last_ordnance_is_heavy;

	/* HUD banner state */
	short banner_type;
	short banner_data;
	short banner_timer_ticks;
	short banner_total_ticks;

	/* Phase 2: KOTH, HVT Bosses, Twists, Rotating Bonus, Combo, Straggler Rescue */
	boolean koth_active;
	short koth_hill_index;
	short koth_hill_count;
	real_point3d koth_hill_pos;
	real koth_hill_radius;
	short koth_progress_ticks;
	short koth_target_ticks;
	boolean koth_contested;
	short koth_captures;

	boolean hvt_active;
	long hvt_unit_index;
	short hvt_title_id;
	real hvt_hp_frac;
	real hvt_shd_frac;
	short hvt_total_slain;

	byte active_wave_twist;
	byte active_bonus_style;
	byte bonus_style_rotation_idx;
	real baseline_gravity;

	short combo_tier;
	short combo_timer_ticks;
	short combo_kill_count;
	real combo_multiplier;

	short straggler_stall_ticks;
	real_point3d straggler_last_pos[FIREFIGHT_MAX_TRACKED_ENEMIES];
	unsigned short map_triggers_fired_mask;

	/* M3 Requisition & Escalation state */
	long req_credits[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];
	boolean req_menu_open;
	short req_menu_tab;
	short req_menu_cursor;
	short esc_tier[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];
	short esc_tier_kills[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];
	long esc_ladder_weap_tags[14];

	/* M4 Versus & AI Director state */
	short versus_raider_lives_remaining;
	short director_budget;
	short director_max_budget;
	short director_cursor;
	short director_skull_trap_id;
	short director_skull_trap_ticks;
	real_point3d director_cam_pos;
	real director_cam_yaw;
	real director_cam_pitch;
	boolean director_cam_active;
	real_point3d director_aim_pos;
	boolean director_aim_valid;

	/* v3.21.0 sync & QoL state */
	real_point3d hvt_world_pos;
	boolean hvt_world_pos_valid;
	short client_straggler_count;
	real_point3d client_straggler_pos[FIREFIGHT_STRAGGLER_THRESHOLD];
	byte audio_cue_seq;
	byte audio_cue_id;
	boolean any_player_has_spawned;
	short downed_ticks[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];
	short revive_progress_ticks[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];

	/* Per-player statistics */
	struct firefight_player_stats player_stats[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];
};

/* Per-Map Personal Best High Score Record (firefight_stats.c) */
struct firefight_map_record
{
	long best_score;
	short best_set;
	short best_round;
	short best_wave;
	long best_seconds;
	short best_difficulty;
	short best_skulls;
	long best_medals;
};

/* Lifetime Career Stats, MP/Ranked Stats, Achievements & 38-Medal Cabinet (firefight_stats.c) */
enum halo_achievement_id
{
	/* Campaign levels (10) */
	_ach_camp_a10 = 0,
	_ach_camp_a30,
	_ach_camp_a50,
	_ach_camp_b30,
	_ach_camp_b40,
	_ach_camp_c10,
	_ach_camp_c20,
	_ach_camp_c40,
	_ach_camp_d20,
	_ach_camp_d40,
	/* Campaign level difficulties (3) */
	_ach_lvl_normal,
	_ach_lvl_heroic,
	_ach_lvl_legendary,
	/* Full Campaign completion & difficulties (4) */
	_ach_camp_complete,
	_ach_camp_normal,
	_ach_camp_heroic,
	_ach_camp_legendary,
	/* Firefight 1 Set + per-map 1 Set (11) */
	_ach_ff_first_set,
	_ach_ff_a10,
	_ach_ff_a30,
	_ach_ff_a50,
	_ach_ff_b30,
	_ach_ff_b40,
	_ach_ff_c10,
	_ach_ff_c20,
	_ach_ff_c40,
	_ach_ff_d20,
	_ach_ff_d40,
	/* Map Skulls & Elite Skull-Carrier (11) */
	_ach_skull_iron,
	_ach_skull_mythic,
	_ach_skull_boom,
	_ach_skull_bandanna,
	_ach_skull_fog,
	_ach_skull_famine,
	_ach_skull_black_eye,
	_ach_skull_eye_patch,
	_ach_skull_recession,
	_ach_skull_malfunction,
	_ach_skull_elite_hunter,
	_ach_skull_collector,
	HALO_ACHIEVEMENT_COUNT
};

struct firefight_career_stats
{
	long total_matches;
	long total_sets_completed;
	long total_waves_cleared;
	long total_kills;
	long total_boss_kills;
	long total_score;
	long total_seconds;
	long total_deaths;
	long total_assists;
	long best_kill_spree;
	long medal_counts[38];
	long mp_medal_counts[38];
	long mp_matches;
	long mp_kills;
	long mp_deaths;
	long mp_assists;
	long mp_score;
	long ranked_matches;
	long ranked_kills;
	long ranked_deaths;
	long ranked_assists;
	long ranked_csr;
	long ranked_points;
	long ranked_wins;
	long ranked_losses;
	long ranked_draws;
	unsigned long achievements_lo;
	unsigned long achievements_hi;
	long career_xp;
	long weapon_kills[10];
	long total_headshots;
	long campaign_kills;
	long ff_matches;
	long ff_kills;
	long ff_deaths;
	long ff_assists;
	long ff_seconds;
	long mp_seconds;
	long ranked_seconds;
	long reset_epoch;
};

enum firefight_challenge_category
{
	_ff_challenge_cat_campaign = 0,
	_ff_challenge_cat_firefight = 1,
	_ff_challenge_cat_multiplayer = 2,
	FIREFIGHT_CHALLENGE_CATEGORY_COUNT = 3
};

enum firefight_challenge_period
{
	_ff_challenge_period_daily = 0,
	_ff_challenge_period_weekly = 1,
	FIREFIGHT_CHALLENGE_PERIOD_COUNT = 2
};

struct firefight_challenge_view
{
	char title[64];
	char description[96];
	long progress;
	long target;
	long xp_reward;
	boolean completed;
};

struct firefight_mcc_rank_info
{
	short tour_number;       /* 1..11 (Tour 1 Bronze .. Tour 11 Reclaimer) */
	char const *tour_name;   /* e.g. "Tour 1 (Bronze)" */
	short rank_in_tour;      /* 1..30 (Recruit .. General) */
	char const *rank_name;   /* e.g. "Spartan", "Brigadier", "General" */
	long total_xp;
	long xp_in_rank;
	long xp_for_next_rank;
};

struct firefight_h3_ranked_info
{
	short rank_index;        /* 0..41 (Recruit .. General (Grade 4)) */
	char const *rank_name;   /* e.g. "Recruit", "Brigadier", "General (Grade 4)" */
	long points;             /* 0..100 (+2 per win, -2 per loss, 0 per draw) */
	long next_rank_points;   /* Points required for next rank (or 100 at max) */
	long wins;
	long losses;
	long draws;
};

#define FIREFIGHT_EMBLEM_FOREGROUND_COUNT 196
#define FIREFIGHT_EMBLEM_HALO3_COUNT 47
#define FIREFIGHT_EMBLEM_HALO4_START 47
#define FIREFIGHT_EMBLEM_S2_START 164
#define FIREFIGHT_EMBLEM_BACKGROUND_COUNT 16
#define FIREFIGHT_EMBLEM_COLOR_COUNT 18
#define FIREFIGHT_NAMEPLATE_COUNT 84
#define FIREFIGHT_NAMEPLATE_MAX_ID 511
#define FIREFIGHT_NAMEPLATE_EVENT_START 56
#define FIREFIGHT_NAMEPLATE_EVENT_COUNT 4
#define FIREFIGHT_NAMEPLATE_FLAG_START 60
#define FIREFIGHT_NAMEPLATE_FLAG_COUNT 24
#define FIREFIGHT_MASTERY_WEAPON_COUNT 10
#define FIREFIGHT_RECENT_MATCH_MAX 12
#define FIREFIGHT_CAMPAIGN_MISSION_COUNT 10

struct firefight_campaign_mission_rec
{
	short best_difficulty; /* -1 = unplayed, 0..3 = Easy..Legendary */
	long best_score;
	long best_seconds;
	short skulls_found;    /* 0..4 */
	boolean laso_cleared;
	boolean coop_cleared;
};

enum
{
	_ff_mp_gt_slayer = 0,
	_ff_mp_gt_ctf,
	_ff_mp_gt_oddball,
	_ff_mp_gt_koth,
	_ff_mp_gt_race,
	_ff_mp_gt_swat,
	_ff_mp_gt_infection,
	_ff_mp_gt_gun_game,
	FIREFIGHT_MP_GAMETYPE_COUNT
};

struct firefight_gametype_stats
{
	long matches;
	long wins;
	long kills;
	long deaths;
	long assists;
	long score;
	long modified_matches;
	long play_seconds;
	long obj_primary;
	long obj_secondary;
	long sprees;
};

struct firefight_recent_match
{
	char map_name[32];
	char mode_name[32];
	boolean won;
	short kills;
	short deaths;
	short assists;
	long score;
	long timestamp_utc;
	char gametype_key[16];
	char variant_name[32];
	boolean modified;
	char mod_tags[96];
};

struct firefight_emblem_info
{
	short foreground;
	short background;
	boolean secondary_layer;
	short primary_color;
	short secondary_color;
	short background_color;
	short nameplate;
};

struct firefight_postgame_xp_summary
{
	long start_xp;
	long current_xp;
	long combat_xp;
	long medal_xp;
	long match_bonus_xp;
	long total_gained_xp;
	struct firefight_mcc_rank_info before_rank;
	struct firefight_mcc_rank_info after_rank;
	boolean promoted;
};

/* ---------- Public API: firefight.c */

extern struct game_engine firefight_engine;
extern struct firefight_globals ff_state;

struct game_variant;
struct game_variant_options;
struct halo_ui_pointer;
struct observer_command;
extern struct game_variant global_variant;
boolean firefight_active(void);
boolean firefight_uses_versus_teams(void);
boolean firefight_block_late_join_spawn(long player_index);
boolean firefight_try_down_player(long player_index, long unit_index);
void firefight_notify_enemy_damaged(long unit_index, long attacker_player_index);
long firefight_player_total_score(long player_index);
long firefight_team_total_score(void);
long firefight_get_team_score(long team_index);
boolean firefight_director_camera_override(short local_player_index, real time_delta_sec, struct observer_command *command);
boolean firefight_build_variant_by_name(char const *name, struct game_variant *out_variant);
boolean firefight_get_variant_by_name(struct game_variant *out_variant, char const *name);
struct game_variant *build_game_variant_firefight(struct game_variant *variant);
struct game_variant *build_game_variant_generator_defense(struct game_variant *variant);
struct game_variant *build_game_variant_gruntpocalypse(struct game_variant *variant);
struct game_variant *build_game_variant_rocketfight(struct game_variant *variant);
struct game_variant *build_game_variant_floodfight(struct game_variant *variant);
struct game_variant *build_game_variant_mythic_firefight(struct game_variant *variant);
struct game_variant *build_game_variant_sniperfight(struct game_variant *variant);
struct game_variant *build_game_variant_fiesta_fight(struct game_variant *variant);
struct game_variant *build_game_variant_boss_rush(struct game_variant *variant);
struct game_variant *build_game_variant_low_g_chaos(struct game_variant *variant);
struct game_variant *build_game_variant_ff_koth(struct game_variant *variant);
struct game_variant *build_game_variant_ff_requisition(struct game_variant *variant);
struct game_variant *build_game_variant_ff_escalation(struct game_variant *variant);
struct game_variant *build_game_variant_ff_versus(struct game_variant *variant);
struct game_variant *build_game_variant_ff_director(struct game_variant *variant);
void firefight_variant_cleanup(struct game_variant *variant);
void firefight_variant_options_default(struct game_variant_options *options);
void firefight_apply_builtin_options_by_name(wchar_t const *display_name, struct game_variant_options *options);
struct firefight_globals const *firefight_globals_get(void);
struct firefight_globals *firefight_globals_mutable(void);
unsigned long firefight_active_skulls_get(void);
boolean firefight_skull_active(enum firefight_skull_bit skull);
boolean firefight_40_skull_active(int skull_enum_index);
real firefight_score_multiplier_get(void);
real firefight_set_vitality_scale_get(void);
boolean firefight_should_end_game(void);
boolean firefight_player_out_of_lives(long player_index);
boolean firefight_player_is_out_of_lives(long player_index);
long firefight_compute_respawn_timer(long dead_player_index);
void firefight_postspawn_player_update(long player_index);
long firefight_player_kills(long player_index);
long firefight_player_assists(long player_index);
boolean firefight_spectating_active(void);
boolean firefight_elite_mode_active(void);
long firefight_session_elapsed_seconds(void);
void firefight_format_session_time(wchar_t *out_buf, long count);
void firefight_setup_faction_allegiances(void);
boolean firefight_team_is_hostile_to_players(short team_index);
boolean firefight_is_tracked_enemy_unit(long unit_index);
real firefight_enemy_vitality_scale(short team_index, boolean is_shield);
void firefight_apply_unit_vitality_scaling(long unit_index);
long firefight_resolve_player_biped_tag(long player_index, long default_biped_tag);
void firefight_apply_player_spawn_traits(long player_index, long unit_index);
void firefight_notify_actor_or_unit_killed(
	long actor_index,
	long dead_unit_index,
	long killer_player_index,
	boolean headshot,
	boolean melee,
	boolean explosion,
	boolean splatter);
void firefight_notify_player_melee_hit(
	long player_index,
	long target_object_index);
void firefight_announce_banner(
	enum firefight_banner_type type,
	short data,
	short duration_ticks);
int firefight_map_reach_skull_to_40_skull(enum firefight_skull_bit bit);
short firefight_server_player_scale_percent_get(void);
void firefight_server_player_scale_percent_set(short percent);
void firefight_play_audio_cue(short cue_id);
void firefight_trigger_wave_twist_restore(void);
void firefight_evaluate_map_triggers(short event_type, short event_param);
char const *firefight_wave_twist_name(byte twist_id);
char const *firefight_hvt_title_name(short title_id);
char const *firefight_bonus_style_name(byte style_id);
boolean firefight_handle_req_purchase(long player_index, short tab, short item_idx);
boolean firefight_handle_director_command(short action_idx, real x, real y, real z);
short firefight_req_tab_item_count(short tab);
boolean firefight_req_get_item_info(short tab, short item_idx, char *out_name, size_t name_sz, long *out_cost);
short firefight_escalation_required_kills(void);
void firefight_escalation_get_weapon_name(short tier_idx, char *out_name, size_t name_sz);
boolean firefight_spawner_deliver_req_item(long player_index, short tab, short item_idx, long custom_weap_tag);

/* ---------- Public API: firefight_spawner.c */

void firefight_spawner_tags_loaded(char const *scenario_name);
void firefight_spawner_initialize_map(void);
void firefight_spawner_dispose_map(void);
boolean firefight_select_player_spawn_point(
	long player_index,
	real_point3d *out_position,
	real *out_facing);
boolean firefight_unit_toggle_enabled(enum firefight_unit_toggle_bit unit_bit);
boolean firefight_validate_unit_toggles(
	byte wave_faction,
	unsigned short candidate_unit_mask);
short firefight_spawn_wave(
	short set_num,
	short round_num,
	short wave_num,
	boolean is_bonus);
void firefight_update_dropships_and_vehicles(void);
void firefight_spawn_ordnance_drop(boolean heavy_anti_armor);
void firefight_spawn_scheduled_round_vehicles(short round_num, boolean pre_boss);
void firefight_despawn_round_vehicles(void);
void firefight_despawn_set_vehicles(void);
void firefight_spawn_friendly_reinforcements(short count);
boolean firefight_wave_will_have_heavy_or_boss(
	short set_num,
	short round_num,
	short wave_num);
void firefight_prune_dead_tracked_enemies(void);
void firefight_track_enemy_unit(long unit_index, byte tier);
void firefight_cleanup_natural_multiplayer_sandbox(boolean clear_weapons_and_equipment);
short firefight_queued_enemies_count(void);
boolean firefight_spawner_spawn_hvt_boss(short set_num, short round_num, short wave_num);
short firefight_spawner_collect_markers_by_type(byte ff_type, real_point3d *out_pts, real *out_radii, short max_count);
void firefight_spawner_rescue_stuck_stragglers(void);
void firefight_spawner_clear_active_wave_enemies(void);
void firefight_spawner_drop_hvt_loot(real_point3d const *pos);
void firefight_spawner_spawn_custom_trigger_squad(real_point3d const *pos, short count, boolean boss);
long firefight_spawner_get_custom_weapon_tag(short slot_idx, char *out_name, size_t name_sz);
boolean firefight_spawner_launch_pelican_odst_drop(real_point3d const *drop_pos);
boolean firefight_spawner_trigger_orbital_strike(real_point3d const *hint_pos);
boolean firefight_spawner_spawn_director_unit_or_vehicle(short action_idx, real_point3d const *pos);
long firefight_spawner_find_esc_weapon_tag(short tier_idx, byte ladder_mode, unsigned long seed);

/* ---------- Public API: firefight_generators.c */

void firefight_generators_initialize(short count, short max_health);
void firefight_generators_dispose_map(void);
void firefight_generators_update(void);
boolean firefight_is_generator_object(
	long object_index,
	short *generator_index_out);
boolean firefight_is_generator_hidden_biped(
	long object_index);
boolean firefight_apply_generator_damage(
	long object_index,
	long attacker_player_index,
	short attacker_team_index,
	real damage_amount);
void firefight_try_trigger_generator_lockdown(long player_index);

/* ---------- Public API: firefight_hud.c */

void firefight_hud_draw(void);
void firefight_hud_post_rasterize(void);
boolean firefight_hud_capturing_input(void);
boolean firefight_hud_recently_closed_esc(void);
boolean firefight_hud_req_pointer_active(void);
boolean firefight_hud_handle_pointer(struct halo_ui_pointer const *pointer);
boolean firefight_hud_format_scoreboard_title(wchar_t *title_string, long count);
void firefight_hud_draw_postgame_summary(void (*drawline_fn)(wchar_t const *string, long row_index, short justification));
void firefight_format_scoreboard_title(wchar_t *title_string, long count, boolean postgame);
void firefight_format_postgame_summary(wchar_t *line1, wchar_t *line2, long count);
void firefight_draw_mcc_rank_icon(short x0, short y0, short size, short tour_number, short rank_in_tour, real alpha);
void firefight_draw_h3_ranked_icon(short x0, short y0, short size, short ranked_index, real alpha);
void firefight_draw_player_emblem(short x0, short y0, short size, struct firefight_emblem_info const *emblem, real alpha);
void firefight_draw_mcc_nameplate(short x0, short y0, short x1, short y1, short nameplate_id, pixel32 armor_accent, real alpha);
void firefight_draw_visor_accent_strip(short x0, short y0, short x1, short y1, short visor_style, real alpha);
void firefight_hud_draw_armor_fx(void);
void firefight_hud_invalidate_cosmetics_cache(void);
void firefight_stats_on_cosmetics_updated(void);
void firefight_hud_draw_pgcr_extras(long mvp_player_index, short mvp_row);
void firefight_draw_ce_rounded_box(
	short px0,
	short py0,
	short px1,
	short py1,
	short header_px,
	real scale,
	pixel32 tint_argb,
	pixel32 fallback_fill,
	pixel32 fallback_edge);
boolean firefight_draw_ce_rounded_pill(
	short px0,
	short py0,
	short px1,
	short py1,
	short frame_idx,
	real scale,
	pixel32 tint_argb);

/* ---------- Public API: firefight_stats.c */

void firefight_stats_on_map_initialize(void);
void firefight_stats_on_map_dispose(void);
void firefight_stats_record_match_end(char const *map_name);
void firefight_stats_record_multiplayer_match_end(char const *map_name);
void firefight_stats_record_campaign_mission_end(
	char const *map_name,
	long score,
	long kills,
	long deaths,
	long seconds,
	short difficulty,
	short skulls,
	long medals);
boolean firefight_stats_get_map_record(
	char const *map_name,
	long profile_index,
	struct firefight_map_record *out_record);
boolean firefight_stats_get_career(
	long profile_index,
	struct firefight_career_stats *out_career);
boolean firefight_stats_get_custom_mp(
	long profile_index,
	struct firefight_gametype_stats *out_stats);
void firefight_stats_record_medal(long player_index, short medal_index);
void firefight_stats_get_player_id(long profile_index, char *out_id, size_t id_size);
short firefight_stats_get_map_record_count(long profile_index);
boolean firefight_stats_get_indexed_map_record(
	short index,
	long profile_index,
	char *out_map_key,
	size_t key_size,
	struct firefight_map_record *out_record);
boolean firefight_stats_export_json(
	long profile_index,
	char *out_path,
	size_t path_size);
boolean firefight_stats_open_web_profile(
	long profile_index,
	char *out_status,
	size_t status_size);
boolean firefight_stats_copy_player_id(
	long profile_index,
	char *out_status,
	size_t status_size);
void firefight_stats_unlock_achievement(short ach_id);
boolean firefight_stats_is_achievement_unlocked(long profile_index, short ach_id);
void firefight_stats_get_achievement_count(long profile_index, short *out_unlocked, short *out_total);
short firefight_stats_get_achievement_points(short ach_id);
void firefight_stats_get_achievement_score(long profile_index, short *out_score, short *out_max_score);
boolean firefight_stats_get_achievement_info(
	short ach_id,
	char const **out_key,
	wchar_t const **out_title,
	wchar_t const **out_desc);
void firefight_stats_notify_skull_claimed(int skull_enum_id, boolean from_elite_carrier);
boolean firefight_stats_startup_check(void);
boolean firefight_stats_generate_link_code(
	long profile_index,
	char *out_code,
	size_t code_size,
	char *out_status,
	size_t status_size);
boolean firefight_stats_poll_pending_link_popup(
	char *out_code,
	size_t code_size,
	char *out_device_id,
	size_t id_size);
void firefight_stats_notify_terminal_command_used(void);
void firefight_stats_reset_session_terminal_flag(void);
boolean firefight_stats_achievements_disabled(void);
void firefight_stats_add_xp(long xp_amount, char const *reason);
void firefight_stats_get_mcc_rank(long profile_index, struct firefight_mcc_rank_info *out_rank);
void firefight_stats_get_h3_ranked(long profile_index, struct firefight_h3_ranked_info *out_ranked);
void firefight_stats_get_emblem(long profile_index, struct firefight_emblem_info *out_emblem);
void firefight_stats_set_emblem(long profile_index, struct firefight_emblem_info const *emblem);
void firefight_stats_record_weapon_kill(long killing_player_index, long killer_object_index, long damage_definition_index);
short firefight_stats_classify_mastery_weapon(char const *tag_name);
long firefight_stats_get_career_level(long profile_index);
boolean firefight_stats_emblem_fg_unlocked(long profile_index, short fg_id, char *out_req, size_t req_sz, long *out_cur, long *out_target);
boolean firefight_stats_emblem_bg_unlocked(long profile_index, short bg_id, char *out_req, size_t req_sz, long *out_cur, long *out_target);
boolean firefight_stats_nameplate_unlocked(long profile_index, short np_id, char *out_req, size_t req_sz, long *out_cur, long *out_target);
boolean firefight_stats_nameplate_is_animated(short np_id);
void firefight_stats_nameplate_unlock_details(short np_id, char *out_cat, size_t cat_sz, char *out_desc, size_t desc_sz);
boolean firefight_stats_get_next_weapon_mastery(long profile_index, char *out_label, size_t lbl_sz, long *out_cur, long *out_target);
void firefight_stats_notify_campaign_kill(boolean headshot);
void firefight_stats_get_skull_milestone_progress(long profile_index, long *out_campaign_kills, long *out_total_headshots, long *out_legendary_missions, long *out_ff_sets);
long firefight_stats_get_session_medals(long player_index);
short firefight_stats_get_player_top_medals(
	long player_index,
	short *out_medal_ids,
	short *out_counts,
	short max_medals);
void firefight_stats_get_postgame_xp_summary(
	struct firefight_postgame_xp_summary *out_summary);
void firefight_stats_notify_enemy_kill(
	short category,
	boolean headshot,
	boolean melee,
	boolean grenade,
	boolean boss_or_heavy,
	long points);
short firefight_stats_get_challenges(
	long profile_index,
	short category,
	short period,
	struct firefight_challenge_view *out_list,
	short max_count);
void firefight_stats_get_challenge_summary(
	long profile_index,
	short *out_daily_done,
	short *out_daily_total,
	short *out_weekly_done,
	short *out_weekly_total);

/* Campaign Matrix, Recent Matches, Pinned Achievements & Country Flag helpers */
boolean firefight_stats_get_campaign_mission(long profile_index, short mission_index, struct firefight_campaign_mission_rec *out_rec);
short firefight_stats_get_recent_matches(long profile_index, struct firefight_recent_match *out_list, short max_count);
void firefight_stats_get_pinned_achievements(long profile_index, short out_ids[4]);
void firefight_stats_toggle_pinned_achievement(long profile_index, short ach_id);
short firefight_stats_get_country_code_idx(long profile_index);
void firefight_stats_set_country_code_idx(long profile_index, short country_idx);
void firefight_stats_get_clan_tag(long profile_index, char *out_tag, size_t tag_sz);
void firefight_stats_set_clan_tag(long profile_index, char const *tag);
char const *firefight_stats_country_code_str(short country_idx);
char const *firefight_stats_country_name_str(short country_idx);
void firefight_stats_force_save(long profile_index);
void firefight_stats_poll_cosmetics_live(void);
void firefight_stats_sync_cosmetics_now(void);
short firefight_stats_get_visor_style(void);
short firefight_stats_get_armor_fx(void);
short firefight_stats_get_weapon_skin(void);
short firefight_stats_get_armor_skin(void);
boolean firefight_stats_visors_enabled(void);
boolean firefight_stats_armor_fx_enabled(void);
boolean firefight_stats_weapon_skins_enabled(void);
boolean firefight_stats_armor_skins_enabled(void);
void firefight_hud_draw_armor_fx(void);
void firefight_cosmetics_set_fp_hands_draw(boolean drawing_hands);
void firefight_cosmetics_apply_model_skin(
	long unique_identifier,
	boolean is_first_person,
	short change_color_source,
	boolean has_reflection_cube,
	void *diffuse_change_color_rgb,
	void *self_illumination_rgb,
	void *perpendicular_argb,
	void *parallel_argb);
void firefight_stats_get_friend_code(long profile_index, char *out_code, size_t code_sz);
void firefight_stats_get_api_base_url(char *out_base, size_t base_sz);
boolean firefight_stats_build_signed_headers_ex(
	char const *method,
	char const *api_path,
	char const *body,
	char *out_headers,
	size_t out_size);
boolean firefight_stats_build_signed_headers(
	char const *api_path,
	char const *body,
	char *out_headers,
	size_t out_size);
boolean firefight_stats_get_ed25519_pubkey(long profile_index, char *out_buf, size_t out_sz);
boolean firefight_stats_reset_career(long profile_index, char const *scope);
boolean firefight_stats_copy_key_to_clipboard(long profile_index);

/* ---------- Public API: firefight_hud.c Social UI Baked Assets (v2.19.0) */

#define FIREFIGHT_SOCIAL_ICON_FRIENDS   0
#define FIREFIGHT_SOCIAL_ICON_CHAT      1
#define FIREFIGHT_SOCIAL_ICON_INVITE    2
#define FIREFIGHT_SOCIAL_ICON_ONLINE    3
#define FIREFIGHT_SOCIAL_ICON_OFFLINE   4
#define FIREFIGHT_SOCIAL_ICON_ALERT     5
#define FIREFIGHT_SOCIAL_ICON_KEY       6
#define FIREFIGHT_SOCIAL_ICON_SHIELD    7
#define FIREFIGHT_SOCIAL_ICON_CROWN     8
#define FIREFIGHT_SOCIAL_ICON_SWORDS    9
#define FIREFIGHT_SOCIAL_ICON_FLAG      10
#define FIREFIGHT_SOCIAL_ICON_SKULL     11
#define FIREFIGHT_SOCIAL_ICON_TROPHY    12
#define FIREFIGHT_SOCIAL_ICON_GEAR      13
#define FIREFIGHT_SOCIAL_ICON_RESET     14
#define FIREFIGHT_SOCIAL_ICON_CLOSE     15

void firefight_draw_social_panel(short x, short y, short w, short h, real alpha);
void firefight_draw_social_box(short x, short y, short w, short h, boolean with_header, real alpha);
void firefight_draw_social_drawer_right(short x, short y, short w, short h, real alpha);
void firefight_draw_social_side_tab(short x, short y, short w, short h, boolean active, real alpha);
void firefight_draw_social_pill(short x, short y, short w, short h, boolean active, real alpha);
void firefight_draw_social_button(short x, short y, short w, short h, boolean focused, real alpha);
void firefight_draw_social_divider(short x0, short y0, short x1, short height, real alpha);
void firefight_draw_social_header(short x, short y, short w, short h, boolean gold_accent, real alpha);
void firefight_draw_social_icon(short icon_index, short x, short y, short size, pixel32 tint_argb);
void firefight_draw_edge_gradient_dim(short screen_w, short screen_h, short blade_edge_x, boolean from_left, real progress);

/* ---------- Public API: firefight_network.c */

long firefight_write_network_state(byte *buffer, long size);
boolean firefight_read_network_state(
	byte const *buffer,
	long size,
	boolean first);
long game_engine_firefight_write_network_state(byte *buffer, long size);
boolean game_engine_firefight_read_network_state(
	byte const *buffer,
	long size,
	boolean first);
int firefight_network_intercept_chat_packet(long machine_index, char const *text, int is_from_client_to_host);
void firefight_network_send_client_command(char const *text);
void firefight_network_send_client_command_for_player(long player_index, char const *text);

#endif /* __HALO_FIREFIGHT_H */
