/*
FIREFIGHT_SPAWNER.C

port: Self-contained Firefight wave spawner, faction/unit roster manager,
2-3 zone randomized squad placement, animated Spirit/Pelican dropships,
Boss Wave vehicle drops, Safe Player Ordnance/Heavy Weapon drops,
Friendly AI Reinforcements, and Round-Scheduled Player Vehicles.
*/

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "cseries/cseries.h"
#include "cseries/errors.h"
#include "math/real_math.h"
#include "ai/ai.h"
#include "ai/ai_globals.h"
#include "ai/ai_scenario_definitions.h"
#include "ai/actors.h"
#include "ai/actor_definitions.h"
#include "ai/actor_types.h"
#include "ai/encounters.h"
#include "ai/props.h"
#include "cache/cache_files.h"
#include "effects/effect_definitions.h"
#include "effects/effects.h"
#include "game/game.h"
#include "game/game_allegiance.h"
#include "game/game_engine.h"
#include "game/players.h"
#include "items/equipment_definitions.h"
#include "items/item_definitions.h"
#include "items/weapon_definitions.h"
#include "items/weapons.h"
#include "memory/data.h"
#include "networking/network_game_globals.h"
#include "objects/damage.h"
#include "objects/objects.h"
#include "physics/collisions.h"
#include "scenario/scenario.h"
#include "scenario/scenario_definitions.h"
#include "structures/structure_bsp_definitions.h"
#include "structures/structures.h"
#include "tag_files/tag_files.h"
#include "tag_files/tag_groups.h"
#include "units/biped_definitions.h"
#include "units/bipeds.h"
#include "units/unit_definitions.h"
#include "units/units.h"
#include "units/vehicle_definitions.h"
#include "units/vehicles.h"

#include "halo_firefight.h"
#include "halo_skulls.h"
#include "recast_halo.h"

#define FF_WORLD_COLLISION_FLAGS ( \
	FLAG(_collision_test_structure_bit) | \
	FLAG(_collision_test_objects_bit) | \
	FLAG(_collision_test_objects_scenery_bit) | \
	FLAG(_collision_test_objects_machines_bit))

/* ---------- constants */

enum
{
	MAX_ROSTER_VARIANTS = 64,
	MAX_SPAWN_POINTS = 128,
	MAX_FRIENDLY_UNITS = 8,
	MAX_ORDNANCE_TAG_POOL = 24,
	FIREFIGHT_SAFE_ACTIVE_ACTOR_CAP = 28,
	DROPSHIP_PHASE_NONE = 0,
	DROPSHIP_PHASE_DESCENDING = 1,
	DROPSHIP_PHASE_HOVER_DEPLOY = 2,
	DROPSHIP_PHASE_ASCENDING = 3,

	/* Custom Forge Firefight Spawn Marker ('ffsp' -> scenario_netgame_flag.type == 15) */
	FF_NETGAME_FLAG_FIREFIGHT_SPAWN = 15,
	FF_SPAWN_TYPE_AI_INFANTRY       = 0,
	FF_SPAWN_TYPE_AI_AND_VEHICLES   = 1,
	FF_SPAWN_TYPE_ENEMY_VEHICLE     = 2,
	FF_SPAWN_TYPE_ENEMY_GHOST       = 3,
	FF_SPAWN_TYPE_ENEMY_HEAVY_VEH   = 4,
	FF_SPAWN_TYPE_DROPSHIP_ZONE     = 5,
	FF_SPAWN_TYPE_PLAYER_VEHICLE    = 6,
	FF_SPAWN_TYPE_PLAYER_SPAWN      = 7,
	FF_SPAWN_TYPE_ORDNANCE_DROP     = 8,
	FF_SPAWN_TYPE_KOTH_HILL         = 9,
	FF_SPAWN_TYPE_HVT_BOSS          = 10,
	FF_SPAWN_TYPE_GENERATOR_PAD     = 11,
	FF_SPAWN_TYPE_REQ_TERMINAL      = 12,
	FF_SPAWN_TYPE_ALLY_REINFORCE    = 13,
	FF_SPAWN_TYPE_TRIGGER_ZONE      = 14,
	FF_SPAWN_TYPE_DIRECTOR_EXCL     = 15,

	FF_ROUND_ALL       = 0,
	FF_ROUND_1         = 1,
	FF_ROUND_2         = 2,
	FF_ROUND_3         = 3,
	FF_ROUND_4         = 4,
	FF_ROUND_5         = 5,
	FF_ROUND_1_TO_3    = 6,
	FF_ROUND_4_TO_5    = 7,
	FF_ROUND_BONUS     = 8,

	FF_WAVE_ALL        = 0,
	FF_WAVE_1          = 1,
	FF_WAVE_2          = 2,
	FF_WAVE_3_BOSS     = 3
};

#define FF_UNPACK_SPAWN_TYPE(u)   ((int)((u) & 0x0F))
#define FF_UNPACK_ROUND_FILTER(u) ((int)(((u) >> 4) & 0x0F))
#define FF_UNPACK_WAVE_FILTER(u)  ((int)(((u) >> 8) & 0x07))

/* ---------- structures */

struct firefight_roster_entry
{
	long variant_tag_index;
	short faction;
	short unit_toggle_bit;
	byte tier;
	byte subtype;
	boolean is_human_ally_or_enemy;
};

/* ---------- globals */

extern struct game_variant global_variant;
boolean actor_set_active(long actor_index, boolean active);
unsigned int forge_get_base_map_tag_count(void);
int forge_ff_get_marker_ext(float x, float y, float z, float *out_radius, unsigned char *out_cond, unsigned char *out_act, unsigned char *out_chan);
int forge_ff_get_zone_markers(unsigned char ff_type, float *out_xyz3, float *out_radius, unsigned char *out_channel, int max_count);

enum
{
	MAX_SALVAGE_VEHICLES = 32,
	FF_SALVAGE_DESPAWN_TICKS = 45 * 30
};

struct firefight_salvage_entry
{
	long vehicle_index;
	short empty_ticks;
};

static struct firefight_salvage_entry g_salvage_vehicles[MAX_SALVAGE_VEHICLES];

static struct firefight_roster_entry g_roster[MAX_ROSTER_VARIANTS];
static short g_roster_count = 0;

static real_point3d g_spawn_points[MAX_SPAWN_POINTS];
static real g_spawn_facings[MAX_SPAWN_POINTS];
static short g_spawn_point_count = 0;

static long g_friendly_units[MAX_FRIENDLY_UNITS];
static short g_friendly_unit_count = 0;

static long ff_power_weapon_tags[MAX_ORDNANCE_TAG_POOL];
static short ff_power_weapon_tag_count = 0;
static long ff_standard_weapon_tags[MAX_ORDNANCE_TAG_POOL];
static short ff_standard_weapon_tag_count = 0;
static long ff_ammo_tags[MAX_ORDNANCE_TAG_POOL];
static short ff_ammo_tag_count = 0;
static long ff_grenade_tags[MAX_ORDNANCE_TAG_POOL];
static short ff_grenade_tag_count = 0;

static short g_queued_reinforcement_enemies = 0;
static byte g_queued_reinforcement_subtypes[256];
static byte g_queued_reinforcement_faction = _firefight_faction_covenant;
static byte g_dropship_squad_subtypes[32];
static short g_dropship_squad_subtype_count = 0;
static real g_active_wave_facings[FIREFIGHT_MAX_SPAWN_ZONES_PER_WAVE];
static struct firefight_dropship_flight g_friendly_dropship;
static short g_straggler_slot_stall[FIREFIGHT_MAX_TRACKED_ENEMIES];

static unsigned long g_spawner_rng = 0x9E3779B9UL;
static long g_last_aggro_refresh_tick = 0;

static void project_point_to_ground(real_point3d *pt, real hover_offset);

/* ---------- helpers */

static unsigned long spawner_rand(void)
{
	g_spawner_rng = g_spawner_rng * 1664525UL + 1013904223UL;
	return (g_spawner_rng >> 8) & 0xFFFFFFUL;
}

static real spawner_rand_range(real low, real high)
{
	real t = (real)(spawner_rand() & 0xFFFF) / 65535.0f;
	return low + (high - low) * t;
}

static void lowercase_copy(char const *src, char *dst, size_t dst_size)
{
	size_t i = 0;

	if (!src || !dst_size)
	{
		if (dst_size > 0)
			dst[0] = '\0';
		return;
	}
	for (; src[i] != '\0' && i + 1 < dst_size; i++)
	{
		char c = src[i];
		dst[i] = (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
	}
	dst[i] = '\0';
}

/* ---------- Unit Toggle Validation Guard (Section 4.2 & 4.9) */

boolean firefight_unit_toggle_enabled(
	enum firefight_unit_toggle_bit unit_bit)
{
	struct game_variant_options const *opts = game_variant_options_get();
	unsigned short mask = (opts && opts->firefight_unit_toggles != 0) ?
		opts->firefight_unit_toggles : FIREFIGHT_UNIT_MASK_ALL;

	if (unit_bit < 0 || unit_bit >= NUMBER_OF_FIREFIGHT_UNIT_TOGGLES)
		return TRUE;
	return (mask & (1U << unit_bit)) != 0;
}

static unsigned short faction_relevant_unit_mask(
	byte wave_faction)
{
	unsigned short cov = (1U << _ff_unit_covenant_grunts_bit) |
		(1U << _ff_unit_covenant_jackals_bit) |
		(1U << _ff_unit_covenant_elites_bit) |
		(1U << _ff_unit_covenant_specops_stealth_bit) |
		(1U << _ff_unit_covenant_zealots_bit) |
		(1U << _ff_unit_covenant_hunters_bit);
	unsigned short fld = (1U << _ff_unit_flood_infection_bit) |
		(1U << _ff_unit_flood_combat_bit) |
		(1U << _ff_unit_flood_carrier_bit);
	unsigned short snt = (1U << _ff_unit_sentinels_bit);
	unsigned short hum = (1U << _ff_unit_human_marines_bit) |
		(1U << _ff_unit_human_odst_heavies_bit);

	switch (wave_faction)
	{
	case _firefight_faction_covenant:           return cov;
	case _firefight_faction_flood:              return fld;
	case _firefight_faction_grunts:             return (1U << _ff_unit_covenant_grunts_bit);
	case _firefight_faction_elites_heavies:     return cov & ~((1U << _ff_unit_covenant_grunts_bit) | (1U << _ff_unit_covenant_jackals_bit));
	case _firefight_faction_sentinels:          return snt;
	case _firefight_faction_covenant_flood:     return cov | fld;
	case _firefight_faction_covenant_sentinels: return cov | snt;
	case _firefight_faction_flood_sentinels:    return fld | snt;
	case _firefight_faction_unsc_humans:        return hum;
	case _firefight_faction_mixed:
	default:                                    return cov | fld | snt | hum;
	}
}

boolean firefight_validate_unit_toggles(
	byte wave_faction,
	unsigned short candidate_unit_mask)
{
	unsigned short relevant = faction_relevant_unit_mask(wave_faction);

	return (candidate_unit_mask & relevant) != 0;
}

/* ---------- Roster Scanning & Spawn Point Discovery */

static void classify_actor_variant(long variant_index)
{
	char const *raw_name;
	char name[256];
	struct actor_variant_definition *variant_def;
	struct firefight_roster_entry *entry;

	if (g_roster_count >= MAX_ROSTER_VARIANTS || variant_index == NONE)
		return;

	variant_def = actor_variant_definition_get(variant_index);
	if (!variant_def || variant_def->unit_reference.index == NONE || variant_def->actor_reference.index == NONE)
		return;

	raw_name = tag_get_name(variant_index);
	if (!raw_name)
		return;
	lowercase_copy(raw_name, name, sizeof(name));

	if (strstr(name, "cinematic") || strstr(name, "cortana") || strstr(name, "keyes") ||
		strstr(name, "monitor") || strstr(name, "engineer"))
	{
		return;
	}

	entry = &g_roster[g_roster_count];
	csmemset(entry, 0, sizeof(*entry));
	entry->variant_tag_index = variant_index;
	entry->faction = NONE;
	entry->unit_toggle_bit = NONE;
	entry->tier = _ff_tier_infantry;
	entry->subtype = _ff_sub_other;

	if (strstr(name, "characters\\grunt\\"))
	{
		entry->faction = _firefight_faction_covenant;
		entry->unit_toggle_bit = _ff_unit_covenant_grunts_bit;
		entry->tier = strstr(name, "heavy") ? _ff_tier_commander : _ff_tier_fodder;
		entry->subtype = _ff_sub_grunt;
	}
	else if (strstr(name, "characters\\jackal\\"))
	{
		entry->faction = _firefight_faction_covenant;
		entry->unit_toggle_bit = _ff_unit_covenant_jackals_bit;
		entry->tier = _ff_tier_infantry;
		entry->subtype = _ff_sub_jackal;
	}
	else if (strstr(name, "characters\\elite\\"))
	{
		entry->faction = _firefight_faction_covenant;
		if (strstr(name, "commander") || strstr(name, "sword") || strstr(name, "zealot"))
		{
			entry->unit_toggle_bit = _ff_unit_covenant_zealots_bit;
			entry->tier = _ff_tier_boss_heavy;
			entry->subtype = _ff_sub_elite_zealot;
		}
		else if (strstr(name, "specops") || strstr(name, "stealth"))
		{
			entry->unit_toggle_bit = _ff_unit_covenant_specops_stealth_bit;
			entry->tier = _ff_tier_commander;
			entry->subtype = _ff_sub_elite_stealth;
		}
		else if (strstr(name, "major"))
		{
			entry->unit_toggle_bit = _ff_unit_covenant_elites_bit;
			entry->tier = _ff_tier_commander;
			entry->subtype = _ff_sub_elite_major;
		}
		else
		{
			entry->unit_toggle_bit = _ff_unit_covenant_elites_bit;
			entry->tier = _ff_tier_commander;
			entry->subtype = _ff_sub_elite_minor;
		}
	}
	else if (strstr(name, "characters\\hunter\\"))
	{
		entry->faction = _firefight_faction_covenant;
		entry->unit_toggle_bit = _ff_unit_covenant_hunters_bit;
		entry->tier = _ff_tier_boss_heavy;
		entry->subtype = _ff_sub_hunter;
	}
	else if (strstr(name, "flood_infection") || strstr(name, "flood infection"))
	{
		entry->faction = _firefight_faction_flood;
		entry->unit_toggle_bit = _ff_unit_flood_infection_bit;
		entry->tier = _ff_tier_fodder;
	}
	else if (strstr(name, "floodcombat"))
	{
		entry->faction = _firefight_faction_flood;
		entry->unit_toggle_bit = _ff_unit_flood_combat_bit;
		entry->tier = _ff_tier_infantry;
	}
	else if (strstr(name, "floodcarrier"))
	{
		entry->faction = _firefight_faction_flood;
		entry->unit_toggle_bit = _ff_unit_flood_carrier_bit;
		entry->tier = _ff_tier_commander;
	}
	else if (strstr(name, "characters\\sentinel\\"))
	{
		entry->faction = _firefight_faction_sentinels;
		entry->unit_toggle_bit = _ff_unit_sentinels_bit;
		entry->tier = strstr(name, "major") ? _ff_tier_commander : _ff_tier_infantry;
	}
	else if (strstr(name, "characters\\marine") || strstr(name, "characters\\crewman\\"))
	{
		entry->faction = _firefight_faction_unsc_humans;
		entry->is_human_ally_or_enemy = TRUE;
		if (strstr(name, "armored") || strstr(name, "rocket") || strstr(name, "sniper"))
		{
			entry->unit_toggle_bit = _ff_unit_human_odst_heavies_bit;
			entry->tier = strstr(name, "rocket") ? _ff_tier_boss_heavy : _ff_tier_commander;
		}
		else
		{
			entry->unit_toggle_bit = _ff_unit_human_marines_bit;
			entry->tier = strstr(name, "crewman") ? _ff_tier_fodder : _ff_tier_infantry;
		}
	}

	if (entry->faction != NONE && entry->unit_toggle_bit != NONE)
	{
		g_roster_count++;
	}
}

static void classify_custom_actor_variant_fallback(long variant_index)
{
	struct game_variant_options const *opts = game_variant_options_get();
	unsigned int base_cnt = forge_get_base_map_tag_count();
	unsigned int abs_idx = (unsigned int)DATUM_INDEX_TO_ABSOLUTE_INDEX(variant_index);
	struct actor_variant_definition *v_def;
	struct unit_definition *u_def;
	char const *raw_name;
	char name[256];
	real total_vit;
	short prev_count = g_roster_count;
	struct firefight_roster_entry *entry;
	short s_team = _game_team_covenant;
	short faction = _firefight_faction_covenant;
	short toggle = _ff_unit_covenant_elites_bit;
	byte tier = _ff_tier_infantry;
	byte subtype = _ff_sub_elite_minor;

	classify_actor_variant(variant_index);
	if (g_roster_count > prev_count || g_roster_count >= MAX_ROSTER_VARIANTS)
		return;
	if (opts && !opts->firefight_custom_tags_pool)
		return;
	if (base_cnt > 0 && base_cnt != 0x7FFFFFFFU && abs_idx < base_cnt)
	{
		raw_name = tag_get_name(variant_index);
		if (!raw_name || !strstr(raw_name, "custom"))
			return;
	}

	v_def = actor_variant_definition_get(variant_index);
	if (!v_def || v_def->unit_reference.index == NONE || v_def->actor_reference.index == NONE)
		return;
	raw_name = tag_get_name(variant_index);
	if (!raw_name)
		return;
	lowercase_copy(raw_name, name, sizeof(name));
	if (strstr(name, "cinematic") || strstr(name, "cortana") || strstr(name, "keyes") ||
		strstr(name, "monitor") || strstr(name, "engineer"))
	{
		return;
	}

	u_def = unit_definition_get(v_def->unit_reference.index);
	if (u_def)
		s_team = u_def->unit.default_team;
	total_vit = v_def->unit.maximum_body_vitality + v_def->unit.maximum_shield_vitality;
	if (total_vit <= 0.0f)
		total_vit = 100.0f;

	if (total_vit < 120.0f)
		tier = _ff_tier_fodder;
	else if (total_vit < 250.0f)
		tier = _ff_tier_infantry;
	else if (total_vit < 450.0f)
		tier = _ff_tier_commander;
	else
		tier = _ff_tier_boss_heavy;

	if (s_team == _game_team_flood)
	{
		faction = _firefight_faction_flood;
		toggle = (tier == _ff_tier_fodder) ? _ff_unit_flood_infection_bit :
			(tier >= _ff_tier_commander) ? _ff_unit_flood_carrier_bit : _ff_unit_flood_combat_bit;
		subtype = (tier == _ff_tier_fodder) ? _ff_sub_grunt :
			(tier >= _ff_tier_boss_heavy) ? _ff_sub_hunter : _ff_sub_jackal;
	}
	else if (s_team == _game_team_sentinel)
	{
		faction = _firefight_faction_sentinels;
		toggle = _ff_unit_sentinels_bit;
		subtype = (tier >= _ff_tier_boss_heavy) ? _ff_sub_hunter : _ff_sub_elite_major;
	}
	else if (s_team == _game_team_human || s_team == _game_team_player)
	{
		faction = _firefight_faction_unsc_humans;
		toggle = (tier >= _ff_tier_commander) ? _ff_unit_human_odst_heavies_bit : _ff_unit_human_marines_bit;
		subtype = (tier == _ff_tier_fodder) ? _ff_sub_grunt :
			(tier >= _ff_tier_commander) ? _ff_sub_elite_major : _ff_sub_jackal;
	}
	else
	{
		faction = _firefight_faction_covenant;
		if (tier == _ff_tier_fodder)
		{
			toggle = _ff_unit_covenant_grunts_bit;
			subtype = _ff_sub_grunt;
		}
		else if (tier == _ff_tier_infantry)
		{
			toggle = _ff_unit_covenant_jackals_bit;
			subtype = _ff_sub_jackal;
		}
		else if (tier == _ff_tier_commander)
		{
			toggle = _ff_unit_covenant_elites_bit;
			subtype = _ff_sub_elite_major;
		}
		else
		{
			toggle = _ff_unit_covenant_hunters_bit;
			subtype = _ff_sub_hunter;
		}
	}

	entry = &g_roster[g_roster_count++];
	csmemset(entry, 0, sizeof(*entry));
	entry->variant_tag_index = variant_index;
	entry->faction = faction;
	entry->unit_toggle_bit = toggle;
	entry->tier = tier;
	entry->subtype = subtype;
	entry->is_human_ally_or_enemy = (faction == _firefight_faction_unsc_humans);
}

static boolean point_is_in_valid_bsp(real_point3d const *pt)
{
	struct location loc;

	if (!pt)
		return FALSE;
	if (scenario_leaf_index_from_point(pt) == NONE)
		return FALSE;
	scenario_location_from_point(&loc, pt);
	return loc.cluster_index != NONE;
}

static boolean is_sealed_campaign_intro_spot(real_point3d const *pos)
{
	char const *scen_name;

	if (!pos || global_scenario_index == NONE)
		return FALSE;
	scen_name = tag_get_name(global_scenario_index);
	if (!scen_name)
		return FALSE;

	/* a30 (Halo): skip the sealed Bumblebee lifepod at (-275.3, -730.4, -102.7) */
	if (strstr(scen_name, "a30"))
	{
		if (pos->x > -292.0f && pos->x < -258.0f &&
			pos->y > -748.0f && pos->y < -712.0f)
		{
			return TRUE;
		}
	}
	/* a10 (Pillar of Autumn): skip sealed cryo tubes at (-57.8, 37.9) */
	if (strstr(scen_name, "a10"))
	{
		if (pos->x > -72.0f && pos->x < -45.0f &&
			pos->y > 24.0f && pos->y < 52.0f)
		{
			return TRUE;
		}
	}
	return FALSE;
}

static void add_spawn_point(real_point3d const *pos, real facing)
{
	short i;

	if (!pos || g_spawn_point_count >= MAX_SPAWN_POINTS)
		return;
	if (is_sealed_campaign_intro_spot(pos))
		return;

	for (i = 0; i < g_spawn_point_count; i++)
	{
		if (distance_squared3d(&g_spawn_points[i], pos) < 4.0f)
			return;
	}

	g_spawn_points[g_spawn_point_count] = *pos;
	g_spawn_facings[g_spawn_point_count] = facing;
	g_spawn_point_count++;
}

static boolean is_stock_map_stem(char const *stem)
{
	static char const *const k_stock_maps[] = {
		/* Stock Multiplayer (19) */
		"beavercreek", "bloodgulch", "boardingaction", "carousel", "chillout",
		"damnation", "dangercanyon", "deathisland", "gephyrophobia", "hangemhigh",
		"icefields", "infinity", "longest", "prisoner", "putput",
		"ratrace", "sidewinder", "timberland", "wizard",
		/* Stock Campaign (10) */
		"a10", "a30", "a50", "b30", "b40",
		"c10", "c20", "c40", "d20", "d40"
	};
	char lowered[128];
	size_t i;

	if (!stem || !stem[0])
		return FALSE;

	lowercase_copy(stem, lowered, sizeof(lowered));
	for (i = 0; i < NUMBEROF(k_stock_maps); i++)
	{
		if (strcmp(lowered, k_stock_maps[i]) == 0)
			return TRUE;
	}
	return FALSE;
}

static boolean is_default_stock_map(void)
{
	char const *loaded_name = cache_file_loaded_map_name();
	char const *scen_path = (global_scenario_index != NONE) ? tag_get_name(global_scenario_index) : NULL;
	char loaded_stem[128];

	if (loaded_name && loaded_name[0])
	{
		char const *slash = strrchr(loaded_name, '\\');
		char *at_sep;
		if (!slash)
			slash = strrchr(loaded_name, '/');
		lowercase_copy(slash ? (slash + 1) : loaded_name, loaded_stem, sizeof(loaded_stem));
		at_sep = strchr(loaded_stem, '@');
		if (at_sep)
			*at_sep = '\0';

		if (is_stock_map_stem(loaded_stem))
			return TRUE;

		/* If this is a Forge-saved variant (e.g. bloodgulch_forge), check whether its base scenario is a stock map */
		if (strstr(loaded_stem, "_forge") != NULL ||
			(scen_path && (strncmp(scen_path, "levels\\forge\\", 13) == 0 || strncmp(scen_path, "levels/forge/", 13) == 0)))
		{
			if (scen_path && scen_path[0])
			{
				char const *leaf = scen_path;
				char const *p;
				for (p = scen_path; *p; p++)
				{
					if (*p == '\\' || *p == '/')
						leaf = p + 1;
				}
				return is_stock_map_stem(leaf);
			}
		}

		/* Any other custom_maps/<name>.map is a 3rd-party custom map, even if its author kept a stock scenario tag path */
		return FALSE;
	}

	if (scen_path && scen_path[0])
	{
		char const *leaf = scen_path;
		char const *p;
		for (p = scen_path; *p; p++)
		{
			if (*p == '\\' || *p == '/')
				leaf = p + 1;
		}
		return is_stock_map_stem(leaf);
	}

	return TRUE;
}

static boolean ff_marker_matches_round(int round_filter, short round_num, boolean is_bonus)
{
	if (is_bonus)
		return (round_filter == FF_ROUND_ALL || round_filter == FF_ROUND_BONUS);

	switch (round_filter)
	{
	case FF_ROUND_ALL:    return TRUE;
	case FF_ROUND_1:      return (round_num == 1);
	case FF_ROUND_2:      return (round_num == 2);
	case FF_ROUND_3:      return (round_num == 3);
	case FF_ROUND_4:      return (round_num == 4);
	case FF_ROUND_5:      return (round_num == 5);
	case FF_ROUND_1_TO_3: return (round_num >= 1 && round_num <= 3);
	case FF_ROUND_4_TO_5: return (round_num >= 4 && round_num <= 5);
	case FF_ROUND_BONUS:  return FALSE;
	default:              return TRUE;
	}
}

static boolean ff_marker_matches_wave(int wave_filter, short wave_num, boolean is_bonus, boolean is_boss_wave)
{
	if (is_bonus)
		return TRUE;

	switch (wave_filter)
	{
	case FF_WAVE_ALL:    return TRUE;
	case FF_WAVE_1:      return (wave_num == 1);
	case FF_WAVE_2:      return (wave_num == 2);
	case FF_WAVE_3_BOSS: return (wave_num == 3 || is_boss_wave);
	default:             return TRUE;
	}
}

static short count_custom_ff_spawn_markers(unsigned long allowed_type_mask)
{
	struct scenario *scen = global_scenario_try_and_get();
	short count = 0;
	short i;

	if (!scen)
		return 0;

	for (i = 0; i < scen->netgame_flags.count; i++)
	{
		struct scenario_netgame_flag *flag = TAG_BLOCK_GET_ELEMENT(
			&scen->netgame_flags, i, struct scenario_netgame_flag);
		int stype;
		if (!flag || flag->type != FF_NETGAME_FLAG_FIREFIGHT_SPAWN)
			continue;
		stype = FF_UNPACK_SPAWN_TYPE(flag->team_index);
		if (allowed_type_mask == 0xFFFFFFFFUL || (allowed_type_mask & (1UL << stype)) != 0)
			count++;
	}
	return count;
}

static boolean map_has_any_custom_ff_spawns(void)
{
	unsigned long wave_or_veh_mask =
		(1UL << FF_SPAWN_TYPE_AI_INFANTRY) |
		(1UL << FF_SPAWN_TYPE_AI_AND_VEHICLES) |
		(1UL << FF_SPAWN_TYPE_ENEMY_VEHICLE) |
		(1UL << FF_SPAWN_TYPE_ENEMY_GHOST) |
		(1UL << FF_SPAWN_TYPE_ENEMY_HEAVY_VEH) |
		(1UL << FF_SPAWN_TYPE_DROPSHIP_ZONE) |
		(1UL << FF_SPAWN_TYPE_PLAYER_VEHICLE);
	return count_custom_ff_spawn_markers(wave_or_veh_mask) > 0;
}

short firefight_spawner_collect_markers_by_type(
	byte ff_type,
	real_point3d *out_pts,
	real *out_radii,
	short max_count)
{
	struct scenario *scen = global_scenario_try_and_get();
	short count = 0;
	short i;

	if (!out_pts || max_count <= 0)
		return 0;

	if (scen)
	{
		for (i = 0; i < scen->netgame_flags.count && count < max_count; i++)
		{
			struct scenario_netgame_flag *flag = TAG_BLOCK_GET_ELEMENT(
				&scen->netgame_flags, i, struct scenario_netgame_flag);
			float r = 6.0f;
			if (!flag || flag->type != FF_NETGAME_FLAG_FIREFIGHT_SPAWN)
				continue;
			if (FF_UNPACK_SPAWN_TYPE(flag->team_index) != (int)ff_type)
				continue;
			out_pts[count] = flag->position;
			forge_ff_get_marker_ext(flag->position.x, flag->position.y, flag->position.z, &r, NULL, NULL, NULL);
			if (out_radii)
				out_radii[count] = (real)(r >= 1.5f ? r : 6.0f);
			count++;
		}
	}

	if (count == 0)
	{
		float xyz_buf[96];
		float rad_buf[32];
		int n = forge_ff_get_zone_markers((unsigned char)ff_type, xyz_buf, rad_buf, NULL, MIN((int)max_count, 32));
		for (i = 0; i < (short)n && count < max_count; i++)
		{
			out_pts[count].x = xyz_buf[i * 3 + 0];
			out_pts[count].y = xyz_buf[i * 3 + 1];
			out_pts[count].z = xyz_buf[i * 3 + 2];
			if (out_radii)
				out_radii[count] = (real)(rad_buf[i] >= 1.5f ? rad_buf[i] : 6.0f);
			count++;
		}
	}

	return count;
}

static short collect_matching_custom_ff_spawns(
	unsigned long allowed_type_mask,
	short round_num,
	short wave_num,
	boolean is_bonus,
	boolean is_boss_wave,
	boolean allow_round_wave_fallback,
	real_point3d *out_pts,
	real *out_facings,
	int *out_types,
	short max_out)
{
	struct scenario *scen = global_scenario_try_and_get();
	short count = 0;
	short pass;
	short i;

	if (!scen || max_out <= 0)
		return 0;

	/* Pass 0: Exact (round + wave) match
	 * Pass 1 (if allow_round_wave_fallback): Exact round match, any wave
	 * Pass 2 (if allow_round_wave_fallback): Any round, any wave */
	for (pass = 0; pass < (allow_round_wave_fallback ? 3 : 1) && count == 0; pass++)
	{
		for (i = 0; i < scen->netgame_flags.count && count < max_out; i++)
		{
			struct scenario_netgame_flag *flag = TAG_BLOCK_GET_ELEMENT(
				&scen->netgame_flags, i, struct scenario_netgame_flag);
			int stype, rfilt, wfilt;

			if (!flag || flag->type != FF_NETGAME_FLAG_FIREFIGHT_SPAWN)
				continue;

			stype = FF_UNPACK_SPAWN_TYPE(flag->team_index);
			rfilt = FF_UNPACK_ROUND_FILTER(flag->team_index);
			wfilt = FF_UNPACK_WAVE_FILTER(flag->team_index);

			if ((allowed_type_mask & (1UL << stype)) == 0)
				continue;
			if (pass == 0 && (!ff_marker_matches_round(rfilt, round_num, is_bonus) ||
				!ff_marker_matches_wave(wfilt, wave_num, is_bonus, is_boss_wave)))
			{
				continue;
			}
			if (pass == 1 && !ff_marker_matches_round(rfilt, round_num, is_bonus))
				continue;

			if (out_pts)
				out_pts[count] = flag->position;
			if (out_facings)
				out_facings[count] = flag->facing;
			if (out_types)
				out_types[count] = stype;
			count++;
		}
	}

	return count;
}

static void discover_map_spawn_points(void)
{
	struct scenario *scen = global_scenario_get();
	short i, j;

	g_spawn_point_count = 0;
	if (!scen)
		return;

	/* AI encounter squad starting locations */
	for (i = 0; i < scen->ai_encounters.count && g_spawn_point_count < MAX_SPAWN_POINTS; i++)
	{
		struct encounter_definition *enc = TAG_BLOCK_GET_ELEMENT(
			&scen->ai_encounters, i, struct encounter_definition);
		if (!enc)
			continue;

		for (j = 0; j < enc->squads.count && g_spawn_point_count < MAX_SPAWN_POINTS; j++)
		{
			struct squad_definition *sq = TAG_BLOCK_GET_ELEMENT(
				&enc->squads, j, struct squad_definition);
			short k;
			if (!sq)
				continue;

			for (k = 0; k < sq->starting_locations.count && g_spawn_point_count < MAX_SPAWN_POINTS; k++)
			{
				struct actor_starting_location *loc = TAG_BLOCK_GET_ELEMENT(
					&sq->starting_locations, k, struct actor_starting_location);
				if (loc)
					add_spawn_point(&loc->position, loc->facing);
			}
		}
	}

	/* Scenario player starting locations */
	for (i = 0; i < scen->players.count && g_spawn_point_count < MAX_SPAWN_POINTS; i++)
	{
		struct player_starting_location *loc = TAG_BLOCK_GET_ELEMENT(
			&scen->players, i, struct player_starting_location);
		if (loc)
			add_spawn_point(&loc->position, loc->facing);
	}

	/* Scenario netgame flags & equipment points (excluding Firefight Spawn markers) */
	for (i = 0; i < scen->netgame_flags.count && g_spawn_point_count < MAX_SPAWN_POINTS; i++)
	{
		struct scenario_netgame_flag *flag = TAG_BLOCK_GET_ELEMENT(
			&scen->netgame_flags, i, struct scenario_netgame_flag);
		if (flag && flag->type != FF_NETGAME_FLAG_FIREFIGHT_SPAWN)
			add_spawn_point(&flag->position, flag->facing);
	}
	for (i = 0; i < scen->netgame_equipment.count && g_spawn_point_count < MAX_SPAWN_POINTS; i++)
	{
		struct scenario_netgame_equipment *eq = TAG_BLOCK_GET_ELEMENT(
			&scen->netgame_equipment, i, struct scenario_netgame_equipment);
		if (eq)
			add_spawn_point(&eq->position, eq->facing);
	}
}

static short count_valid_in_bsp_spawn_points(void)
{
	short count = 0;
	short i;

	for (i = 0; i < g_spawn_point_count; i++)
	{
		if (point_is_in_valid_bsp(&g_spawn_points[i]))
			count++;
	}
	return count;
}

static void ensure_active_firefight_structure_bsp(void)
{
	struct scenario *scen = global_scenario_get();
	short current_valid;
	short best_bsp = 0;
	short best_count = 0;
	short bsp_idx;
	short write_idx = 0;
	short i;

	if (!scen)
		return;

	current_valid = count_valid_in_bsp_spawn_points();
	if (current_valid < 4 && scen->structure_bsp_references.count > 1)
	{
		best_bsp = global_structure_bsp_index_get();
		if (best_bsp == NONE)
			best_bsp = 0;
		best_count = current_valid;

		for (bsp_idx = 0; bsp_idx < scen->structure_bsp_references.count; bsp_idx++)
		{
			short c;
			if (bsp_idx != global_structure_bsp_index_get())
				scenario_switch_structure_bsp(bsp_idx);
			c = count_valid_in_bsp_spawn_points();
			if (c > best_count)
			{
				best_count = c;
				best_bsp = bsp_idx;
			}
			if (c >= 12)
				break;
		}
		if (global_structure_bsp_index_get() != best_bsp)
			scenario_switch_structure_bsp(best_bsp);
	}

	/* Keep only points verified inside the active Structure BSP */
	for (i = 0; i < g_spawn_point_count; i++)
	{
		if (point_is_in_valid_bsp(&g_spawn_points[i]))
		{
			g_spawn_points[write_idx] = g_spawn_points[i];
			g_spawn_facings[write_idx] = g_spawn_facings[i];
			write_idx++;
		}
	}
	g_spawn_point_count = write_idx;
}

boolean firefight_select_player_spawn_point(
	long player_index,
	real_point3d *out_position,
	real *out_facing)
{
	struct scenario *scen = global_scenario_get();
	short valid_player_spawns[64];
	short valid_player_count = 0;
	short abs_player = player_index != NONE ? (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index) : 0;
	short i;

	if (!out_position || !out_facing || !scen)
		return FALSE;

	if (g_spawn_point_count == 0)
	{
		discover_map_spawn_points();
		ensure_active_firefight_structure_bsp();
	}

	{
		real_point3d ff_ps[16];
		short ff_ps_cnt = firefight_spawner_collect_markers_by_type(FF_SPAWN_TYPE_PLAYER_SPAWN, ff_ps, NULL, 16);
		if (ff_ps_cnt > 0)
		{
			short pick = (short)((abs_player + (short)(spawner_rand() % (unsigned long)ff_ps_cnt)) % ff_ps_cnt);
			*out_position = ff_ps[pick];
			*out_facing = 0.0f;
			return TRUE;
		}
	}

	for (i = 0; i < scen->players.count && valid_player_count < 64; i++)
	{
		struct player_starting_location *loc = TAG_BLOCK_GET_ELEMENT(
			&scen->players, i, struct player_starting_location);
		if (!loc)
			continue;
		if (is_sealed_campaign_intro_spot(&loc->position))
			continue;
		if (point_is_in_valid_bsp(&loc->position))
			valid_player_spawns[valid_player_count++] = i;
	}

	if (valid_player_count > 0)
	{
		short pick = valid_player_spawns[(abs_player + (short)(spawner_rand() % (unsigned long)valid_player_count)) % valid_player_count];
		struct player_starting_location *loc = TAG_BLOCK_GET_ELEMENT(
			&scen->players, pick, struct player_starting_location);
		*out_position = loc->position;
		*out_facing = loc->facing;
		return TRUE;
	}

	if (g_spawn_point_count > 0)
	{
		short pick = (short)((abs_player * 3 + (short)spawner_rand()) % g_spawn_point_count);
		if (pick < 0)
			pick = 0;
		*out_position = g_spawn_points[pick];
		*out_facing = g_spawn_facings[pick];
		return TRUE;
	}

	return FALSE;
}

static void scan_ordnance_weapon_and_equipment_tags(void)
{
	struct tag_iterator iter;
	long tag_index;

	ff_power_weapon_tag_count = 0;
	ff_standard_weapon_tag_count = 0;
	ff_ammo_tag_count = 0;
	ff_grenade_tag_count = 0;

	tag_iterator_new(&iter, WEAPON_DEFINITION_TAG);
	while ((tag_index = tag_iterator_next(&iter)) != NONE)
	{
		char const *raw_name = tag_get_name(tag_index);
		char name[256];

		if (!raw_name)
			continue;
		lowercase_copy(raw_name, name, sizeof(name));

		/* Exclude vehicle turrets, flags, oddballs, gravity rifle, and AI-only unpickable weapons */
		if (strstr(name, "vehicles\\") || strstr(name, "flag") || strstr(name, "ball") ||
			strstr(name, "gravity") || strstr(name, "energy sword") || strstr(name, "sentinel") ||
			strstr(name, "gun turret") || strstr(name, "needler\\needler"))
		{
			continue;
		}

		if (strstr(name, "rocket launcher") ||
			strstr(name, "sniper rifle") ||
			strstr(name, "shotgun") ||
			strstr(name, "plasma_cannon") ||
			strstr(name, "flamethrower"))
		{
			if (ff_power_weapon_tag_count < MAX_ORDNANCE_TAG_POOL)
				ff_power_weapon_tags[ff_power_weapon_tag_count++] = tag_index;
			if ((strstr(name, "shotgun") || strstr(name, "sniper rifle")) &&
				ff_standard_weapon_tag_count < MAX_ORDNANCE_TAG_POOL)
			{
				ff_standard_weapon_tags[ff_standard_weapon_tag_count++] = tag_index;
			}
		}
		else if (strstr(name, "assault rifle") ||
			strstr(name, "pistol") ||
			strstr(name, "plasma rifle") ||
			strstr(name, "plasma pistol") ||
			strstr(name, "mp_needler"))
		{
			if (ff_standard_weapon_tag_count < MAX_ORDNANCE_TAG_POOL)
				ff_standard_weapon_tags[ff_standard_weapon_tag_count++] = tag_index;
		}
		else
		{
			struct game_variant_options const *opts = game_variant_options_get();
			unsigned int base_cnt = forge_get_base_map_tag_count();
			unsigned int abs_idx = (unsigned int)DATUM_INDEX_TO_ABSOLUTE_INDEX(tag_index);

			if ((!opts || opts->firefight_custom_tags_pool) &&
				base_cnt > 0 && base_cnt != 0x7FFFFFFFU && abs_idx >= base_cnt)
			{
				boolean is_heavy = (strstr(name, "rocket") || strstr(name, "sniper") ||
					strstr(name, "laser") || strstr(name, "cannon") ||
					strstr(name, "shotgun") || strstr(name, "rail") || strstr(name, "sword"));
				if (is_heavy && ff_power_weapon_tag_count < MAX_ORDNANCE_TAG_POOL)
					ff_power_weapon_tags[ff_power_weapon_tag_count++] = tag_index;
				else if (!is_heavy && ff_standard_weapon_tag_count < MAX_ORDNANCE_TAG_POOL)
					ff_standard_weapon_tags[ff_standard_weapon_tag_count++] = tag_index;
			}
		}
	}

	tag_iterator_new(&iter, EQUIPMENT_DEFINITION_TAG);
	while ((tag_index = tag_iterator_next(&iter)) != NONE)
	{
		char const *raw_name = tag_get_name(tag_index);
		char name[256];

		if (!raw_name)
			continue;
		lowercase_copy(raw_name, name, sizeof(name));

		if (strstr(name, "frag grenade") || strstr(name, "plasma grenade"))
		{
			if (ff_grenade_tag_count < MAX_ORDNANCE_TAG_POOL)
				ff_grenade_tags[ff_grenade_tag_count++] = tag_index;
		}
		else if (strstr(name, "ammo") ||
			strstr(name, "health pack") ||
			strstr(name, "shield") ||
			strstr(name, "camouflage") ||
			strstr(name, "double speed"))
		{
			if (ff_ammo_tag_count < MAX_ORDNANCE_TAG_POOL)
				ff_ammo_tags[ff_ammo_tag_count++] = tag_index;
		}
	}
}

void firefight_spawner_tags_loaded(char const *scenario_name)
{
	(void)scenario_name;
}

void firefight_spawner_initialize_map(void)
{
	struct tag_iterator iter;
	long tag_index;
	short i;

	g_roster_count = 0;
	for (i = 0; i < MAX_FRIENDLY_UNITS; i++)
		g_friendly_units[i] = NONE;
	g_friendly_unit_count = 0;
	g_queued_reinforcement_enemies = 0;
	ff_state.enemies_queued = 0;
	csmemset(&g_friendly_dropship, 0, sizeof(g_friendly_dropship));
	g_friendly_dropship.vehicle_index = NONE;
	csmemset(g_straggler_slot_stall, 0, sizeof(g_straggler_slot_stall));
	g_spawner_rng = (unsigned long)(game_time_get() + 0x5A17C3UL);
	g_last_aggro_refresh_tick = 0;
	for (i = 0; i < MAX_SALVAGE_VEHICLES; i++)
	{
		g_salvage_vehicles[i].vehicle_index = NONE;
		g_salvage_vehicles[i].empty_ticks = 0;
	}

	tag_iterator_new(&iter, ACTOR_VARIANT_DEFINITION_TAG);
	while ((tag_index = tag_iterator_next(&iter)) != NONE)
	{
		classify_custom_actor_variant_fallback(tag_index);
	}

	scan_ordnance_weapon_and_equipment_tags();
	discover_map_spawn_points();
	ensure_active_firefight_structure_bsp();
}

void firefight_spawner_dispose_map(void)
{
	short i;
	g_roster_count = 0;
	g_spawn_point_count = 0;
	for (i = 0; i < MAX_FRIENDLY_UNITS; i++)
		g_friendly_units[i] = NONE;
	g_friendly_unit_count = 0;
	g_queued_reinforcement_enemies = 0;
	ff_state.enemies_queued = 0;
	g_friendly_dropship.vehicle_index = NONE;
	g_friendly_dropship.phase = DROPSHIP_PHASE_NONE;
	csmemset(g_straggler_slot_stall, 0, sizeof(g_straggler_slot_stall));
	ff_power_weapon_tag_count = 0;
	ff_standard_weapon_tag_count = 0;
	ff_ammo_tag_count = 0;
	ff_grenade_tag_count = 0;
	for (i = 0; i < MAX_SALVAGE_VEHICLES; i++)
	{
		g_salvage_vehicles[i].vehicle_index = NONE;
		g_salvage_vehicles[i].empty_ticks = 0;
	}
}

short firefight_queued_enemies_count(void)
{
	short dropship_pending = (ff_state.active_dropship.phase != DROPSHIP_PHASE_NONE &&
		!ff_state.active_dropship.payload_deployed &&
		ff_state.active_dropship.squad_to_spawn > 0) ?
		ff_state.active_dropship.squad_to_spawn : 0;

	return (short)(g_queued_reinforcement_enemies + dropship_pending);
}

/* ---------- Tracked Enemy Helpers */

void firefight_track_enemy_unit(
	long unit_index,
	byte tier)
{
	short i;

	if (unit_index == NONE)
		return;
	for (i = 0; i < FIREFIGHT_MAX_TRACKED_ENEMIES; i++)
	{
		if (ff_state.tracked_enemy_units[i] == NONE)
		{
			ff_state.tracked_enemy_units[i] = unit_index;
			ff_state.tracked_enemy_tiers[i] = tier;
			ff_state.enemies_alive++;
			return;
		}
	}
}

void firefight_prune_dead_tracked_enemies(void)
{
	short alive = 0;
	short i;

	for (i = 0; i < FIREFIGHT_MAX_TRACKED_ENEMIES; i++)
	{
		long u_idx = ff_state.tracked_enemy_units[i];
		if (u_idx != NONE)
		{
			struct unit_datum *u = (struct unit_datum *)object_try_and_get_and_verify_type(
				u_idx, _object_mask_unit);
			if (u && !TEST_FLAG(u->object.damage_flags, _object_dead_bit))
			{
				alive++;
			}
			else
			{
				ff_state.tracked_enemy_units[i] = NONE;
				ff_state.tracked_enemy_tiers[i] = 0;
			}
		}
	}
	ff_state.enemies_alive = alive;
}

/* ---------- Living Player & Spawn Zone Queries */

static short get_living_player_positions(real_point3d *out_positions, long *out_units, short max_count)
{
	struct data_iterator iter;
	struct player_datum *player;
	short count = 0;

	if (!player_data)
		return 0;

	data_iterator_new(&iter, player_data);
	while ((player = data_iterator_next(&iter)) != NULL && count < max_count)
	{
		if (player->unit_index != NONE)
		{
			struct unit_datum *unit = (struct unit_datum *)object_try_and_get_and_verify_type(
				player->unit_index, _object_mask_unit);
			if (unit && !TEST_FLAG(unit->object.damage_flags, _object_dead_bit))
			{
				if (out_positions)
					object_get_origin(player->unit_index, &out_positions[count]);
				if (out_units)
					out_units[count] = player->unit_index;
				count++;
			}
		}
	}

	return count;
}

static short get_living_human_player_positions(
	real_point3d *out_positions,
	long *out_units,
	short max_count)
{
	struct data_iterator iter;
	struct player_datum *player;
	short count = 0;

	if (!player_data)
		return 0;

	data_iterator_new(&iter, player_data);
	while ((player = data_iterator_next(&iter)) != NULL && count < max_count)
	{
		if (player->unit_index != NONE)
		{
			struct unit_datum *unit = (struct unit_datum *)object_try_and_get_and_verify_type(
				player->unit_index, _object_mask_unit);
			if (unit && !TEST_FLAG(unit->object.damage_flags, _object_dead_bit))
			{
				if (out_positions)
					object_get_origin(player->unit_index, &out_positions[count]);
				if (out_units)
					out_units[count] = player->unit_index;
				count++;
			}
		}
	}
	return count;
}

static short select_wave_spawn_zones(
	real_point3d *out_zones,
	real *out_facings,
	short desired_zones,
	short round_num,
	short wave_num,
	boolean is_bonus,
	boolean is_boss_wave)
{
	real_point3d player_positions[16];
	short human_count = get_living_human_player_positions(player_positions, NULL, 16);
	struct scenario *scen = global_scenario_get();
	short candidate_indices[MAX_SPAWN_POINTS];
	short candidate_count = 0;
	short selected = 0;
	short i, s;

	/* Custom Forge Firefight Spawn Override:
	 * When the map has placed Firefight Infantry/Dropship Spawn markers ('ffsp' / flag->type == 15),
	 * limit AI wave spawning to the user's placed Firefight Spawn markers! */
	{
		unsigned long infantry_mask =
			(1UL << FF_SPAWN_TYPE_AI_INFANTRY) |
			(1UL << FF_SPAWN_TYPE_AI_AND_VEHICLES) |
			(1UL << FF_SPAWN_TYPE_DROPSHIP_ZONE);
		if (count_custom_ff_spawn_markers(infantry_mask) > 0)
		{
			real_point3d custom_pts[MAX_SPAWN_POINTS];
			real custom_facings[MAX_SPAWN_POINTS];
			int custom_types[MAX_SPAWN_POINTS];
			short custom_count = collect_matching_custom_ff_spawns(
				infantry_mask,
				round_num,
				wave_num,
				is_bonus,
				is_boss_wave,
				TRUE,
				custom_pts,
				custom_facings,
				custom_types,
				MAX_SPAWN_POINTS);

			if (custom_count > 0)
			{
				/* Prefer custom markers >= 5.0u from living players if multiple markers exist */
				for (i = 0; i < custom_count; i++)
				{
					real min_player_dist = 9999.0f;
					short p;
					for (p = 0; p < human_count; p++)
					{
						real d = distance3d(&custom_pts[i], &player_positions[p]);
						if (d < min_player_dist)
							min_player_dist = d;
					}
					if (human_count == 0 || min_player_dist >= 5.0f)
						candidate_indices[candidate_count++] = i;
				}
				if (candidate_count == 0)
				{
					for (i = 0; i < custom_count; i++)
						candidate_indices[candidate_count++] = i;
				}

				/* If a DROPSHIP ZONE marker is among candidates, place it in slot 0 so the Spirit/Pelican targets it first */
				for (i = 0; i < candidate_count; i++)
				{
					short c_idx = candidate_indices[i];
					if (custom_types[c_idx] == FF_SPAWN_TYPE_DROPSHIP_ZONE)
					{
						out_zones[0] = custom_pts[c_idx];
						out_facings[0] = custom_facings[c_idx];
						selected = 1;
						candidate_indices[i] = candidate_indices[--candidate_count];
						break;
					}
				}

				while (selected < desired_zones && candidate_count > 0)
				{
					short pick_slot = (short)(spawner_rand() % (unsigned long)candidate_count);
					short c_idx = candidate_indices[pick_slot];
					boolean too_close = FALSE;

					for (s = 0; s < selected; s++)
					{
						if (distance3d(&out_zones[s], &custom_pts[c_idx]) < 2.5f)
						{
							too_close = TRUE;
							break;
						}
					}

					candidate_indices[pick_slot] = candidate_indices[--candidate_count];
					if (!too_close || candidate_count == 0)
					{
						out_zones[selected] = custom_pts[c_idx];
						out_facings[selected] = custom_facings[c_idx];
						selected++;
					}
				}

				return selected;
			}
		}
	}

	if (g_spawn_point_count == 0)
		discover_map_spawn_points();

	/* Pass 1: Strict safe distance from living players (>= 16u), generators (>= 12u), and player spawns (>= 10u) */
	for (i = 0; i < g_spawn_point_count; i++)
	{
		real min_player_dist = 9999.0f;
		real min_gen_dist = 9999.0f;
		real min_spawn_dist = 9999.0f;
		short p, g;

		if (!point_is_in_valid_bsp(&g_spawn_points[i]))
			continue;

		for (p = 0; p < human_count; p++)
		{
			real d = distance3d(&g_spawn_points[i], &player_positions[p]);
			if (d < min_player_dist)
				min_player_dist = d;
		}

		for (g = 0; g < ff_state.generator_count && g < FIREFIGHT_MAX_GENERATORS; g++)
		{
			if (ff_state.generators[g].alive)
			{
				real d = distance3d(&g_spawn_points[i], &ff_state.generators[g].position);
				if (d < min_gen_dist)
					min_gen_dist = d;
			}
		}

		if (scen)
		{
			for (p = 0; p < scen->players.count && p < 8; p++)
			{
				struct player_starting_location *loc = TAG_BLOCK_GET_ELEMENT(
					&scen->players, p, struct player_starting_location);
				if (loc)
				{
					real d = distance3d(&g_spawn_points[i], &loc->position);
					if (d < min_spawn_dist)
						min_spawn_dist = d;
				}
			}
		}

		if ((human_count == 0 || (min_player_dist >= 16.0f && min_player_dist <= 85.0f)) &&
			min_gen_dist >= 12.0f &&
			min_spawn_dist >= 10.0f)
		{
			candidate_indices[candidate_count++] = i;
		}
	}

	/* Pass 2: Relaxed safe distance on smaller maps (>= 11u from players and >= 9u from generators) */
	if (candidate_count == 0)
	{
		for (i = 0; i < g_spawn_point_count; i++)
		{
			real min_player_dist = 9999.0f;
			real min_gen_dist = 9999.0f;
			short p, g;

			if (!point_is_in_valid_bsp(&g_spawn_points[i]))
				continue;

			for (p = 0; p < human_count; p++)
			{
				real d = distance3d(&g_spawn_points[i], &player_positions[p]);
				if (d < min_player_dist)
					min_player_dist = d;
			}
			for (g = 0; g < ff_state.generator_count && g < FIREFIGHT_MAX_GENERATORS; g++)
			{
				if (ff_state.generators[g].alive)
				{
					real d = distance3d(&g_spawn_points[i], &ff_state.generators[g].position);
					if (d < min_gen_dist)
						min_gen_dist = d;
				}
			}

			if ((human_count == 0 || min_player_dist >= 11.0f) && min_gen_dist >= 9.0f)
			{
				candidate_indices[candidate_count++] = i;
			}
		}
	}

	/* Pass 3: Pick valid BSP spawn points that are farthest from players and generators */
	if (candidate_count == 0)
	{
		short best_idx = NONE;
		real best_clearance = -1.0f;

		for (i = 0; i < g_spawn_point_count; i++)
		{
			real min_dist = 9999.0f;
			short p, g;

			if (!point_is_in_valid_bsp(&g_spawn_points[i]))
				continue;

			for (p = 0; p < human_count; p++)
			{
				real d = distance3d(&g_spawn_points[i], &player_positions[p]);
				if (d < min_dist)
					min_dist = d;
			}
			for (g = 0; g < ff_state.generator_count && g < FIREFIGHT_MAX_GENERATORS; g++)
			{
				if (ff_state.generators[g].alive)
				{
					real d = distance3d(&g_spawn_points[i], &ff_state.generators[g].position);
					if (d < min_dist)
						min_dist = d;
				}
			}
			if (min_dist >= 7.0f)
				candidate_indices[candidate_count++] = i;
			if (min_dist > best_clearance)
			{
				best_clearance = min_dist;
				best_idx = i;
			}
		}
		if (candidate_count == 0 && best_idx != NONE)
			candidate_indices[candidate_count++] = best_idx;
	}

	while (selected < desired_zones && candidate_count > 0)
	{
		short pick_slot = (short)(spawner_rand() % (unsigned long)candidate_count);
		short spawn_idx = candidate_indices[pick_slot];
		boolean too_close = FALSE;

		for (s = 0; s < selected; s++)
		{
			if (distance3d(&out_zones[s], &g_spawn_points[spawn_idx]) < 7.0f)
			{
				too_close = TRUE;
				break;
			}
		}

		candidate_indices[pick_slot] = candidate_indices[--candidate_count];

		if (!too_close || candidate_count == 0)
		{
			out_zones[selected] = g_spawn_points[spawn_idx];
			out_facings[selected] = g_spawn_facings[spawn_idx];
			selected++;
		}
	}

	if (selected == 0 && human_count > 0)
	{
		for (s = 0; s < desired_zones; s++)
		{
			real angle = (real)s * (2.0f * 3.14159265f / (real)desired_zones) + spawner_rand_range(0.0f, 1.0f);
			real_point3d candidate = player_positions[0];
			candidate.x += (real)cos(angle) * 20.0f;
			candidate.y += (real)sin(angle) * 20.0f;
			candidate.z += 0.3f;
			out_zones[selected] = candidate;
			out_facings[selected] = angle + 3.14159265f;
			selected++;
		}
	}

	return selected;
}

/* ---------- AI Actor Creation & Target Aggro Direction */

enum
{
	AI_UNIT_EFFECT_MAGIC_SIGHT = 3
};

static void spawn_insertion_beacon_effect(
	real_point3d const *position,
	 long owner_unit_index,
	 byte wave_faction,
	 boolean is_boss_wave)
{
	long effect_tag = NONE;
	char const *marker_names[1];
	real_point3d marker_points[1];
	real_vector3d marker_forwards[1];

	if (!position)
		return;

	if (wave_faction == _firefight_faction_flood)
		effect_tag = tag_loaded(EFFECT_DEFINITION_TAG, "characters\\floodcarrier\\effects\\carrier burst");
	if (effect_tag == NONE && is_boss_wave)
		effect_tag = tag_loaded(EFFECT_DEFINITION_TAG, "weapons\\plasma grenade\\effects\\explosion");
	if (effect_tag == NONE)
		effect_tag = tag_loaded(EFFECT_DEFINITION_TAG, "effects\\coop teleport");
	if (effect_tag == NONE)
		return;

	marker_names[0] = "";
	marker_points[0] = *position;
	marker_points[0].z += 0.35f;
	marker_forwards[0] = *global_up3d;

	skulls_effect_harmless = TRUE;
	effect_new_unattached_from_markers(
		effect_tag,
		owner_unit_index,
		NULL,
		1,
		marker_names,
		marker_points,
		marker_forwards,
		0.0f,
		0.0f,
		NULL,
		NULL,
		TRUE);
	skulls_effect_harmless = FALSE;
}

static void patch_actor_for_firefight_pursuit(
	struct actor_definition *actor_def,
	struct actor_variant_definition *variant_def)
{
	if (actor_def)
	{
		if (actor_def->perception.maximum_vision_distance < 250.0f)
			actor_def->perception.maximum_vision_distance = 250.0f;
		actor_def->perception.central_vision_angle = _pi;
		actor_def->perception.maximum_vision_angle = _pi;
		actor_def->perception.peripheral_vision_angle = _pi;
		if (actor_def->perception.peripheral_distance < 250.0f)
			actor_def->perception.peripheral_distance = 250.0f;
		if (actor_def->perception.hearing_distance < 250.0f)
			actor_def->perception.hearing_distance = 250.0f;

		SET_FLAG(actor_def->flags, _actor_definition_can_see_in_darkness_bit, TRUE);
		SET_FLAG(actor_def->flags, _actor_definition_always_charge_bit, TRUE);
		SET_FLAG(actor_def->flags, _actor_definition_charge_in_attacking_mode_bit, TRUE);
		SET_FLAG(actor_def->flags, _actor_definition_crouch_try_not_to_move_bit, FALSE);
		SET_FLAG(actor_def->flags, _actor_definition_crouch_when_guarding_bit, FALSE);
		SET_FLAG(actor_def->flags, _actor_definition_defensive_crouch_while_charging_bit, FALSE);

		if (actor_def->type == _actor_hunter ||
			actor_def->type == _actor_combat_form ||
			actor_def->type == _actor_carrier_form ||
			actor_def->type == _actor_infection_form)
		{
			SET_FLAG(actor_def->flags, _actor_definition_always_berserk_in_attacking_mode_bit, TRUE);
			if (actor_def->berserk.proximity_berserk_distance < 45.0f)
				actor_def->berserk.proximity_berserk_distance = 45.0f;
		}
	}

	if (variant_def)
	{
		if (variant_def->ranged_combat.maximum_firing_range < 25.0f ||
			variant_def->ranged_combat.maximum_firing_range > 45.0f)
		{
			variant_def->ranged_combat.maximum_firing_range = 35.0f;
		}
		if (variant_def->ranged_combat.modified_vision_range < 350.0f)
			variant_def->ranged_combat.modified_vision_range = 350.0f;
		if (variant_def->ranged_combat.combat_range_lower_bound > 1.5f ||
			variant_def->ranged_combat.combat_range_lower_bound <= 0.0f)
		{
			variant_def->ranged_combat.combat_range_lower_bound = 1.5f;
		}
		if (variant_def->ranged_combat.combat_range_upper_bound > 10.0f ||
			variant_def->ranged_combat.combat_range_upper_bound < 4.0f)
		{
			variant_def->ranged_combat.combat_range_upper_bound = 7.5f;
		}
	}
}

static void direct_actor_toward_unit(long actor_index, long target_unit_index)
{
	struct actor_datum *actor;
	struct object_datum *target_obj;
	long prop_index;
	boolean is_generator_target = FALSE;
	short gen_slot = NONE;

	if (actor_index == NONE || target_unit_index == NONE)
		return;

	actor = actor_try_and_get(actor_index);
	if (!actor)
		return;

	actor->meta.force_active = TRUE;
	actor->meta.dormant_desire = FALSE;
	if (!actor->meta.active)
		actor_set_active(actor_index, TRUE);
	if (actor->meta.active && actor->meta.dormant)
		actor_set_dormant(actor_index, FALSE);
	if (!actor->meta.active)
		return;

	actor->external_orders.defending = FALSE;
	actor->emotions.currently_defending = FALSE;
	actor->emotions.forced_to_charge = TRUE;
	if (actor->state.artificial_combat_status < 4)
		actor->state.artificial_combat_status = 4;

	/* prop_get_base_by_unit_index requires target_unit_index to be a biped unit */
	target_obj = object_try_and_get_and_verify_type(target_unit_index, _object_mask_biped);
	if (!target_obj)
		return;

	is_generator_target = firefight_is_generator_object(target_unit_index, &gen_slot);

	prop_index = prop_get_base_by_unit_index(actor_index, target_unit_index, TRUE, TRUE);
	if (prop_index != NONE)
	{
		struct prop_datum *prop = prop_try_and_get(prop_index);

		/* Resolve orphan props to their base parent prop before magic sight acknowledgment */
		if (prop && prop->state >= _prop_state_uninspected_orphan && prop->state <= _prop_state_inspected_orphan)
		{
			prop_index = prop->parent_prop_index;
			prop = prop_index != NONE ? prop_try_and_get(prop_index) : NULL;
		}
		if (prop && (actor->target.target_prop_index != prop_index || prop->state != _prop_state_acknowledged))
		{
			actor_handle_unit_effect(actor_index, prop_index, AI_UNIT_EFFECT_MAGIC_SIGHT);
			prop = prop_try_and_get(prop_index);
		}
		if (prop && prop->state >= _prop_state_becoming_unacknowledged && prop->state <= _prop_state_acknowledged)
		{
			prop->enemy = TRUE;
			prop->ally = FALSE;
			prop->preferred_target = !is_generator_target;
			prop->ineffability = 3; /* _actor_perception_unmistakable */
			if (!is_generator_target || actor->target.target_prop_index == NONE)
			{
				if (!is_generator_target && actor->target.target_prop_index == NONE)
				{
					prop->currently_damaging_me = TRUE;
					prop->ticks_since_damage = 0;
				}
				actor->target.target_prop_index = prop_index;
				actor->target.target_type = 4; /* _actor_target_acknowledged_enemy */
			}
		}
	}

	if (!actor->meta.swarm && actor->meta.unit_index != NONE)
	{
		struct unit_datum *u = (struct unit_datum *)object_try_and_get_and_verify_type(
			actor->meta.unit_index, _object_mask_unit);
		if (u && u->object.parent_object_index == NONE)
		{
			real_point3d u_pos;
			real_point3d t_pos;
			real dist;

			object_get_origin(actor->meta.unit_index, &u_pos);
			object_get_origin(target_unit_index, &t_pos);
			dist = distance3d(&u_pos, &t_pos);

			if (!actor->control.path.path.valid && !actor->control.path.refreshed_this_tick && dist > 3.5f)
			{
				if (prop_index != NONE)
					actor_move_to_prop(actor_index, prop_index, is_generator_target ? 3.5f : 5.0f);
				else
					actor_move_to_point(actor_index, &t_pos, NONE, NONE);
			}

			if (magnitude_squared3d(&u->object.translational_velocity) < 0.01f && dist > 4.0f)
			{
				real_vector3d dir;
				vector_from_points3d(&u_pos, &t_pos, &dir);
				dir.k = 0.0f;
				if (normalize3d(&dir) > 0.0f)
				{
					real_point3d desired_pt;
					real_point3d safe_pt;
					desired_pt.x = u_pos.x + dir.i * 0.55f;
					desired_pt.y = u_pos.y + dir.j * 0.55f;
					desired_pt.z = u_pos.z;
					if (!recast_halo_is_ready(RECAST_MESH_INFANTRY))
					{
						unit_port_run(actor->meta.unit_index, &dir);
					}
					else if (recast_halo_clamp_step_safe(&u_pos, &desired_pt, FALSE, &safe_pt))
					{
						real_vector3d safe_dir;
						real safe_len;
						vector_from_points3d(&u_pos, &safe_pt, &safe_dir);
						safe_dir.k = 0.0f;
						safe_len = normalize3d(&safe_dir);
						if (safe_len >= 0.15f)
							unit_port_run(actor->meta.unit_index, &safe_dir);
					}
				}
			}

			/* If targeting a generator and within firing range with clear aim, encourage firing at the generator */
			if (is_generator_target && dist <= 22.0f)
			{
				real_vector3d aim_dir;
				t_pos.z += 0.55f;
				vector_from_points3d(&u_pos, &t_pos, &aim_dir);
				if (normalize3d(&aim_dir) > 0.0f)
				{
					u->unit.desired_aiming_vector = aim_dir;
					u->unit.desired_looking_vector = aim_dir;
					u->unit.desired_facing_vector = aim_dir;
					if (dist <= 16.0f && (game_time_get() % 30) < 18)
					{
						SET_FLAG(u->unit.control_flags, _unit_control_weapon_primary_trigger_bit, TRUE);
						u->unit.primary_trigger = 1.0f;
					}
				}
			}
		}
	}
}

static long spawn_single_actor_at(
	long variant_tag_index,
	byte tier,
	real_point3d const *base_pos,
	real facing,
	short forced_team_index,
	boolean is_wave_enemy)
{
	struct actor_variant_definition *variant_def;
	struct actor_definition *actor_def;
	struct object_placement_data placement;
	real_point3d pos;
	long unit_index;
	long actor_index;
	boolean saved_swarm_flag;

	if (!ai_globals || !ai_globals->ai_initialized_for_map || variant_tag_index == NONE)
		return NONE;

	variant_def = actor_variant_definition_get(variant_tag_index);
	if (!variant_def || variant_def->unit_reference.index == NONE || variant_def->actor_reference.index == NONE)
		return NONE;

	actor_def = actor_definition_get(variant_def->actor_reference.index);
	if (!actor_def)
		return NONE;

	patch_actor_for_firefight_pursuit(actor_def, variant_def);

	pos = *base_pos;
	pos.x += spawner_rand_range(-1.8f, 1.8f);
	pos.y += spawner_rand_range(-1.8f, 1.8f);
	project_point_to_ground(&pos, 0.25f);
	if (recast_halo_is_ready(RECAST_MESH_INFANTRY))
	{
		real_point3d mesh_pt;
		if (recast_halo_point_on_mesh(&pos, 2.5f, 3.0f, FALSE, &mesh_pt))
		{
			pos = mesh_pt;
			pos.z += 0.15f;
		}
	}

	object_placement_data_new(&placement, variant_def->unit_reference.index, NONE);
	placement.position = pos;
	vector3d_from_angle(&placement.forward, facing);
	if (forced_team_index != NONE)
		placement.owner_team_index = forced_team_index;

	unit_index = object_new(&placement);
	if (unit_index == NONE)
		return NONE;

	{
		struct unit_datum *spawned_u = unit_try_and_get(unit_index);
		if (spawned_u && spawned_u->object.type == _object_type_biped)
		{
			biped_fix_position(unit_index, NONE, &placement.position, NULL, 1.0f, TRUE, FALSE, FALSE);
		}
	}

	actor_customize_unit(variant_tag_index, unit_index);

	/* Always create Firefight wave actors as individual non-swarm units so each has a 1-to-1 unit_index
	   and never references an unallocated swarm_datum (#65535). */
	saved_swarm_flag = TEST_FLAG(actor_def->flags, _actor_definition_swarm_actor_bit);
	SET_FLAG(actor_def->flags, _actor_definition_swarm_actor_bit, FALSE);

	actor_index = actor_create_for_unit(
		FALSE,
		unit_index,
		variant_tag_index,
		NONE,
		NONE,
		FALSE,
		NONE,
		FALSE,
		2,
		0,
		NONE,
		0);

	SET_FLAG(actor_def->flags, _actor_definition_swarm_actor_bit, saved_swarm_flag);

	if (actor_index == NONE)
	{
		object_delete(unit_index);
		return NONE;
	}

	if (forced_team_index != NONE)
	{
		struct actor_datum *actor = actor_try_and_get(actor_index);
		if (actor)
		{
			actor->meta.team_index = forced_team_index;
			actor_set_team(actor_index, forced_team_index);
		}
	}

	/* Properly activate and wake the actor so object header and actor dormancy stay in sync */
	{
		struct actor_datum *actor = actor_try_and_get(actor_index);
		if (actor)
		{
			actor->meta.force_active = TRUE;
			actor->meta.dormant_desire = FALSE;
			if (!actor->meta.active)
				actor_set_active(actor_index, TRUE);
			if (actor->meta.active && actor->meta.dormant)
				actor_set_dormant(actor_index, FALSE);
		}
	}
	object_set_automatic_deactivation(unit_index, FALSE);
	actor_verify_activation(actor_index);

	if (is_wave_enemy)
	{
		struct game_variant_options const *opts = game_variant_options_get();
		long player_units[16];
		short player_count = get_living_player_positions(NULL, player_units, 16);
		long target_unit = NONE;

		firefight_apply_unit_vitality_scaling(unit_index);

		if (opts && opts->firefight_ai_weapon_sandbox != _firefight_ai_weapons_default &&
			!TEST_FLAG(variant_def->flags, _actor_variant_definition_cannot_use_ranged_weapons_bit) &&
			(tier >= _ff_tier_infantry || opts->firefight_ai_weapon_sandbox == _firefight_ai_weapons_fiesta))
		{
			long swap_tag = NONE;
			if (opts->firefight_ai_weapon_sandbox == _firefight_ai_weapons_fiesta)
			{
				short total_pool = (short)(ff_standard_weapon_tag_count + ff_power_weapon_tag_count);
				if (total_pool > 0)
				{
					short pick = (short)(spawner_rand() % (unsigned long)total_pool);
					swap_tag = (pick < ff_standard_weapon_tag_count) ?
						ff_standard_weapon_tags[pick] :
						ff_power_weapon_tags[pick - ff_standard_weapon_tag_count];
				}
			}
			else if (opts->firefight_ai_weapon_sandbox == _firefight_ai_weapons_promoted)
			{
				if (tier >= _ff_tier_commander && ff_power_weapon_tag_count > 0)
					swap_tag = ff_power_weapon_tags[spawner_rand() % (unsigned long)ff_power_weapon_tag_count];
				else if (ff_standard_weapon_tag_count > 0)
					swap_tag = ff_standard_weapon_tags[spawner_rand() % (unsigned long)ff_standard_weapon_tag_count];
			}
			if (swap_tag != NONE)
			{
				struct object_placement_data w_place;
				long w_obj;
				object_placement_data_new(&w_place, swap_tag, NONE);
				w_place.position = pos;
				w_obj = object_new(&w_place);
				if (w_obj != NONE)
				{
					if (unit_can_use_weapon(unit_index, w_obj))
					{
						unit_delete_all_weapons(unit_index);
						if (!unit_add_weapon_to_inventory(unit_index, w_obj, 1))
							object_delete(w_obj);
					}
					else
					{
						object_delete(w_obj);
					}
				}
			}
		}

		if (player_count > 0)
			target_unit = player_units[spawner_rand() % (unsigned long)player_count];

		if (target_unit != NONE)
			direct_actor_toward_unit(actor_index, target_unit);

		if (ff_state.active_wave_twist == _ff_twist_blackout)
		{
			struct unit_datum *u = unit_try_and_get(unit_index);
			if (u)
			{
				SET_FLAG(u->unit.flags, _unit_active_camouflaged_bit, TRUE);
				u->unit.active_camouflage = 0.85f;
			}
		}
		else if (ff_state.active_wave_twist == _ff_twist_heavy_armor)
		{
			struct unit_datum *u = unit_try_and_get(unit_index);
			if (u)
			{
				u->object.maximum_body_vitality *= 1.35f;
				u->object.body_vitality = 1.0f;
				if (u->object.maximum_shield_vitality > 0.0f)
				{
					u->object.maximum_shield_vitality *= 1.35f;
					u->object.shield_vitality = 1.0f;
				}
			}
		}

		firefight_track_enemy_unit(unit_index, tier);
	}

	return unit_index;
}

/* ---------- Variant Selection for Waves */

static boolean faction_matches_entry(
	byte wave_faction,
	struct firefight_roster_entry const *e)
{
	switch (wave_faction)
	{
	case _firefight_faction_covenant:
		return e->faction == _firefight_faction_covenant;
	case _firefight_faction_flood:
		return e->faction == _firefight_faction_flood;
	case _firefight_faction_grunts:
		return e->unit_toggle_bit == _ff_unit_covenant_grunts_bit;
	case _firefight_faction_elites_heavies:
		return e->faction == _firefight_faction_covenant &&
			(e->tier == _ff_tier_commander || e->tier == _ff_tier_boss_heavy);
	case _firefight_faction_sentinels:
		return e->faction == _firefight_faction_sentinels;
	case _firefight_faction_covenant_flood:
		return e->faction == _firefight_faction_covenant || e->faction == _firefight_faction_flood;
	case _firefight_faction_covenant_sentinels:
		return e->faction == _firefight_faction_covenant || e->faction == _firefight_faction_sentinels;
	case _firefight_faction_flood_sentinels:
		return e->faction == _firefight_faction_flood || e->faction == _firefight_faction_sentinels;
	case _firefight_faction_unsc_humans:
		return e->faction == _firefight_faction_unsc_humans;
	case _firefight_faction_mixed:
	default:
		if (e->is_human_ally_or_enemy && !ff_state.elite_player_mode)
			return FALSE;
		return TRUE;
	}
}

static long pick_wave_enemy_variant(
	byte wave_faction,
	boolean is_bonus,
	boolean want_heavy_or_boss,
	byte *out_tier)
{
	short candidates[MAX_ROSTER_VARIANTS];
	short candidate_count = 0;
	short i;

	for (i = 0; i < g_roster_count; i++)
	{
		struct firefight_roster_entry const *e = &g_roster[i];

		if (!faction_matches_entry(wave_faction, e))
			continue;
		if (!firefight_unit_toggle_enabled((enum firefight_unit_toggle_bit)e->unit_toggle_bit))
			continue;

		if (is_bonus)
		{
			if (e->tier != _ff_tier_fodder)
				continue;
		}
		else if (want_heavy_or_boss)
		{
			if (e->tier != _ff_tier_boss_heavy && e->tier != _ff_tier_commander)
				continue;
		}
		else
		{
			if (e->tier == _ff_tier_boss_heavy)
				continue;
		}
		candidates[candidate_count++] = i;
	}

	if (candidate_count == 0)
	{
		for (i = 0; i < g_roster_count; i++)
		{
			struct firefight_roster_entry const *e = &g_roster[i];
			if (!faction_matches_entry(wave_faction, e))
				continue;
			if (!want_heavy_or_boss && e->tier == _ff_tier_boss_heavy)
				continue;
			candidates[candidate_count++] = i;
		}
	}

	if (candidate_count == 0)
	{
		for (i = 0; i < g_roster_count; i++)
		{
			if (!g_roster[i].is_human_ally_or_enemy || ff_state.elite_player_mode)
				candidates[candidate_count++] = i;
		}
	}

	if (candidate_count == 0)
		return NONE;

	{
		short idx = candidates[spawner_rand() % (unsigned long)candidate_count];
		if (out_tier)
			*out_tier = g_roster[idx].tier;
		return g_roster[idx].variant_tag_index;
	}
}

static long pick_variant_for_subtype(
	byte desired_subtype,
	byte wave_faction,
	byte *out_tier,
	boolean *out_force_stealth,
	boolean *out_force_sword)
{
	short candidates[MAX_ROSTER_VARIANTS];
	short candidate_count = 0;
	short i;
	byte target_subtype = desired_subtype;

	if (out_force_stealth)
		*out_force_stealth = FALSE;
	if (out_force_sword)
		*out_force_sword = FALSE;

	if (wave_faction == _firefight_faction_grunts)
		target_subtype = _ff_sub_grunt;

	/* Exact subtype match among enabled faction units */
	for (i = 0; i < g_roster_count; i++)
	{
		struct firefight_roster_entry const *e = &g_roster[i];

		if (!faction_matches_entry(wave_faction, e))
			continue;
		if (!firefight_unit_toggle_enabled((enum firefight_unit_toggle_bit)e->unit_toggle_bit))
			continue;
		if (e->subtype == target_subtype)
			candidates[candidate_count++] = i;
	}

	if (candidate_count > 0)
	{
		short idx = candidates[spawner_rand() % (unsigned long)candidate_count];
		if (out_tier)
			*out_tier = g_roster[idx].tier;
		if (target_subtype == _ff_sub_elite_stealth && out_force_stealth)
			*out_force_stealth = TRUE;
		if (target_subtype == _ff_sub_elite_zealot && out_force_sword)
			*out_force_sword = TRUE;
		return g_roster[idx].variant_tag_index;
	}

	/* Covenant Elite fallback when only standard minor/major Elite tags are loaded */
	if (target_subtype == _ff_sub_elite_stealth ||
		target_subtype == _ff_sub_elite_zealot ||
		target_subtype == _ff_sub_elite_major ||
		target_subtype == _ff_sub_elite_minor)
	{
		for (i = 0; i < g_roster_count; i++)
		{
			struct firefight_roster_entry const *e = &g_roster[i];
			if (!faction_matches_entry(wave_faction, e))
				continue;
			if (!firefight_unit_toggle_enabled((enum firefight_unit_toggle_bit)e->unit_toggle_bit))
				continue;
			if (e->subtype == _ff_sub_elite_major || e->subtype == _ff_sub_elite_minor)
				candidates[candidate_count++] = i;
		}
		if (candidate_count > 0)
		{
			short idx = candidates[spawner_rand() % (unsigned long)candidate_count];
			if (out_tier)
				*out_tier = (target_subtype == _ff_sub_elite_zealot) ? _ff_tier_boss_heavy : _ff_tier_commander;
			if (target_subtype == _ff_sub_elite_stealth && out_force_stealth)
				*out_force_stealth = TRUE;
			if (target_subtype == _ff_sub_elite_zealot && out_force_sword)
				*out_force_sword = TRUE;
			return g_roster[idx].variant_tag_index;
		}
	}

	/* Tier-matched fallback when faction/subtype tag is unavailable (never promote fodder to boss) */
	{
		byte desired_tier = _ff_tier_infantry;
		if (target_subtype == _ff_sub_grunt)
			desired_tier = _ff_tier_fodder;
		else if (target_subtype == _ff_sub_jackal || target_subtype == _ff_sub_elite_minor)
			desired_tier = _ff_tier_infantry;
		else if (target_subtype == _ff_sub_elite_major || target_subtype == _ff_sub_elite_stealth)
			desired_tier = _ff_tier_commander;
		else if (target_subtype == _ff_sub_elite_zealot || target_subtype == _ff_sub_hunter)
			desired_tier = _ff_tier_boss_heavy;

		for (i = 0; i < g_roster_count; i++)
		{
			struct firefight_roster_entry const *e = &g_roster[i];
			if (!faction_matches_entry(wave_faction, e))
				continue;
			if (!firefight_unit_toggle_enabled((enum firefight_unit_toggle_bit)e->unit_toggle_bit))
				continue;
			if (e->tier == desired_tier)
				candidates[candidate_count++] = i;
		}
		if (candidate_count > 0)
		{
			short idx = candidates[spawner_rand() % (unsigned long)candidate_count];
			if (out_tier)
				*out_tier = g_roster[idx].tier;
			return g_roster[idx].variant_tag_index;
		}

		return pick_wave_enemy_variant(
			wave_faction,
			target_subtype == _ff_sub_grunt,
			desired_tier == _ff_tier_boss_heavy,
			out_tier);
	}
}

static long spawn_subtype_actor_at(
	byte subtype,
	byte wave_faction,
	real_point3d const *base_pos,
	real facing,
	short forced_team_index,
	boolean is_wave_enemy)
{
	byte tier = _ff_tier_infantry;
	boolean force_stealth = FALSE;
	boolean force_sword = FALSE;
	long variant = pick_variant_for_subtype(
		subtype,
		wave_faction,
		&tier,
		&force_stealth,
		&force_sword);
	long unit_index;

	if (variant == NONE)
		return NONE;

	unit_index = spawn_single_actor_at(
		variant,
		tier,
		base_pos,
		facing,
		forced_team_index,
		is_wave_enemy);
	if (unit_index == NONE)
		return NONE;

	if (force_stealth)
	{
		struct unit_datum *u = unit_try_and_get(unit_index);
		if (u)
		{
			SET_FLAG(u->unit.flags, _unit_active_camouflaged_bit, TRUE);
			u->unit.active_camouflage = 1.0f;
		}
	}

	if (force_sword)
	{
		long sword_def = tag_loaded(WEAPON_DEFINITION_TAG, "weapons\\energy sword\\energy sword");
		if (sword_def != NONE && !unit_has_weapon_definition_index(unit_index, sword_def))
		{
			struct object_placement_data w_place;
			long sword_obj;

			object_placement_data_new(&w_place, sword_def, NONE);
			object_get_origin(unit_index, &w_place.position);
			sword_obj = object_new(&w_place);
			if (sword_obj != NONE)
			{
				if (unit_can_use_weapon(unit_index, sword_obj))
				{
					unit_delete_all_weapons(unit_index);
					if (!unit_add_weapon_to_inventory(unit_index, sword_obj, _unit_add_weapon_starting))
						object_delete(sword_obj);
				}
				else
				{
					object_delete(sword_obj);
				}
			}
		}
	}

	return unit_index;
}

/* ---------- Animated Dropship Insertion & Boss Vehicles (Features 3 & 7) */

enum
{
	_ff_unit_seat_ai_enterable_bit = 1,
	_ff_vehicle_ai_driver_enable_bit = 11,
	_ff_vehicle_ai_driver_flying_bit = 12,
	_ff_vehicle_ai_driver_nondirectional_bit = 13,
	_ff_vehicle_ai_driver_hovering_bit = 14
};

struct ff_vehicle_ai_tag_layout
{
	struct unit_definition unit;
	unsigned long flags;
	short type;
	short pad;
	real maximum_forward_speed;
	real maximum_reverse_speed;
	real speed_acceleration;
	real speed_deceleration;
	byte __unknown308[0x78];
	real ai_sideslip_distance;
	real ai_destination_radius;
	real ai_avoidance_distance;
	real ai_pathfinding_radius;
	real ai_charge_repeat_time;
	real ai_strafing_stop_range;
	real ai_oversteer_angle_lower_bound;
	real ai_oversteer_angle_upper_bound;
	real ai_steering_max_angle;
	real ai_steering_max_throttle;
};

typedef char ff_vehicle_ai_flags_offset_assert[
	offsetof(struct ff_vehicle_ai_tag_layout, flags) == 0x2F0 ? 1 : -1];
typedef char ff_vehicle_ai_max_speed_offset_assert[
	offsetof(struct ff_vehicle_ai_tag_layout, maximum_forward_speed) == 0x2F8 ? 1 : -1];
typedef char ff_vehicle_ai_sideslip_offset_assert[
	offsetof(struct ff_vehicle_ai_tag_layout, ai_sideslip_distance) == 0x380 ? 1 : -1];
typedef char ff_vehicle_ai_dest_radius_offset_assert[
	offsetof(struct ff_vehicle_ai_tag_layout, ai_destination_radius) == 0x384 ? 1 : -1];
typedef char ff_vehicle_ai_charge_offset_assert[
	offsetof(struct ff_vehicle_ai_tag_layout, ai_charge_repeat_time) == 0x390 ? 1 : -1];
typedef char ff_vehicle_ai_max_throttle_offset_assert[
	offsetof(struct ff_vehicle_ai_tag_layout, ai_steering_max_throttle) == 0x3A4 ? 1 : -1];

static long find_loaded_vehicle_tag(char const *const *names, short count)
{
	short i;

	for (i = 0; i < count; i++)
	{
		long idx = tag_loaded(VEHICLE_DEFINITION_TAG, names[i]);
		if (idx != NONE)
			return idx;
	}
	return NONE;
}

static void project_point_to_ground(real_point3d *pt, real hover_offset)
{
	struct collision_result coll;
	real_point3d ray_start;
	real_vector3d ray_down = { 0.0f, 0.0f, -18.0f };

	if (!pt)
		return;
	ray_start = *pt;
	ray_start.z += 2.0f;
	if (collision_test_vector(FF_WORLD_COLLISION_FLAGS, &ray_start, &ray_down, NONE, &coll))
	{
		pt->x = coll.point.x;
		pt->y = coll.point.y;
		pt->z = coll.point.z + hover_offset;
	}
	else
	{
		pt->z += hover_offset;
	}
}

static void patch_vehicle_for_ai_driver(long vehicle_tag_index, boolean is_banshee, boolean is_hover)
{
	struct ff_vehicle_ai_tag_layout *vdef;

	if (vehicle_tag_index == NONE)
		return;
	vdef = (struct ff_vehicle_ai_tag_layout *)tag_get(VEHICLE_DEFINITION_TAG, vehicle_tag_index);
	if (!vdef)
		return;

	SET_FLAG(vdef->flags, _ff_vehicle_ai_driver_enable_bit, TRUE);
	if (is_banshee)
	{
		SET_FLAG(vdef->flags, _ff_vehicle_ai_driver_flying_bit, TRUE);
	}
	else
	{
		SET_FLAG(vdef->flags, _ff_vehicle_ai_driver_nondirectional_bit, TRUE);
		if (is_hover)
			SET_FLAG(vdef->flags, _ff_vehicle_ai_driver_hovering_bit, TRUE);
	}

	if (vdef->ai_sideslip_distance <= 0.0f)
		vdef->ai_sideslip_distance = is_banshee ? 4.0f : 2.5f;
	if (vdef->ai_destination_radius <= 0.0f)
		vdef->ai_destination_radius = is_banshee ? 3.5f : 2.0f;
	if (vdef->ai_avoidance_distance <= 0.0f)
		vdef->ai_avoidance_distance = is_banshee ? 8.0f : 4.0f;
	if (vdef->ai_pathfinding_radius <= 0.0f)
		vdef->ai_pathfinding_radius = 1.5f;
	if (vdef->ai_charge_repeat_time <= 0.0f)
		vdef->ai_charge_repeat_time = 2.5f;
	if (vdef->ai_strafing_stop_range <= 0.0f)
		vdef->ai_strafing_stop_range = is_banshee ? 6.0f : 4.5f;
	if (vdef->ai_steering_max_angle <= 0.0f)
		vdef->ai_steering_max_angle = 0.7853982f;
	if (vdef->ai_steering_max_throttle <= 0.0f)
		vdef->ai_steering_max_throttle = 1.0f;

	if (vdef->unit.unit.seats.count > 0)
	{
		struct unit_seat *seat0 = TAG_BLOCK_GET_ELEMENT(&vdef->unit.unit.seats, 0, struct unit_seat);
		if (seat0)
		{
			SET_FLAG(seat0->flags, _ff_unit_seat_ai_enterable_bit, TRUE);
			SET_FLAG(seat0->flags, _unit_seat_driver_bit, TRUE);
			SET_FLAG(seat0->flags, _unit_seat_gunner_bit, TRUE);
		}
	}
}

static long pick_vehicle_driver_variant(long fallback_variant, byte wave_faction)
{
	short i;
	long marine_candidate = NONE;

	/* Prefer an Elite actor variant because Elites have W-driver, B-driver, and G-driver seat animations */
	for (i = 0; i < g_roster_count; i++)
	{
		long v_idx = g_roster[i].variant_tag_index;
		char const *name = v_idx != NONE ? tag_get_name(v_idx) : NULL;
		if (!name)
			continue;
		if (strstr(name, "elite") != NULL && strstr(name, "special") == NULL)
		{
			if (wave_faction != _firefight_faction_unsc_humans)
				return v_idx;
		}
		if (strstr(name, "marine") != NULL || strstr(name, "odst") != NULL)
			marine_candidate = v_idx;
	}

	if (wave_faction == _firefight_faction_unsc_humans && marine_candidate != NONE)
		return marine_candidate;

	for (i = 0; i < g_roster_count; i++)
	{
		long v_idx = g_roster[i].variant_tag_index;
		char const *name = v_idx != NONE ? tag_get_name(v_idx) : NULL;
		if (name && strstr(name, "elite") != NULL)
			return v_idx;
	}

	if (marine_candidate != NONE)
		return marine_candidate;

	return fallback_variant;
}

static boolean start_dropship_insertion(
	boolean is_pelican,
	real_point3d const *landing_zone,
	real facing,
	byte wave_faction,
	boolean is_boss_wave,
	short squad_to_spawn,
	short forced_team)
{
	static char const *const spirit_tags[] = { "vehicles\\c_dropship\\c_dropship", "vehicles\\pelican\\pelican" };
	static char const *const pelican_tags[] = { "vehicles\\pelican\\pelican", "vehicles\\c_dropship\\c_dropship" };
	long dropship_tag = NONE;
	long dropship_index = NONE;
	struct collision_result coll;
	real_point3d ray_start;
	real_vector3d ray_up = { 0.0f, 0.0f, 10.5f };
	boolean has_sky_clearance = TRUE;
	real approach_angle;
	real cos_a;
	real sin_a;
	real_point3d start_pos;
	real_point3d hover_pos;
	real_point3d exit_pos;

	if (!landing_zone)
		return FALSE;

	/* Delete any previous dropship before starting a new insertion */
	if (ff_state.active_dropship.vehicle_index != NONE)
	{
		object_delete(ff_state.active_dropship.vehicle_index);
		ff_state.active_dropship.vehicle_index = NONE;
	}
	ff_state.active_dropship.phase = DROPSHIP_PHASE_NONE;
	ff_state.active_dropship.squad_to_spawn = 0;
	ff_state.active_dropship.payload_deployed = TRUE;

	/* Trigger Covenant Teleport / Orbital Insertion Beacon flash + sound at the zone */
	spawn_insertion_beacon_effect(landing_zone, NONE, wave_faction, is_boss_wave);

	/* Require >= 10.0f world units of vertical ceiling clearance above the drop zone via upward raycast */
	ray_start = *landing_zone;
	ray_start.z += 0.5f;
	if (collision_test_vector(FF_WORLD_COLLISION_FLAGS, &ray_start, &ray_up, NONE, &coll))
	{
		if (coll.t * 10.5f < 10.0f)
			has_sky_clearance = FALSE;
	}

	if (!has_sky_clearance)
		return FALSE;

	dropship_tag = is_pelican ?
		find_loaded_vehicle_tag(pelican_tags, 2) :
		find_loaded_vehicle_tag(spirit_tags, 2);
	if (dropship_tag == NONE)
		return FALSE;

	/* Approach angle from drop_zone out to start_pos; the dropship faces inward toward drop_zone */
	approach_angle = facing + _pi;
	cos_a = cosine(approach_angle);
	sin_a = sine(approach_angle);

	start_pos.x = landing_zone->x + cos_a * 35.0f;
	start_pos.y = landing_zone->y + sin_a * 35.0f;
	start_pos.z = landing_zone->z + 16.0f;

	hover_pos.x = landing_zone->x;
	hover_pos.y = landing_zone->y;
	hover_pos.z = landing_zone->z + 3.5f;

	exit_pos.x = landing_zone->x - cos_a * 45.0f;
	exit_pos.y = landing_zone->y - sin_a * 45.0f;
	exit_pos.z = landing_zone->z + 22.0f;

	{
		struct object_placement_data placement;
		object_placement_data_new(&placement, dropship_tag, NONE);
		placement.position = start_pos;
		placement.forward.i = -cos_a;
		placement.forward.j = -sin_a;
		placement.forward.k = 0.0f;
		normalize3d(&placement.forward);
		placement.owner_team_index = is_pelican ? _game_team_human : _game_team_covenant;
		dropship_index = object_new(&placement);
	}

	if (dropship_index == NONE)
		return FALSE;

	{
		struct object_datum *d_obj = object_try_and_get_and_verify_type(dropship_index, _object_mask_vehicle);
		vehicle_hover(dropship_index, TRUE);
		object_set_automatic_deactivation(dropship_index, FALSE);
		if (d_obj)
		{
			SET_FLAG(d_obj->object.flags, _object_no_collisions_bit, TRUE);
			SET_FLAG(d_obj->object.flags, _object_at_rest_bit, TRUE);
			SET_FLAG(d_obj->object.damage_flags, _object_cannot_take_damage_bit, TRUE);
		}
	}

	ff_state.active_dropship.vehicle_index = dropship_index;
	ff_state.active_dropship.drop_zone = *landing_zone;
	ff_state.active_dropship.start_position = start_pos;
	ff_state.active_dropship.hover_position = hover_pos;
	ff_state.active_dropship.exit_position = exit_pos;
	ff_state.active_dropship.approach_angle = approach_angle;
	ff_state.active_dropship.phase = DROPSHIP_PHASE_DESCENDING;
	ff_state.active_dropship.elapsed_ticks = 0;
	ff_state.active_dropship.timer_ticks = 240;
	ff_state.active_dropship.squad_to_spawn = squad_to_spawn;
	ff_state.active_dropship.forced_team = forced_team;
	ff_state.active_dropship.wave_faction = wave_faction;
	ff_state.active_dropship.is_boss_wave = is_boss_wave;
	ff_state.active_dropship.is_pelican = is_pelican;
	ff_state.active_dropship.payload_deployed = FALSE;

	firefight_announce_banner(_ff_banner_dropship_inbound, 0, 3 * TICKS_PER_SECOND);
	return TRUE;
}

static long spawn_boss_vehicle_at(
	real_point3d const *zone,
	real facing,
	long driver_variant,
	short enemy_team,
	boolean under_dropship)
{
	static char const *const dropship_vehicle_tags[] = {
		"vehicles\\wraith\\wraith",
		"vehicles\\ghost\\ghost_mp",
		"vehicles\\ghost\\ghost"
	};
	static char const *const boss_vehicle_tags[] = {
		"vehicles\\wraith\\wraith",
		"vehicles\\banshee\\banshee",
		"vehicles\\banshee\\banshee_mp",
		"vehicles\\ghost\\ghost_mp",
		"vehicles\\ghost\\ghost",
		"vehicles\\scorpion\\scorpion_mp",
		"vehicles\\scorpion\\scorpion"
	};
	long candidates[8];
	short candidate_count = 0;
	long vehicle_tag;
	char const *v_name;
	boolean is_banshee = FALSE;
	boolean is_hover = FALSE;
	struct object_placement_data placement;
	long vehicle_index;
	long chosen_driver_variant;
	long driver_unit;
	short i;

	if (under_dropship)
	{
		for (i = 0; i < (short)NUMBEROF(dropship_vehicle_tags); i++)
		{
			long idx = tag_loaded(VEHICLE_DEFINITION_TAG, dropship_vehicle_tags[i]);
			if (idx != NONE)
				candidates[candidate_count++] = idx;
		}
	}
	if (candidate_count == 0)
	{
		for (i = 0; i < (short)NUMBEROF(boss_vehicle_tags); i++)
		{
			long idx = tag_loaded(VEHICLE_DEFINITION_TAG, boss_vehicle_tags[i]);
			if (idx != NONE)
				candidates[candidate_count++] = idx;
		}
	}
	if (candidate_count == 0)
		return NONE;

	vehicle_tag = candidates[spawner_rand() % (unsigned long)candidate_count];
	{
		byte boss_veh_mode = global_variant.game_engine_variant.firefight.vehicle_drops_enabled;
		if (boss_veh_mode == 0)
			return NONE;
		if (boss_veh_mode == 2)
		{
			long pref = tag_loaded(VEHICLE_DEFINITION_TAG, "vehicles\\wraith\\wraith");
			if (pref != NONE) vehicle_tag = pref;
		}
		else if (boss_veh_mode == 3)
		{
			long pref = tag_loaded(VEHICLE_DEFINITION_TAG, "vehicles\\banshee\\banshee");
			if (pref == NONE) pref = tag_loaded(VEHICLE_DEFINITION_TAG, "vehicles\\banshee\\banshee_mp");
			if (pref != NONE) vehicle_tag = pref;
		}
		else if (boss_veh_mode == 4)
		{
			long pref = tag_loaded(VEHICLE_DEFINITION_TAG, "vehicles\\scorpion\\scorpion_mp");
			if (pref == NONE) pref = tag_loaded(VEHICLE_DEFINITION_TAG, "vehicles\\scorpion\\scorpion");
			if (pref != NONE) vehicle_tag = pref;
		}
	}
	v_name = tag_get_name(vehicle_tag);
	if (v_name)
	{
		is_banshee = (strstr(v_name, "banshee") != NULL);
		is_hover = (strstr(v_name, "wraith") != NULL || strstr(v_name, "ghost") != NULL);
	}

	patch_vehicle_for_ai_driver(vehicle_tag, is_banshee, is_hover);

	object_placement_data_new(&placement, vehicle_tag, NONE);
	placement.position = *zone;
	if (is_banshee)
	{
		/* Spawn Banshees 8.0f-12.0f units in the air so they immediately fly in and attack */
		struct collision_result coll;
		real_point3d ray_start = *zone;
		real_vector3d ray_up = { 0.0f, 0.0f, 13.0f };
		real air_z = spawner_rand_range(8.5f, 11.5f);

		ray_start.z += 0.5f;
		if (collision_test_vector(FF_WORLD_COLLISION_FLAGS, &ray_start, &ray_up, NONE, &coll))
		{
			real max_z = coll.t * 13.0f - 1.5f;
			if (max_z < air_z)
				air_z = MAX(2.5f, max_z);
		}
		placement.position.z += air_z;
	}
	else
	{
		project_point_to_ground(&placement.position, 0.65f);
	}
	vector3d_from_angle(&placement.forward, facing);
	placement.owner_team_index = enemy_team;

	vehicle_index = object_new(&placement);
	if (vehicle_index == NONE)
		return NONE;

	object_set_automatic_deactivation(vehicle_index, FALSE);
	object_activate(vehicle_index);

	chosen_driver_variant = pick_vehicle_driver_variant(
		driver_variant,
		global_variant.game_engine_variant.firefight.wave_faction);
	driver_unit = spawn_single_actor_at(
		chosen_driver_variant,
		_ff_tier_boss_heavy,
		&placement.position,
		facing,
		enemy_team,
		TRUE);
	if (driver_unit != NONE)
	{
		struct unit_datum *v_unit = unit_try_and_get(vehicle_index);
		struct unit_datum *d_unit = unit_try_and_get(driver_unit);
		struct unit_definition *v_def = v_unit ? unit_definition_get(v_unit->definition_index) : NULL;

		if (v_unit && d_unit && v_def && v_def->unit.seats.count > 0)
		{
			struct unit_seat *seat0 = TAG_BLOCK_GET_ELEMENT(&v_def->unit.seats, 0, struct unit_seat);

			SET_FLAG(v_unit->unit.flags, _unit_actively_controlled_bit, FALSE);
			v_unit->object.owner_team_index = enemy_team;

			/* Ensure the driver biped animation graph matches seat 0's label so unit_enter_seat succeeds */
			if (seat0 && !unit_has_animation_to_enter_seat(driver_unit, vehicle_index, 0))
			{
				static char const *const fallback_seat_labels[] = {
					"W-driver", "G-driver", "B-driver", "S-driver", "stand"
				};
				char saved_label[TAG_STRING_LENGTH + 1];
				short lbl_idx;
				boolean matched = FALSE;
				strncpy(saved_label, seat0->label, TAG_STRING_LENGTH);
				saved_label[TAG_STRING_LENGTH] = '\0';
				for (lbl_idx = 0; lbl_idx < (short)NUMBEROF(fallback_seat_labels); lbl_idx++)
				{
					strncpy(seat0->label, fallback_seat_labels[lbl_idx], TAG_STRING_LENGTH);
					seat0->label[TAG_STRING_LENGTH] = '\0';
					if (unit_has_animation_to_enter_seat(driver_unit, vehicle_index, 0))
					{
						matched = TRUE;
						break;
					}
				}
				if (matched && unit_enter_seat(driver_unit, vehicle_index, 0))
				{
					unit_abort_animation(driver_unit);
					unit_close(vehicle_index);
					v_unit->unit.driver_object_index = driver_unit;
					v_unit->unit.gunner_object_index = driver_unit;
					v_unit->unit.player_index = NONE;
					SET_FLAG(v_unit->unit.flags, _unit_actively_controlled_bit, TRUE);
				}
				strncpy(seat0->label, saved_label, TAG_STRING_LENGTH);
				seat0->label[TAG_STRING_LENGTH] = '\0';
			}
			else if (unit_has_animation_to_enter_seat(driver_unit, vehicle_index, 0) &&
				unit_enter_seat(driver_unit, vehicle_index, 0))
			{
				unit_abort_animation(driver_unit);
				unit_close(vehicle_index);
				v_unit->unit.driver_object_index = driver_unit;
				v_unit->unit.gunner_object_index = driver_unit;
				v_unit->unit.player_index = NONE;
				SET_FLAG(v_unit->unit.flags, _unit_actively_controlled_bit, TRUE);
			}
		}

		if (d_unit && d_unit->unit.actor_index != NONE)
		{
			struct actor_datum *d_actor = actor_try_and_get(d_unit->unit.actor_index);
			long player_units[16];
			short player_count = get_living_player_positions(NULL, player_units, 16);

			if (d_actor && d_unit->object.parent_object_index == vehicle_index)
			{
				d_actor->input.vehicle_index = vehicle_index;
				d_actor->input.vehicle_passenger = FALSE;
				d_actor->input.vehicle_gunner = TRUE;
				if (is_banshee)
				{
					d_actor->state.flying = TRUE;
					d_actor->input.vehicle_driver_type = _actor_vehicle_driver_directional_flying;
					vehicle_hover(vehicle_index, FALSE);
				}
				else
				{
					d_actor->input.vehicle_driver_type = is_hover ?
						_actor_vehicle_driver_hovering_ground :
						_actor_vehicle_driver_nondirectional_ground;
				}
			}
			if (player_count > 0)
				direct_actor_toward_unit(d_unit->unit.actor_index, player_units[0]);
		}
	}

	return vehicle_index;
}

static long spawn_specific_enemy_vehicle_at(
	boolean want_wraith,
	real_point3d const *zone,
	real facing,
	short enemy_team,
	boolean exact_pad)
{
	static char const *const ghost_tags[] = {
		"vehicles\\ghost\\ghost_mp",
		"vehicles\\ghost\\ghost"
	};
	static char const *const wraith_tags[] = {
		"vehicles\\wraith\\wraith",
		"vehicles\\scorpion\\scorpion_mp",
		"vehicles\\scorpion\\scorpion",
		"vehicles\\banshee\\banshee",
		"vehicles\\banshee\\banshee_mp"
	};
	long vehicle_tag = want_wraith ?
		find_loaded_vehicle_tag(wraith_tags, (short)NUMBEROF(wraith_tags)) :
		find_loaded_vehicle_tag(ghost_tags, (short)NUMBEROF(ghost_tags));
	byte driver_tier = _ff_tier_commander;
	long driver_variant = pick_variant_for_subtype(
		_ff_sub_elite_major,
		global_variant.game_engine_variant.firefight.wave_faction,
		&driver_tier,
		NULL,
		NULL);

	if (vehicle_tag == NONE)
	{
		return spawn_boss_vehicle_at(zone, facing, driver_variant, enemy_team, !want_wraith);
	}

	{
		char const *v_name = tag_get_name(vehicle_tag);
		boolean is_banshee = (v_name && strstr(v_name, "banshee") != NULL);
		boolean is_hover = (v_name && (strstr(v_name, "wraith") != NULL || strstr(v_name, "ghost") != NULL));
		struct object_placement_data placement;
		long vehicle_index;
		long chosen_driver_variant;
		long driver_unit;

		patch_vehicle_for_ai_driver(vehicle_tag, is_banshee, is_hover);
		object_placement_data_new(&placement, vehicle_tag, NONE);
		placement.position = *zone;
		if (!exact_pad)
		{
			placement.position.x += spawner_rand_range(-2.0f, 2.0f);
			placement.position.y += spawner_rand_range(-2.0f, 2.0f);
		}
		if (is_banshee)
			placement.position.z += 9.0f;
		else
			project_point_to_ground(&placement.position, 0.65f);
		vector3d_from_angle(&placement.forward, facing);
		placement.owner_team_index = enemy_team;

		vehicle_index = object_new(&placement);
		if (vehicle_index == NONE)
			return NONE;

		object_set_automatic_deactivation(vehicle_index, FALSE);
		object_activate(vehicle_index);

		chosen_driver_variant = pick_vehicle_driver_variant(
			driver_variant,
			global_variant.game_engine_variant.firefight.wave_faction);
		driver_unit = spawn_single_actor_at(
			chosen_driver_variant,
			_ff_tier_boss_heavy,
			&placement.position,
			facing,
			enemy_team,
			TRUE);
		if (driver_unit != NONE)
		{
			struct unit_datum *v_unit = unit_try_and_get(vehicle_index);
			struct unit_datum *d_unit = unit_try_and_get(driver_unit);
			struct unit_definition *v_def = v_unit ? unit_definition_get(v_unit->definition_index) : NULL;

			if (v_unit && d_unit && v_def && v_def->unit.seats.count > 0)
			{
				struct unit_seat *seat0 = TAG_BLOCK_GET_ELEMENT(&v_def->unit.seats, 0, struct unit_seat);

				SET_FLAG(v_unit->unit.flags, _unit_actively_controlled_bit, FALSE);
				v_unit->object.owner_team_index = enemy_team;

				if (seat0 && !unit_has_animation_to_enter_seat(driver_unit, vehicle_index, 0))
				{
					static char const *const fallback_seat_labels[] = {
						"W-driver", "G-driver", "B-driver", "S-driver", "stand"
					};
					char saved_label[TAG_STRING_LENGTH + 1];
					short lbl_idx;
					boolean matched = FALSE;
					strncpy(saved_label, seat0->label, TAG_STRING_LENGTH);
					saved_label[TAG_STRING_LENGTH] = '\0';
					for (lbl_idx = 0; lbl_idx < (short)NUMBEROF(fallback_seat_labels); lbl_idx++)
					{
						strncpy(seat0->label, fallback_seat_labels[lbl_idx], TAG_STRING_LENGTH);
						seat0->label[TAG_STRING_LENGTH] = '\0';
						if (unit_has_animation_to_enter_seat(driver_unit, vehicle_index, 0))
						{
							matched = TRUE;
							break;
						}
					}
					if (matched && unit_enter_seat(driver_unit, vehicle_index, 0))
					{
						unit_abort_animation(driver_unit);
						unit_close(vehicle_index);
						v_unit->unit.driver_object_index = driver_unit;
						v_unit->unit.gunner_object_index = driver_unit;
						v_unit->unit.player_index = NONE;
						SET_FLAG(v_unit->unit.flags, _unit_actively_controlled_bit, TRUE);
					}
					strncpy(seat0->label, saved_label, TAG_STRING_LENGTH);
					seat0->label[TAG_STRING_LENGTH] = '\0';
				}
				else if (unit_has_animation_to_enter_seat(driver_unit, vehicle_index, 0) &&
					unit_enter_seat(driver_unit, vehicle_index, 0))
				{
					unit_abort_animation(driver_unit);
					unit_close(vehicle_index);
					v_unit->unit.driver_object_index = driver_unit;
					v_unit->unit.gunner_object_index = driver_unit;
					v_unit->unit.player_index = NONE;
					SET_FLAG(v_unit->unit.flags, _unit_actively_controlled_bit, TRUE);
				}
			}

			if (d_unit && d_unit->unit.actor_index != NONE)
			{
				struct actor_datum *d_actor = actor_try_and_get(d_unit->unit.actor_index);
				long player_units[16];
				short player_count = get_living_player_positions(NULL, player_units, 16);

				if (d_actor && d_unit->object.parent_object_index == vehicle_index)
				{
					d_actor->input.vehicle_index = vehicle_index;
					d_actor->input.vehicle_passenger = FALSE;
					d_actor->input.vehicle_gunner = TRUE;
					if (is_banshee)
					{
						d_actor->state.flying = TRUE;
						d_actor->input.vehicle_driver_type = _actor_vehicle_driver_directional_flying;
						vehicle_hover(vehicle_index, FALSE);
					}
					else
					{
						d_actor->input.vehicle_driver_type = is_hover ?
							_actor_vehicle_driver_hovering_ground :
							_actor_vehicle_driver_nondirectional_ground;
					}
				}
				if (player_count > 0)
					direct_actor_toward_unit(d_unit->unit.actor_index, player_units[0]);
			}
		}

		return vehicle_index;
	}
}

/* ---------- Wave Spawning Entry Point */

struct firefight_wave_spec
{
	byte grunts;
	byte jackals;
	byte minor_elites;
	byte major_elites;
	byte invis_elites;
	byte sword_elites;
	byte hunters;
	byte ghosts;
	byte wraiths;
};

/* Exact per-round / per-wave enemy composition across 5 Rounds x 3 Waves per Set (scaled to 60% of prior counts):
 * - Round 1 Total: 12 Grunts, 9 Jackals, 6 Minor Elites, 2 Major Elites
 * - Round 2 Total: 18 Grunts, 12 Jackals, 6 Minor Elites, 4 Major Elites, 1 Sword Elite
 * - Round 3 Total: 18 Grunts, 15 Jackals, 6 Minor Elites, 5 Major Elites, 3 Invis Elites, 1 Sword Elite
 * - Round 4 Total: 15 Grunts, 9 Jackals, 6 Minor Elites, 4 Major Elites, 2 Invis Elites, 1 Sword Elite, 3 Hunters, 3 Ghosts
 * - Round 5 Total: 15 Grunts, 9 Jackals, 6 Minor Elites, 5 Major Elites, 3 Invis Elites, 1 Sword Elite, 3 Hunters, 3 Ghosts, 2 Wraiths
 */
static struct firefight_wave_spec const k_firefight_wave_specs[5][3] =
{
	/* Round 1 */
	{
		{ 4, 3, 2, 0, 0, 0, 0, 0, 0 },
		{ 4, 3, 2, 1, 0, 0, 0, 0, 0 },
		{ 4, 3, 2, 1, 0, 0, 0, 0, 0 }
	},
	/* Round 2 */
	{
		{ 6, 4, 2, 1, 0, 0, 0, 0, 0 },
		{ 6, 4, 2, 1, 0, 0, 0, 0, 0 },
		{ 6, 4, 2, 2, 0, 1, 0, 0, 0 }
	},
	/* Round 3 */
	{
		{ 6, 5, 2, 1, 1, 0, 0, 0, 0 },
		{ 6, 5, 2, 2, 1, 0, 0, 0, 0 },
		{ 6, 5, 2, 2, 1, 1, 0, 0, 0 }
	},
	/* Round 4 */
	{
		{ 5, 3, 2, 1, 0, 0, 1, 1, 0 },
		{ 5, 3, 2, 1, 1, 0, 1, 1, 0 },
		{ 5, 3, 2, 2, 1, 1, 1, 1, 0 }
	},
	/* Round 5 */
	{
		{ 5, 3, 2, 1, 1, 0, 1, 1, 0 },
		{ 5, 3, 2, 2, 1, 0, 1, 1, 1 },
		{ 5, 3, 2, 2, 1, 1, 1, 1, 1 }
	}
};

static short count_active_session_players(void)
{
	struct data_iterator iter;
	struct player_datum *player;
	short total = 0;

	if (!player_data)
		return 1;
	data_iterator_new(&iter, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iter)) != NULL)
	{
		if (!player->quit_out_of_game)
			total++;
	}
	return MAX(total, (short)1);
}

static short scale_enemy_count(byte base_count, real combined_mult)
{
	short scaled;

	if (base_count == 0)
		return 0;
	scaled = (short)((real)base_count * combined_mult + 0.5f);
	return MAX(scaled, (short)1);
}

static void append_wave_subtypes(
	byte *out_list,
	short *io_count,
	short max_cap,
	byte subtype,
	short count)
{
	short i;

	for (i = 0; i < count && *io_count < max_cap; i++)
	{
		out_list[(*io_count)++] = subtype;
	}
}

boolean firefight_wave_will_have_heavy_or_boss(
	short set_num,
	short round_num,
	short wave_num)
{
	struct game_variant_options const *opts = game_variant_options_get();
	byte boss_mode = opts ? opts->firefight_boss_wave_mode : _firefight_boss_wave_5_only;

	(void)set_num;
	if (boss_mode == _firefight_boss_rush)
		return TRUE;
	if (boss_mode == _firefight_boss_every_3rd)
		return (wave_num == FIREFIGHT_WAVES_PER_ROUND);
	return (round_num >= 4 && wave_num == FIREFIGHT_WAVES_PER_ROUND);
}

short firefight_spawn_wave(
	short set_num,
	short round_num,
	short wave_num,
	boolean is_bonus)
{
	struct game_engine_firefight_variant const *ff = &global_variant.game_engine_variant.firefight;
	struct game_variant_options const *opts = game_variant_options_get();
	real facings[FIREFIGHT_MAX_SPAWN_ZONES_PER_WAVE];
	short zone_count;
	byte wave_subtypes[256];
	short total_to_spawn = 0;
	short immediate_to_spawn;
	byte wave_faction = ff->wave_faction;
	short forced_team = NONE;
	short spawned_count = 0;
	boolean is_boss_wave = firefight_wave_will_have_heavy_or_boss(set_num, round_num, wave_num);
	short r_idx = (short)PIN(round_num - 1, 0, 4);
	short w_idx = (short)PIN(wave_num - 1, 0, 2);
	struct firefight_wave_spec const *spec = &k_firefight_wave_specs[r_idx][w_idx];
	short active_players = count_active_session_players();
	short extra_players = (short)MAX(active_players - 1, 0);
	short scale_pct = firefight_server_player_scale_percent_get();
	real player_mult = 1.0f + (real)extra_players * ((real)scale_pct / 100.0f);
	real wave_size_mult = 1.0f;
	real combined_mult;
	short i;

	firefight_prune_dead_tracked_enemies();

	if (opts)
	{
		switch (opts->firefight_wave_size_scale)
		{
		case _firefight_wave_size_50:  wave_size_mult = 0.5f; break;
		case _firefight_wave_size_150: wave_size_mult = 1.5f; break;
		case _firefight_wave_size_200: wave_size_mult = 2.0f; break;
		default:                       wave_size_mult = 1.0f; break;
		}
	}
	combined_mult = player_mult * wave_size_mult;

	if (is_bonus)
	{
		byte b_style = ff_state.active_bonus_style;
		if (b_style == _ff_bonus_style_sniper_pinata)
		{
			append_wave_subtypes(wave_subtypes, &total_to_spawn, (short)NUMBEROF(wave_subtypes),
				_ff_sub_jackal, scale_enemy_count(10, combined_mult));
			wave_faction = _firefight_faction_covenant;
		}
		else if (b_style == _ff_bonus_style_flood_frenzy)
		{
			append_wave_subtypes(wave_subtypes, &total_to_spawn, (short)NUMBEROF(wave_subtypes),
				_ff_sub_grunt, scale_enemy_count(6, combined_mult));
			append_wave_subtypes(wave_subtypes, &total_to_spawn, (short)NUMBEROF(wave_subtypes),
				_ff_sub_jackal, scale_enemy_count(4, combined_mult));
			wave_faction = _firefight_faction_flood;
		}
		else if (b_style == _ff_bonus_style_zealot_duel)
		{
			append_wave_subtypes(wave_subtypes, &total_to_spawn, (short)NUMBEROF(wave_subtypes),
				_ff_sub_elite_zealot, scale_enemy_count(5, combined_mult));
			wave_faction = _firefight_faction_covenant;
		}
		else if (b_style == _ff_bonus_style_banshee_swarm || b_style == _ff_bonus_style_vehicle_stampede)
		{
			append_wave_subtypes(wave_subtypes, &total_to_spawn, (short)NUMBEROF(wave_subtypes),
				_ff_sub_elite_major, scale_enemy_count(6, combined_mult));
			append_wave_subtypes(wave_subtypes, &total_to_spawn, (short)NUMBEROF(wave_subtypes),
				_ff_sub_grunt, scale_enemy_count(6, combined_mult));
		}
		else
		{
			append_wave_subtypes(wave_subtypes, &total_to_spawn, (short)NUMBEROF(wave_subtypes),
				_ff_sub_grunt, scale_enemy_count(10, combined_mult));
		}
	}
	else
	{
		append_wave_subtypes(wave_subtypes, &total_to_spawn, (short)NUMBEROF(wave_subtypes),
			_ff_sub_grunt, scale_enemy_count(spec->grunts, combined_mult));
		append_wave_subtypes(wave_subtypes, &total_to_spawn, (short)NUMBEROF(wave_subtypes),
			_ff_sub_jackal, scale_enemy_count(spec->jackals, combined_mult));
		append_wave_subtypes(wave_subtypes, &total_to_spawn, (short)NUMBEROF(wave_subtypes),
			_ff_sub_elite_minor, scale_enemy_count(spec->minor_elites, combined_mult));
		append_wave_subtypes(wave_subtypes, &total_to_spawn, (short)NUMBEROF(wave_subtypes),
			_ff_sub_elite_major, scale_enemy_count(spec->major_elites, combined_mult));
		append_wave_subtypes(wave_subtypes, &total_to_spawn, (short)NUMBEROF(wave_subtypes),
			_ff_sub_elite_stealth, scale_enemy_count(spec->invis_elites, combined_mult));
		append_wave_subtypes(wave_subtypes, &total_to_spawn, (short)NUMBEROF(wave_subtypes),
			_ff_sub_elite_zealot, scale_enemy_count(spec->sword_elites, combined_mult));
		append_wave_subtypes(wave_subtypes, &total_to_spawn, (short)NUMBEROF(wave_subtypes),
			_ff_sub_hunter, scale_enemy_count(spec->hunters, combined_mult));
		if (ff_state.active_wave_twist == _ff_twist_champion_squad && total_to_spawn + 2 <= (short)NUMBEROF(wave_subtypes))
		{
			append_wave_subtypes(wave_subtypes, &total_to_spawn, (short)NUMBEROF(wave_subtypes), _ff_sub_elite_zealot, 1);
			append_wave_subtypes(wave_subtypes, &total_to_spawn, (short)NUMBEROF(wave_subtypes), _ff_sub_hunter, 1);
		}
		if (is_boss_wave && spec->hunters == 0 && spec->sword_elites == 0 && total_to_spawn < (short)NUMBEROF(wave_subtypes))
		{
			append_wave_subtypes(wave_subtypes, &total_to_spawn, (short)NUMBEROF(wave_subtypes),
				(spawner_rand() & 1UL) ? _ff_sub_hunter : _ff_sub_elite_zealot, 1);
		}
	}

	{
		short available_slots = (short)MAX(0, FIREFIGHT_SAFE_ACTIVE_ACTOR_CAP - ff_state.enemies_alive);
		immediate_to_spawn = MIN(total_to_spawn, available_slots);
		g_queued_reinforcement_enemies = (short)MAX(0, total_to_spawn - immediate_to_spawn);
		g_queued_reinforcement_faction = wave_faction;
		for (i = 0; i < g_queued_reinforcement_enemies; i++)
		{
			g_queued_reinforcement_subtypes[i] = wave_subtypes[immediate_to_spawn + i];
		}
		ff_state.enemies_queued = g_queued_reinforcement_enemies;
	}

	zone_count = select_wave_spawn_zones(
		ff_state.wave_spawn_zones,
		facings,
		(wave_num == 1 && !is_bonus) ? 2 : FIREFIGHT_MAX_SPAWN_ZONES_PER_WAVE,
		round_num,
		wave_num,
		is_bonus,
		is_boss_wave);
	ff_state.wave_spawn_zone_count = zone_count;
	for (i = 0; i < zone_count && i < FIREFIGHT_MAX_SPAWN_ZONES_PER_WAVE; i++)
		g_active_wave_facings[i] = facings[i];
	if (zone_count == 0)
		return 0;

	if (!opts || opts->firefight_faction_diplomacy == _firefight_diplomacy_allied_against_players)
	{
		forced_team = (wave_faction == _firefight_faction_unsc_humans) ?
			_game_team_human : _game_team_covenant;
	}

	/* Teleport / Orbital Insertion Beacon effects & Real 3D Flying Dropship on wave spawn zones */
	{
		boolean dropship_spawned = FALSE;
		short dropship_squad_count = 0;

		g_dropship_squad_subtype_count = 0;
		if (!is_bonus && (!opts || opts->firefight_dropship_mode != _firefight_dropship_off))
		{
			byte d_mode = opts ? opts->firefight_dropship_mode : _firefight_dropship_auto;
			if (d_mode == _firefight_dropship_frequent ||
				(d_mode == _firefight_dropship_boss_only && is_boss_wave) ||
				(d_mode == _firefight_dropship_auto))
			{
				short z_idx;
				short zone0_share = (short)((immediate_to_spawn + zone_count - 1) / zone_count);
				dropship_squad_count = PIN(zone0_share, 3, 8);

				dropship_spawned = start_dropship_insertion(
					wave_faction == _firefight_faction_unsc_humans,
					&ff_state.wave_spawn_zones[0],
					facings[0],
					wave_faction,
					is_boss_wave,
					dropship_squad_count,
					forced_team);
				if (!dropship_spawned)
					dropship_squad_count = 0;

				for (z_idx = 1; z_idx < zone_count; z_idx++)
				{
					spawn_insertion_beacon_effect(
						&ff_state.wave_spawn_zones[z_idx],
						NONE,
						wave_faction,
						is_boss_wave);
				}
			}
		}

		for (i = 0; i < immediate_to_spawn; i++)
		{
			short z = (short)(i % zone_count);
			byte subtype = wave_subtypes[i];
			boolean is_heavy_unit = (subtype == _ff_sub_hunter || subtype == _ff_sub_elite_zealot);
			long unit_index;

			/* Hold zone 0's squad onboard the approaching 3D dropship for Phase 2 unload */
			if (dropship_spawned && z == 0 && dropship_squad_count > 0)
			{
				if (g_dropship_squad_subtype_count < (short)NUMBEROF(g_dropship_squad_subtypes))
					g_dropship_squad_subtypes[g_dropship_squad_subtype_count++] = subtype;
				dropship_squad_count--;
				spawned_count++;
				continue;
			}

			unit_index = spawn_subtype_actor_at(
				subtype,
				wave_faction,
				&ff_state.wave_spawn_zones[z],
				facings[z],
				forced_team,
				TRUE);
			if (unit_index != NONE)
			{
				if (i < zone_count && (!opts || opts->firefight_dropship_mode != _firefight_dropship_off))
				{
					real_point3d unit_pos;
					object_get_origin(unit_index, &unit_pos);
					spawn_insertion_beacon_effect(&unit_pos, unit_index, wave_faction, is_heavy_unit);
				}
				spawned_count++;
			}
		}

		/* Spawn Round-Scheduled or Marker-Scheduled Enemy Vehicles:
		 * - Default stock maps without custom Firefight Spawn markers keep normal Round 4/5 vehicle spawns.
		 * - Custom maps OR any map with placed Firefight Spawn markers only spawn enemy vehicles at approved
		 *   vehicle spawn points (AI + VEHICLES, ENEMY VEHICLE, ENEMY GHOST, ENEMY HEAVY VEH) matching the round/wave! */
		if (!is_bonus && zone_count > 0)
		{
			short enemy_team = forced_team != NONE ? forced_team : _game_team_covenant;
			boolean require_approved_veh_markers = (map_has_any_custom_ff_spawns() || !is_default_stock_map());
			short v;

			if (require_approved_veh_markers)
			{
				real_point3d veh_pts[32];
				real veh_facings[32];
				int veh_types[32];
				unsigned long ghost_mask =
					(1UL << FF_SPAWN_TYPE_AI_AND_VEHICLES) |
					(1UL << FF_SPAWN_TYPE_ENEMY_VEHICLE) |
					(1UL << FF_SPAWN_TYPE_ENEMY_GHOST);
				unsigned long wraith_mask =
					(1UL << FF_SPAWN_TYPE_AI_AND_VEHICLES) |
					(1UL << FF_SPAWN_TYPE_ENEMY_VEHICLE) |
					(1UL << FF_SPAWN_TYPE_ENEMY_HEAVY_VEH);
				short ghost_pad_count = collect_matching_custom_ff_spawns(
					ghost_mask, round_num, wave_num, is_bonus, is_boss_wave, FALSE,
					veh_pts, veh_facings, veh_types, 32);
				short ghosts_to_spawn = spec->ghosts;

				if (ghost_pad_count > 0)
				{
					if (ghosts_to_spawn == 0)
					{
						short dedicated_ghosts = 0;
						for (v = 0; v < ghost_pad_count; v++)
						{
							if (veh_types[v] == FF_SPAWN_TYPE_ENEMY_GHOST ||
								veh_types[v] == FF_SPAWN_TYPE_ENEMY_VEHICLE)
							{
								dedicated_ghosts++;
							}
						}
						ghosts_to_spawn = MIN(dedicated_ghosts, (short)2);
					}
					for (v = 0; v < ghosts_to_spawn; v++)
					{
						short p_idx = (short)((v + (short)spawner_rand()) % ghost_pad_count);
						if (spawn_specific_enemy_vehicle_at(
							FALSE,
							&veh_pts[p_idx],
							veh_facings[p_idx],
							enemy_team,
							v == 0 || ghost_pad_count > 1) != NONE)
						{
							spawned_count++;
						}
					}
				}

				{
					short wraith_pad_count = collect_matching_custom_ff_spawns(
						wraith_mask, round_num, wave_num, is_bonus, is_boss_wave, FALSE,
						veh_pts, veh_facings, veh_types, 32);
					short wraiths_to_spawn = spec->wraiths;

					if (wraith_pad_count > 0)
					{
						if (wraiths_to_spawn == 0)
						{
							short dedicated_heavy = 0;
							for (v = 0; v < wraith_pad_count; v++)
							{
								if (veh_types[v] == FF_SPAWN_TYPE_ENEMY_HEAVY_VEH)
									dedicated_heavy++;
							}
							wraiths_to_spawn = MIN(dedicated_heavy, (short)1);
						}
						for (v = 0; v < wraiths_to_spawn; v++)
						{
							short p_idx = (short)((v + (short)spawner_rand()) % wraith_pad_count);
							if (spawn_specific_enemy_vehicle_at(
								TRUE,
								&veh_pts[p_idx],
								veh_facings[p_idx],
								enemy_team,
								v == 0 || wraith_pad_count > 1) != NONE)
							{
								spawned_count++;
							}
						}
					}
				}
			}
			else
			{
				for (v = 0; v < spec->ghosts; v++)
				{
					short z = (short)((zone_count - 1 - (v % zone_count) + zone_count) % zone_count);
					if (spawn_specific_enemy_vehicle_at(
						FALSE,
						&ff_state.wave_spawn_zones[z],
						facings[z],
						enemy_team,
						FALSE) != NONE)
					{
						spawned_count++;
					}
				}
				for (v = 0; v < spec->wraiths; v++)
				{
					short z = (short)(v % zone_count);
					if (spawn_specific_enemy_vehicle_at(
						TRUE,
						&ff_state.wave_spawn_zones[z],
						facings[z],
						enemy_team,
						FALSE) != NONE)
					{
						spawned_count++;
					}
				}
			}
		}
		else if (is_bonus && zone_count > 0)
		{
			short enemy_team = forced_team != NONE ? forced_team : _game_team_covenant;
			byte b_style = ff_state.active_bonus_style;
			if (b_style == _ff_bonus_style_banshee_swarm)
			{
				short v;
				long b_tag = tag_loaded(VEHICLE_DEFINITION_TAG, "vehicles\\banshee\\banshee");
				if (b_tag == NONE) b_tag = tag_loaded(VEHICLE_DEFINITION_TAG, "vehicles\\banshee\\banshee_mp");
				if (b_tag != NONE)
				{
					byte saved_drop = global_variant.game_engine_variant.firefight.vehicle_drops_enabled;
					global_variant.game_engine_variant.firefight.vehicle_drops_enabled = 3;
					for (v = 0; v < 3; v++)
					{
						short z = (short)(v % zone_count);
						if (spawn_boss_vehicle_at(&ff_state.wave_spawn_zones[z], facings[z], NONE, enemy_team, FALSE) != NONE)
							spawned_count++;
					}
					global_variant.game_engine_variant.firefight.vehicle_drops_enabled = saved_drop;
				}
			}
			else if (b_style == _ff_bonus_style_vehicle_stampede)
			{
				short v;
				for (v = 0; v < 2; v++)
				{
					short z = (short)(v % zone_count);
					if (spawn_specific_enemy_vehicle_at(FALSE, &ff_state.wave_spawn_zones[z], facings[z], enemy_team, FALSE) != NONE)
						spawned_count++;
				}
				if (spawn_specific_enemy_vehicle_at(TRUE, &ff_state.wave_spawn_zones[0], facings[0], enemy_team, FALSE) != NONE)
					spawned_count++;
			}
		}
	}

	return (short)(spawned_count + g_queued_reinforcement_enemies);
}

/* ---------- Safe Player Ammo & Heavy Ordnance Drops (Feature 5) */

static void snap_resupply_point_to_ground(real_point3d *pt)
{
	struct collision_result coll;
	real_point3d ray_start;
	real_vector3d ray_down = { 0.0f, 0.0f, -6.0f };

	if (!pt)
		return;
	ray_start = *pt;
	ray_start.z += 1.2f;
	if (collision_test_vector(FF_WORLD_COLLISION_FLAGS, &ray_start, &ray_down, NONE, &coll))
	{
		pt->x = coll.point.x;
		pt->y = coll.point.y;
		pt->z = coll.point.z + 0.25f;
	}
	else
	{
		pt->z += 0.30f;
	}
}

static boolean point_is_safe_from_enemy_zones(real_point3d const *pt, real min_distance)
{
	short z;

	if (!pt)
		return FALSE;
	for (z = 0; z < ff_state.wave_spawn_zone_count && z < FIREFIGHT_MAX_SPAWN_ZONES_PER_WAVE; z++)
	{
		if (distance3d(pt, &ff_state.wave_spawn_zones[z]) < min_distance)
			return FALSE;
	}
	return TRUE;
}

static void calculate_safe_player_resupply_point(
	real_point3d const *player_pos,
	long player_unit_index,
	real_point3d *out_drop_center)
{
	static real const candidate_distances[] = { 6.0f, 7.5f, 5.0f, 9.0f };
	static real const candidate_angle_offsets[] = {
		0.0f, 0.5235988f, -0.5235988f, 1.0471976f, -1.0471976f,
		1.5707963f, -1.5707963f, 3.1415927f
	};
	struct unit_datum *u = player_unit_index != NONE ?
		(struct unit_datum *)object_try_and_get_and_verify_type(player_unit_index, _object_mask_unit) : NULL;
	real base_angle = 0.0f;
	short d_idx, a_idx;

	if (!player_pos || !out_drop_center)
		return;

	if (u && (u->object.forward.i != 0.0f || u->object.forward.j != 0.0f))
		base_angle = (real)atan2(u->object.forward.j, u->object.forward.i);

	/* Pass 1: 5.0 to 9.0 world units in front/around player, inside BSP, and >= 20u from enemy spawn zones */
	for (d_idx = 0; d_idx < (short)NUMBEROF(candidate_distances); d_idx++)
	{
		real dist = candidate_distances[d_idx];
		for (a_idx = 0; a_idx < (short)NUMBEROF(candidate_angle_offsets); a_idx++)
		{
			real ang = base_angle + candidate_angle_offsets[a_idx];
			real_point3d candidate = *player_pos;

			candidate.x += (real)cos(ang) * dist;
			candidate.y += (real)sin(ang) * dist;
			snap_resupply_point_to_ground(&candidate);
			if (point_is_in_valid_bsp(&candidate) && point_is_safe_from_enemy_zones(&candidate, 20.0f))
			{
				*out_drop_center = candidate;
				return;
			}
		}
	}

	/* Pass 2: 5.0 to 9.0 world units in front/around player, inside BSP */
	for (d_idx = 0; d_idx < (short)NUMBEROF(candidate_distances); d_idx++)
	{
		real dist = candidate_distances[d_idx];
		for (a_idx = 0; a_idx < (short)NUMBEROF(candidate_angle_offsets); a_idx++)
		{
			real ang = base_angle + candidate_angle_offsets[a_idx];
			real_point3d candidate = *player_pos;

			candidate.x += (real)cos(ang) * dist;
			candidate.y += (real)sin(ang) * dist;
			snap_resupply_point_to_ground(&candidate);
			if (point_is_in_valid_bsp(&candidate))
			{
				*out_drop_center = candidate;
				return;
			}
		}
	}

	*out_drop_center = *player_pos;
	out_drop_center->z += 0.35f;
}

static long spawn_protected_resupply_item(long tag_index, real_point3d const *center, real offset_x, real offset_y)
{
	struct object_placement_data placement;
	long obj_index;

	if (tag_index == NONE || !center)
		return NONE;

	object_placement_data_new(&placement, tag_index, NONE);
	placement.position = *center;
	placement.position.x += offset_x;
	placement.position.y += offset_y;
	snap_resupply_point_to_ground(&placement.position);
	if (!point_is_in_valid_bsp(&placement.position))
		placement.position = *center;

	obj_index = object_new(&placement);
	if (obj_index != NONE)
	{
		struct object_datum *obj = object_try_and_get(obj_index);
		if (obj)
			SET_FLAG(obj->object.flags, _object_cannot_be_garbage_bit, TRUE);
	}
	return obj_index;
}

static long find_loaded_tag_by_substring(unsigned long group_tag, char const *exact_path, char const *sub1, char const *sub2)
{
	struct tag_iterator iter;
	long idx;

	if (exact_path)
	{
		idx = tag_loaded(group_tag, exact_path);
		if (idx != NONE)
			return idx;
	}

	tag_iterator_new(&iter, group_tag);
	while ((idx = tag_iterator_next(&iter)) != NONE)
	{
		char const *raw_name = tag_get_name(idx);
		char lower[256];

		if (!raw_name)
			continue;
		lowercase_copy(raw_name, lower, sizeof(lower));
		if (sub1 && !strstr(lower, sub1))
			continue;
		if (sub2 && !strstr(lower, sub2))
			continue;
		return idx;
	}
	return NONE;
}

void firefight_spawn_ordnance_drop(boolean heavy_anti_armor)
{
	real_point3d player_positions[16];
	long player_units[16];
	short player_count = get_living_player_positions(player_positions, player_units, 16);
	short total_players = count_active_session_players();
	short round_num = (short)MAX(1, ff_state.current_round);
	real_point3d drop_center;
	long pistol_weap, pistol_ammo;
	long ar_weap, ar_ammo;
	long shotgun_weap, shotgun_ammo;
	long sniper_weap, sniper_ammo;
	long rocket_weap;
	short i, p;

	if (player_count == 0)
	{
		real fallback_facing = 0.0f;
		/* At tick 0 before players spawn their initial biped, wait for tick 5 resupply */
		if (ff_state.session_elapsed_ticks < 2)
			return;
		if (!firefight_select_player_spawn_point(0, &player_positions[0], &fallback_facing))
			return;
		player_units[0] = NONE;
		player_count = 1;
	}

	if (ff_power_weapon_tag_count == 0 && ff_standard_weapon_tag_count == 0)
		scan_ordnance_weapon_and_equipment_tags();

	pistol_weap = find_loaded_tag_by_substring(WEAPON_DEFINITION_TAG, "weapons\\pistol\\pistol", "pistol", NULL);
	pistol_ammo = find_loaded_tag_by_substring(EQUIPMENT_DEFINITION_TAG, "powerups\\pistol ammo\\pistol ammo", "pistol", "ammo");
	ar_weap = find_loaded_tag_by_substring(WEAPON_DEFINITION_TAG, "weapons\\assault rifle\\assault rifle", "assault rifle", NULL);
	ar_ammo = find_loaded_tag_by_substring(EQUIPMENT_DEFINITION_TAG, "powerups\\assault rifle ammo\\assault rifle ammo", "assault rifle", "ammo");
	shotgun_weap = find_loaded_tag_by_substring(WEAPON_DEFINITION_TAG, "weapons\\shotgun\\shotgun", "shotgun", NULL);
	shotgun_ammo = find_loaded_tag_by_substring(EQUIPMENT_DEFINITION_TAG, "powerups\\shotgun ammo\\shotgun ammo", "shotgun", "ammo");
	sniper_weap = find_loaded_tag_by_substring(WEAPON_DEFINITION_TAG, "weapons\\sniper rifle\\sniper rifle", "sniper rifle", NULL);
	sniper_ammo = find_loaded_tag_by_substring(EQUIPMENT_DEFINITION_TAG, "powerups\\sniper rifle ammo\\sniper rifle ammo", "sniper", "ammo");
	rocket_weap = find_loaded_tag_by_substring(WEAPON_DEFINITION_TAG, "weapons\\rocket launcher\\rocket launcher", "rocket launcher", NULL);

	/* Directly refill all living players' reserve ammunition (except rocket launchers), grenades, and health on resupply */
	for (i = 0; i < player_count; i++)
	{
		struct unit_datum *u = player_units[i] != NONE ?
			(struct unit_datum *)object_try_and_get_and_verify_type(player_units[i], _object_mask_unit) : NULL;
		short slot;

		if (!u)
			continue;
		if (u->object.body_vitality < 1.0f)
			u->object.body_vitality = 1.0f;
		if (u->unit.grenade_counts[_unit_grenade_human_fragmentation] < 4)
			u->unit.grenade_counts[_unit_grenade_human_fragmentation] =
				(signed char)MIN(4, u->unit.grenade_counts[_unit_grenade_human_fragmentation] + 2);
		if (u->unit.grenade_counts[_unit_grenade_covenant_plasma] < 4)
			u->unit.grenade_counts[_unit_grenade_covenant_plasma] =
				(signed char)MIN(4, u->unit.grenade_counts[_unit_grenade_covenant_plasma] + 2);

		for (slot = 0; slot < 4; slot++)
		{
			long weap_idx = u->unit.weapon_object_indices[slot];
			struct weapon_datum *weap;
			struct weapon_definition *weap_def;
			short m;

			if (weap_idx == NONE)
				continue;
			weap = (struct weapon_datum *)object_try_and_get_and_verify_type(weap_idx, _object_mask_weapon);
			if (!weap || weap->definition_index == rocket_weap)
				continue;
			weap->weapon.age = 0.0f;
			weap_def = weapon_definition_get(weap->definition_index);
			if (!weap_def)
				continue;
			for (m = 0; m < weap_def->weapon.magazines.count && m < 2; m++)
			{
				struct weapon_magazine_definition *mag_def = TAG_BLOCK_GET_ELEMENT(
					&weap_def->weapon.magazines, m, struct weapon_magazine_definition);
				if (mag_def && mag_def->rounds_total_maximum > 0)
					weap->weapon.magazines[m].rounds_total = mag_def->rounds_total_maximum;
			}
		}
	}

	/* Use custom ORDNANCE DROP ('ffsp' type 8) pad if placed, otherwise calculate safe zone in front of player */
	{
		real_point3d ord_pads[8];
		short pad_cnt = firefight_spawner_collect_markers_by_type(FF_SPAWN_TYPE_ORDNANCE_DROP, ord_pads, NULL, 8);
		if (pad_cnt > 0)
			drop_center = ord_pads[spawner_rand() % (unsigned long)pad_cnt];
		else
			calculate_safe_player_resupply_point(&player_positions[0], player_units[0], &drop_center);
	}

	ff_state.last_ordnance_position = drop_center;
	ff_state.ordnance_navpoint_ticks = 20 * TICKS_PER_SECOND;
	ff_state.last_ordnance_is_heavy = (round_num >= 4 || heavy_anti_armor);
	spawn_insertion_beacon_effect(&drop_center, NONE, _firefight_faction_unsc_humans, ff_state.last_ordnance_is_heavy);

	/* Ordinance drops scale with player numbers:
	 * - Rounds 1-5: 1 Pistol + ammo, 1 Assault Rifle + ammo, 1 Shotgun + ammo
	 * - Rounds 3-5: + 1 Sniper Rifle + ammo
	 * - Rounds 4-5: + 1 Rocket Launcher (with no extra reserve ammo)
	 */
	for (p = 0; p < total_players; p++)
	{
		real row_y = (real)p * 1.15f;

		spawn_protected_resupply_item(pistol_weap, &drop_center, -1.6f, row_y - 0.35f);
		spawn_protected_resupply_item(pistol_ammo, &drop_center, -1.6f, row_y + 0.35f);

		spawn_protected_resupply_item(ar_weap, &drop_center, -0.8f, row_y - 0.35f);
		spawn_protected_resupply_item(ar_ammo, &drop_center, -0.8f, row_y + 0.35f);

		spawn_protected_resupply_item(shotgun_weap, &drop_center, 0.0f, row_y - 0.35f);
		spawn_protected_resupply_item(shotgun_ammo, &drop_center, 0.0f, row_y + 0.35f);

		if (round_num >= 3)
		{
			spawn_protected_resupply_item(sniper_weap, &drop_center, 0.8f, row_y - 0.35f);
			spawn_protected_resupply_item(sniper_ammo, &drop_center, 0.8f, row_y + 0.35f);
		}

		if (round_num >= 4 || heavy_anti_armor)
		{
			long r_obj = spawn_protected_resupply_item(rocket_weap, &drop_center, 1.6f, row_y - 0.35f);
			if (r_obj != NONE)
			{
				struct weapon_datum *r_weap = (struct weapon_datum *)object_try_and_get_and_verify_type(
					r_obj, _object_mask_weapon);
				if (r_weap)
				{
					r_weap->weapon.magazines[0].rounds_total = 0;
					r_weap->weapon.magazines[1].rounds_total = 0;
				}
			}
		}
	}

	firefight_announce_banner(
		(round_num >= 4 || heavy_anti_armor) ? _ff_banner_heavy_ordnance_drop : _ff_banner_ordnance_drop,
		0,
		3 * TICKS_PER_SECOND);
}

/* ---------- Friendly AI Reinforcements */

void firefight_spawn_friendly_reinforcements(short count)
{
	real_point3d player_positions[16];
	short player_count = get_living_player_positions(player_positions, NULL, 16);
	short living_friendlies = 0;
	long candidate_variants[MAX_ROSTER_VARIANTS];
	short candidate_count = 0;
	short i;

	if (count <= 0 || player_count == 0)
		return;

	for (i = 0; i < MAX_FRIENDLY_UNITS; i++)
	{
		if (g_friendly_units[i] != NONE)
		{
			struct unit_datum *u = (struct unit_datum *)object_try_and_get_and_verify_type(
				g_friendly_units[i], _object_mask_unit);
			if (u && !TEST_FLAG(u->object.damage_flags, _object_dead_bit))
				living_friendlies++;
			else
				g_friendly_units[i] = NONE;
		}
	}

	if (living_friendlies >= count)
		return;

	for (i = 0; i < g_roster_count; i++)
	{
		if (ff_state.elite_player_mode)
		{
			if (!g_roster[i].is_human_ally_or_enemy &&
				g_roster[i].faction == _firefight_faction_covenant)
			{
				candidate_variants[candidate_count++] = g_roster[i].variant_tag_index;
			}
		}
		else
		{
			if (g_roster[i].is_human_ally_or_enemy)
				candidate_variants[candidate_count++] = g_roster[i].variant_tag_index;
		}
	}

	if (candidate_count == 0)
		return;

	for (i = living_friendlies; i < count; i++)
	{
		long variant = candidate_variants[spawner_rand() % (unsigned long)candidate_count];
		real_point3d spawn_pt = player_positions[0];
		real_point3d ally_pads[8];
		short ally_pad_cnt = firefight_spawner_collect_markers_by_type(FF_SPAWN_TYPE_ALLY_REINFORCE, ally_pads, NULL, 8);
		byte wf = global_variant.game_engine_variant.firefight.wave_faction;
		short ally_team = ff_state.elite_player_mode ? _game_team_covenant :
			((wf == _firefight_faction_unsc_humans) ? _game_team_player : _game_team_human);
		long unit_index;
		short fslot;

		if (ally_pad_cnt > 0)
			spawn_pt = ally_pads[i % ally_pad_cnt];
		unit_index = spawn_single_actor_at(variant, _ff_tier_infantry, &spawn_pt, 0.0f, ally_team, FALSE);
		if (unit_index != NONE)
		{
			for (fslot = 0; fslot < MAX_FRIENDLY_UNITS; fslot++)
			{
				if (g_friendly_units[fslot] == NONE)
				{
					g_friendly_units[fslot] = unit_index;
					if (fslot + 1 > g_friendly_unit_count)
						g_friendly_unit_count = (short)(fslot + 1);
					break;
				}
			}
		}
	}
}

/* ---------- Round-Scheduled Player Vehicle Spawning & End-of-Round Despawning (Feature 7) */

static long resolve_round_vehicle_tag(byte veh_type)
{
	static char const *const warthog_tags[] = {
		"vehicles\\warthog\\mp_warthog",
		"vehicles\\warthog\\warthog",
		"vehicles\\rwarthog\\rwarthog"
	};
	static char const *const rwarthog_tags[] = {
		"vehicles\\rwarthog\\rwarthog",
		"vehicles\\warthog\\mp_warthog",
		"vehicles\\warthog\\warthog"
	};
	static char const *const ghost_tags[] = { "vehicles\\ghost\\ghost_mp", "vehicles\\ghost\\ghost" };
	static char const *const scorpion_tags[] = {
		"vehicles\\scorpion\\scorpion_mp",
		"vehicles\\scorpion\\scorpion",
		"vehicles\\rwarthog\\rwarthog",
		"vehicles\\warthog\\mp_warthog",
		"vehicles\\warthog\\warthog"
	};
	static char const *const banshee_tags[] = { "vehicles\\banshee\\banshee_mp", "vehicles\\banshee\\banshee" };
	static char const *const wraith_tags[] = { "vehicles\\wraith\\wraith" };

	switch (veh_type)
	{
	case _ff_round_veh_warthog:        return find_loaded_vehicle_tag(warthog_tags, 3);
	case _ff_round_veh_rocket_warthog: return find_loaded_vehicle_tag(rwarthog_tags, 3);
	case _ff_round_veh_ghost:          return find_loaded_vehicle_tag(ghost_tags, 2);
	case _ff_round_veh_scorpion:       return find_loaded_vehicle_tag(scorpion_tags, 5);
	case _ff_round_veh_banshee:        return find_loaded_vehicle_tag(banshee_tags, 2);
	case _ff_round_veh_wraith:         return find_loaded_vehicle_tag(wraith_tags, 1);
	default:                           return NONE;
	}
}

void firefight_spawn_scheduled_round_vehicles(short round_num, boolean pre_boss)
{
	struct game_variant_options const *opts = game_variant_options_get();
	long vehicle_tag = NONE;
	real_point3d player_positions[16];
	long player_units[16];
	short player_count = get_living_player_positions(player_positions, player_units, 16);
	real_point3d drop_pos;
	real drop_facing = 0.0f;
	boolean has_custom_pad = FALSE;
	boolean require_approved_veh_markers = (map_has_any_custom_ff_spawns() || !is_default_stock_map());
	struct object_placement_data placement;
	long vehicle_index;
	short slot;

	if (pre_boss || !global_variant.game_engine_variant.firefight.vehicle_drops_enabled)
		return;

	if (require_approved_veh_markers)
	{
		real_point3d pad_pts[16];
		real pad_facings[16];
		int pad_types[16];
		unsigned long player_pad_mask = (1UL << FF_SPAWN_TYPE_PLAYER_VEHICLE);
		short pad_count = collect_matching_custom_ff_spawns(
			player_pad_mask, round_num, 1, FALSE, FALSE, FALSE,
			pad_pts, pad_facings, pad_types, 16);

		/* For Rounds 4 & 5, also allow general AI + VEHICLES pads if no dedicated PLAYER VEH PAD was placed */
		if (pad_count == 0 && (round_num == 4 || round_num == 5))
		{
			pad_count = collect_matching_custom_ff_spawns(
				(1UL << FF_SPAWN_TYPE_PLAYER_VEHICLE) | (1UL << FF_SPAWN_TYPE_AI_AND_VEHICLES),
				round_num, 1, FALSE, FALSE, TRUE,
				pad_pts, pad_facings, pad_types, 16);
		}

		if (pad_count <= 0)
			return;

		{
			short pick = (short)(spawner_rand() % (unsigned long)pad_count);
			drop_pos = pad_pts[pick];
			drop_facing = pad_facings[pick];
			has_custom_pad = TRUE;
		}
	}

	/* Round 1 -> firefight_round_1_vehicle; Round 2/4 (or custom pad) -> firefight_round_2_vehicle;
	   Round 3/5 -> firefight_late_vehicle */
	if (round_num == 1)
	{
		byte r1_type = opts ? opts->firefight_round_1_vehicle : _ff_round_veh_none;
		vehicle_tag = resolve_round_vehicle_tag(r1_type);
	}
	else if (round_num == 3 || round_num == 5)
	{
		byte r3_type = opts ? opts->firefight_late_vehicle : _ff_round_veh_scorpion;
		vehicle_tag = resolve_round_vehicle_tag(r3_type);
	}
	else if (round_num == 2 || round_num == 4 || has_custom_pad)
	{
		byte r2_type = opts ? opts->firefight_round_2_vehicle : _ff_round_veh_warthog;
		vehicle_tag = resolve_round_vehicle_tag(r2_type);
	}

	if (vehicle_tag == NONE)
		return;

	if (!has_custom_pad)
	{
		if (player_count == 0)
		{
			real fallback_facing = 0.0f;
			if (!firefight_select_player_spawn_point(0, &player_positions[0], &fallback_facing))
				return;
			player_units[0] = NONE;
		}

		calculate_safe_player_resupply_point(&player_positions[0], player_units[0], &drop_pos);
		drop_pos.x -= 3.5f;
		drop_pos.y += 3.0f;
	}
	project_point_to_ground(&drop_pos, 0.75f);

	object_placement_data_new(&placement, vehicle_tag, NONE);
	placement.position = drop_pos;
	if (has_custom_pad)
		vector3d_from_angle(&placement.forward, drop_facing);
	placement.owner_team_index = _game_team_player;

	vehicle_index = object_new(&placement);
	if (vehicle_index != NONE)
	{
		for (slot = 0; slot < FIREFIGHT_MAX_SET_VEHICLES; slot++)
		{
			if (ff_state.deployed_set_vehicles[slot] == NONE)
			{
				ff_state.deployed_set_vehicles[slot] = vehicle_index;
				ff_state.deployed_set_vehicle_count++;
				break;
			}
		}
		firefight_announce_banner(_ff_banner_vehicle_deployed, round_num, 3 * TICKS_PER_SECOND);
	}
}

static boolean vehicle_has_player_rider(long vehicle_index)
{
	struct data_iterator iter;
	struct player_datum *player;

	if (!player_data || vehicle_index == NONE)
		return FALSE;

	data_iterator_new(&iter, player_data);
	while ((player = data_iterator_next(&iter)) != NULL)
	{
		if (player->unit_index != NONE)
		{
			long parent = object_get_ultimate_parent(player->unit_index);
			if (parent == vehicle_index)
				return TRUE;
		}
	}

	return FALSE;
}

static void eject_all_vehicle_passengers(long vehicle_index)
{
	struct object_iterator iter;
	struct object_datum *obj;
	long riders[32];
	short rider_count = 0;
	short i;

	if (vehicle_index == NONE)
		return;

	object_iterator_new(&iter, _object_mask_unit, 0);
	while ((obj = (struct object_datum *)object_iterator_next(&iter)) != NULL && rider_count < 32)
	{
		if (iter.index != vehicle_index &&
			(obj->object.parent_object_index == vehicle_index ||
				object_get_ultimate_parent(iter.index) == vehicle_index))
		{
			riders[rider_count++] = iter.index;
		}
	}

	for (i = 0; i < rider_count; i++)
	{
		struct unit_datum *u = (struct unit_datum *)object_try_and_get_and_verify_type(riders[i], _object_mask_unit);
		if (!u)
			continue;
		if (u->unit.parent_seat_index != NONE)
			unit_exit_seat_end(riders[i]);
		if (u->object.parent_object_index != NONE)
			unit_detach_from_parent(riders[i]);
	}
}

void firefight_despawn_round_vehicles(void)
{
	short i;

	for (i = 0; i < FIREFIGHT_MAX_SET_VEHICLES; i++)
	{
		long v_idx = ff_state.deployed_set_vehicles[i];
		if (v_idx != NONE)
		{
			struct object_datum *obj = object_try_and_get_and_verify_type(v_idx, _object_mask_vehicle);
			if (obj)
			{
				eject_all_vehicle_passengers(v_idx);
				object_delete(v_idx);
			}
			ff_state.deployed_set_vehicles[i] = NONE;
		}
	}
	ff_state.deployed_set_vehicle_count = 0;
}

void firefight_despawn_set_vehicles(void)
{
	firefight_despawn_round_vehicles();
}

static boolean is_tracked_firefight_vehicle(long vehicle_index)
{
	short i;

	if (vehicle_index == NONE)
		return FALSE;
	if (ff_state.active_dropship.vehicle_index == vehicle_index ||
		g_friendly_dropship.vehicle_index == vehicle_index)
		return TRUE;
	if (firefight_is_generator_object(vehicle_index, NULL))
		return TRUE;
	for (i = 0; i < FIREFIGHT_MAX_SET_VEHICLES; i++)
	{
		if (ff_state.deployed_set_vehicles[i] == vehicle_index)
			return TRUE;
	}
	for (i = 0; i < FIREFIGHT_MAX_TRACKED_ENEMIES; i++)
	{
		long u_idx = ff_state.tracked_enemy_units[i];
		if (u_idx != NONE)
		{
			struct object_datum *u_obj = object_try_and_get(u_idx);
			if (u_obj && u_obj->object.parent_object_index == vehicle_index)
				return TRUE;
		}
	}
	for (i = 0; i < MAX_SALVAGE_VEHICLES; i++)
	{
		if (g_salvage_vehicles[i].vehicle_index == vehicle_index)
			return TRUE;
	}
	return FALSE;
}

void firefight_cleanup_natural_multiplayer_sandbox(boolean clear_weapons_and_equipment)
{
	struct scenario *scen = global_scenario_try_and_get();
	struct object_iterator iter;
	struct object_datum *obj;
	long to_delete[128];
	short delete_count = 0;
	short i;

	if (!scen || scen->type != _scenario_type_multiplayer)
		return;

	/* Delete any naturally spawned unoccupied map vehicles not tracked in Firefight's scheduled round vehicle array */
	object_iterator_new(&iter, _object_mask_vehicle, 0);
	while ((obj = (struct object_datum *)object_iterator_next(&iter)) != NULL && delete_count < 128)
	{
		long obj_index = iter.index;
		if (!is_tracked_firefight_vehicle(obj_index) &&
			!vehicle_has_player_rider(obj_index) &&
			obj->object.first_child_object_index == NONE)
		{
			to_delete[delete_count++] = obj_index;
		}
	}

	/* Clear natural ground weapons & equipment at match start (tick == 1) before Firefight ordnance drops */
	if (clear_weapons_and_equipment)
	{
		object_iterator_new(&iter, _object_mask_item, 0);
		while ((obj = (struct object_datum *)object_iterator_next(&iter)) != NULL && delete_count < 128)
		{
			if (obj->object.parent_object_index == NONE &&
				!TEST_FLAG(obj->object.flags, _object_cannot_be_garbage_bit))
			{
				to_delete[delete_count++] = iter.index;
			}
		}
	}

	for (i = 0; i < delete_count; i++)
	{
		if (object_try_and_get_and_verify_type(to_delete[i], 0xFFFFFFFFUL))
			object_delete(to_delete[i]);
	}
}

/* ---------- Per-Tick Dropship & Aggro Update */

void firefight_update_dropships_and_vehicles(void)
{
	short i;
	long now = game_time_get();

	/* Drain queued reinforcement enemies as active alive enemies fall below the safe 28-actor cap */
	if (g_queued_reinforcement_enemies > 0 &&
		ff_state.wave_spawn_zone_count > 0 &&
		ff_state.enemies_alive < FIREFIGHT_SAFE_ACTIVE_ACTOR_CAP - 2)
	{
		struct game_engine_firefight_variant const *ff = &global_variant.game_engine_variant.firefight;
		struct game_variant_options const *opts = game_variant_options_get();
		byte wave_faction = g_queued_reinforcement_faction;
		short forced_team = (!opts || opts->firefight_faction_diplomacy == _firefight_diplomacy_allied_against_players) ?
			((wave_faction == _firefight_faction_unsc_humans) ? _game_team_human : _game_team_covenant) : NONE;
		short slots = (short)MIN(g_queued_reinforcement_enemies, FIREFIGHT_SAFE_ACTIVE_ACTOR_CAP - ff_state.enemies_alive);

		for (i = 0; i < slots && g_queued_reinforcement_enemies > 0; i++)
		{
			short z = (short)((g_queued_reinforcement_enemies + i) % ff_state.wave_spawn_zone_count);
			byte subtype = g_queued_reinforcement_subtypes[0];
			short q;

			for (q = 0; q + 1 < g_queued_reinforcement_enemies; q++)
				g_queued_reinforcement_subtypes[q] = g_queued_reinforcement_subtypes[q + 1];
			g_queued_reinforcement_enemies--;

			if (spawn_subtype_actor_at(
					subtype,
					wave_faction,
					&ff_state.wave_spawn_zones[z],
					g_active_wave_facings[z],
					forced_team,
					TRUE) == NONE)
			{
				break;
			}
		}
		ff_state.enemies_queued = g_queued_reinforcement_enemies;
	}

	if (ff_state.active_dropship.phase != DROPSHIP_PHASE_NONE)
	{
		long v_idx = ff_state.active_dropship.vehicle_index;
		short elapsed = ff_state.active_dropship.elapsed_ticks;
		real angle = ff_state.active_dropship.approach_angle;
		real cos_a = cosine(angle);
		real sin_a = sine(angle);
		real_vector3d forward;
		real_vector3d up;
		real_point3d pos = ff_state.active_dropship.hover_position;

		forward.i = -cos_a;
		forward.j = -sin_a;
		forward.k = 0.0f;
		up.i = 0.0f;
		up.j = 0.0f;
		up.k = 1.0f;

		if (elapsed < 90)
		{
			/* Approach (0..90 ticks): cubic ease-out trajectory to hover_pos */
			real t = PIN((real)elapsed / 90.0f, 0.0f, 1.0f);
			real inv = 1.0f - t;
			real ease = 1.0f - (inv * inv * inv);
			real pitch_flare = 0.14f * (real)sin((double)(t * _pi));

			pos.x = ff_state.active_dropship.start_position.x +
				(ff_state.active_dropship.hover_position.x - ff_state.active_dropship.start_position.x) * ease;
			pos.y = ff_state.active_dropship.start_position.y +
				(ff_state.active_dropship.hover_position.y - ff_state.active_dropship.start_position.y) * ease;
			pos.z = ff_state.active_dropship.start_position.z +
				(ff_state.active_dropship.hover_position.z - ff_state.active_dropship.start_position.z) * ease;

			forward.k = pitch_flare;
			normalize3d(&forward);
			up.i = cos_a * pitch_flare;
			up.j = sin_a * pitch_flare;
			up.k = 1.0f;
			normalize3d(&up);

			ff_state.active_dropship.phase = DROPSHIP_PHASE_DESCENDING;
		}
		else if (elapsed < 150)
		{
			/* Hover & squad/vehicle unload (90..150 ticks) */
			pos = ff_state.active_dropship.hover_position;
			pos.z += 0.08f * (real)sin((double)(elapsed - 90) * 0.15);
			normalize3d(&forward);
			ff_state.active_dropship.phase = DROPSHIP_PHASE_HOVER_DEPLOY;

			if (!ff_state.active_dropship.payload_deployed)
			{
				long player_units[16];
				short player_count = get_living_player_positions(NULL, player_units, 16);
				real drop_facing = angle + _pi;
				real right_x = sin_a;
				real right_y = -cos_a;
				short s_idx;
				short to_unload = ff_state.active_dropship.squad_to_spawn;

				spawn_insertion_beacon_effect(
					&ff_state.active_dropship.drop_zone,
					NONE,
					ff_state.active_dropship.wave_faction,
					ff_state.active_dropship.is_boss_wave);

				for (s_idx = 0; s_idx < to_unload; s_idx++)
				{
					byte subtype = (s_idx < g_dropship_squad_subtype_count) ?
						g_dropship_squad_subtypes[s_idx] : _ff_sub_grunt;
					real side_sign = (s_idx & 1) ? 1.0f : -1.0f;
					real bay_along = ((real)(s_idx / 2) - 1.0f) * 1.4f;
					real_point3d bay_pos;
					long u_spawned;

					bay_pos.x = ff_state.active_dropship.hover_position.x +
						right_x * (side_sign * 2.1f) - cos_a * bay_along;
					bay_pos.y = ff_state.active_dropship.hover_position.y +
						right_y * (side_sign * 2.1f) - sin_a * bay_along;
					bay_pos.z = ff_state.active_dropship.drop_zone.z;
					project_point_to_ground(&bay_pos, 0.25f);

					u_spawned = spawn_subtype_actor_at(
						subtype,
						ff_state.active_dropship.wave_faction,
						&bay_pos,
						drop_facing,
						ff_state.active_dropship.forced_team,
						TRUE);
					if (u_spawned != NONE && player_count > 0)
					{
						struct unit_datum *u_dat = unit_try_and_get(u_spawned);
						if (u_dat && u_dat->unit.actor_index != NONE)
						{
							direct_actor_toward_unit(
								u_dat->unit.actor_index,
								player_units[s_idx % player_count]);
						}
					}
				}

				g_dropship_squad_subtype_count = 0;
				ff_state.active_dropship.payload_deployed = TRUE;
				ff_state.active_dropship.squad_to_spawn = 0;
			}
		}
		else
		{
			/* Departure & cleanup (150..240 ticks): accelerate along exit vector */
			real t = PIN((real)(elapsed - 150) / 90.0f, 0.0f, 1.0f);
			real ease = t * t * (3.0f - 2.0f * t);
			real climb_pitch = 0.20f * t;

			pos.x = ff_state.active_dropship.hover_position.x +
				(ff_state.active_dropship.exit_position.x - ff_state.active_dropship.hover_position.x) * ease;
			pos.y = ff_state.active_dropship.hover_position.y +
				(ff_state.active_dropship.exit_position.y - ff_state.active_dropship.hover_position.y) * ease;
			pos.z = ff_state.active_dropship.hover_position.z +
				(ff_state.active_dropship.exit_position.z - ff_state.active_dropship.hover_position.z) * ease;

			forward.k = climb_pitch;
			normalize3d(&forward);
			up.i = cos_a * climb_pitch;
			up.j = sin_a * climb_pitch;
			up.k = 1.0f;
			normalize3d(&up);

			ff_state.active_dropship.phase = DROPSHIP_PHASE_ASCENDING;
		}

		if (v_idx != NONE)
		{
			struct object_datum *v_obj = object_try_and_get_and_verify_type(v_idx, _object_mask_vehicle);
			if (v_obj)
			{
				object_set_position(v_idx, &pos, &forward, &up);
				vehicle_hover(v_idx, TRUE);
				SET_FLAG(v_obj->object.flags, _object_no_collisions_bit, TRUE);
				SET_FLAG(v_obj->object.flags, _object_at_rest_bit, TRUE);
			}
			else
			{
				ff_state.active_dropship.vehicle_index = NONE;
				if (!ff_state.active_dropship.payload_deployed && ff_state.active_dropship.squad_to_spawn > 0)
				{
					short s_idx;
					for (s_idx = 0; s_idx < ff_state.active_dropship.squad_to_spawn &&
						g_queued_reinforcement_enemies < (short)NUMBEROF(g_queued_reinforcement_subtypes); s_idx++)
					{
						g_queued_reinforcement_subtypes[g_queued_reinforcement_enemies++] =
							(s_idx < g_dropship_squad_subtype_count) ? g_dropship_squad_subtypes[s_idx] : _ff_sub_grunt;
					}
					g_dropship_squad_subtype_count = 0;
					ff_state.enemies_queued = g_queued_reinforcement_enemies;
					ff_state.active_dropship.payload_deployed = TRUE;
					ff_state.active_dropship.squad_to_spawn = 0;
				}
				ff_state.active_dropship.phase = DROPSHIP_PHASE_NONE;
				return;
			}
		}

		ff_state.active_dropship.elapsed_ticks++;
		if (ff_state.active_dropship.timer_ticks > 0)
			ff_state.active_dropship.timer_ticks--;

		if (ff_state.active_dropship.elapsed_ticks >= 240)
		{
			if (ff_state.active_dropship.vehicle_index != NONE)
			{
				object_delete(ff_state.active_dropship.vehicle_index);
				ff_state.active_dropship.vehicle_index = NONE;
			}
			ff_state.active_dropship.phase = DROPSHIP_PHASE_NONE;
			ff_state.active_dropship.payload_deployed = TRUE;
			ff_state.active_dropship.squad_to_spawn = 0;
		}
	}

	/* Friendly ODST Pelican Dropship flight update */
	if (g_friendly_dropship.phase != DROPSHIP_PHASE_NONE)
	{
		long fv_idx = g_friendly_dropship.vehicle_index;
		short felapsed = g_friendly_dropship.elapsed_ticks;
		real fangle = g_friendly_dropship.approach_angle;
		real fcos = cosine(fangle);
		real fsin = sine(fangle);
		real_vector3d fforward = { -fcos, -fsin, 0.0f };
		real_vector3d fup = { 0.0f, 0.0f, 1.0f };
		real_point3d fpos = g_friendly_dropship.hover_position;

		if (felapsed < 90)
		{
			real t = PIN((real)felapsed / 90.0f, 0.0f, 1.0f);
			real inv = 1.0f - t;
			real ease = 1.0f - (inv * inv * inv);
			fpos.x = g_friendly_dropship.start_position.x + (g_friendly_dropship.hover_position.x - g_friendly_dropship.start_position.x) * ease;
			fpos.y = g_friendly_dropship.start_position.y + (g_friendly_dropship.hover_position.y - g_friendly_dropship.start_position.y) * ease;
			fpos.z = g_friendly_dropship.start_position.z + (g_friendly_dropship.hover_position.z - g_friendly_dropship.start_position.z) * ease;
			g_friendly_dropship.phase = DROPSHIP_PHASE_DESCENDING;
		}
		else if (felapsed < 150)
		{
			g_friendly_dropship.phase = DROPSHIP_PHASE_HOVER_DEPLOY;
			if (!g_friendly_dropship.payload_deployed)
			{
				short s_idx, fslot;
				real_point3d bay_base = g_friendly_dropship.drop_zone;
				for (s_idx = 0; s_idx < g_friendly_dropship.squad_to_spawn; s_idx++)
				{
					real_point3d bay_pos = bay_base;
					byte subtype = (s_idx == 0) ? _ff_sub_elite_major : _ff_sub_jackal;
					long u_spawned;
					bay_pos.x += (real)(s_idx - 1) * 1.6f;
					project_point_to_ground(&bay_pos, 0.25f);
					u_spawned = spawn_subtype_actor_at(
						subtype,
						_firefight_faction_unsc_humans,
						&bay_pos,
						fangle + _pi,
						g_friendly_dropship.forced_team,
						FALSE);
					if (u_spawned != NONE)
					{
						struct unit_datum *fu = unit_try_and_get(u_spawned);
						if (fu && fu->unit.actor_index != NONE)
						{
							long nearest_enemy = NONE;
							real best_d_sq = 999999.0f;
							short ei;
							for (ei = 0; ei < FIREFIGHT_MAX_TRACKED_ENEMIES; ei++)
							{
								long e_idx = ff_state.tracked_enemy_units[ei];
								struct unit_datum *eu;
								real_point3d epos;
								real d_sq;
								if (e_idx == NONE)
									continue;
								eu = unit_try_and_get(e_idx);
								if (!eu || TEST_FLAG(eu->object.damage_flags, _object_dead_bit))
									continue;
								object_get_origin(e_idx, &epos);
								d_sq = distance_squared3d(&bay_pos, &epos);
								if (d_sq < best_d_sq)
								{
									best_d_sq = d_sq;
									nearest_enemy = e_idx;
								}
							}
							if (nearest_enemy != NONE)
								direct_actor_toward_unit(fu->unit.actor_index, nearest_enemy);
						}
						for (fslot = 0; fslot < MAX_FRIENDLY_UNITS; fslot++)
						{
							if (g_friendly_units[fslot] != NONE)
							{
								struct unit_datum *existing_fu = unit_try_and_get(g_friendly_units[fslot]);
								if (!existing_fu || TEST_FLAG(existing_fu->object.damage_flags, _object_dead_bit))
									g_friendly_units[fslot] = NONE;
							}
						}
						for (fslot = 0; fslot < MAX_FRIENDLY_UNITS; fslot++)
						{
							if (g_friendly_units[fslot] == NONE)
							{
								g_friendly_units[fslot] = u_spawned;
								if (fslot + 1 > g_friendly_unit_count)
									g_friendly_unit_count = (short)(fslot + 1);
								break;
							}
						}
					}
				}
				g_friendly_dropship.payload_deployed = TRUE;
				g_friendly_dropship.squad_to_spawn = 0;
			}
		}
		else
		{
			real t = PIN((real)(felapsed - 150) / 90.0f, 0.0f, 1.0f);
			real ease = t * t * (3.0f - 2.0f * t);
			fpos.x = g_friendly_dropship.hover_position.x + (g_friendly_dropship.exit_position.x - g_friendly_dropship.hover_position.x) * ease;
			fpos.y = g_friendly_dropship.hover_position.y + (g_friendly_dropship.exit_position.y - g_friendly_dropship.hover_position.y) * ease;
			fpos.z = g_friendly_dropship.hover_position.z + (g_friendly_dropship.exit_position.z - g_friendly_dropship.hover_position.z) * ease;
			g_friendly_dropship.phase = DROPSHIP_PHASE_ASCENDING;
		}
		if (fv_idx != NONE)
		{
			struct object_datum *fv_obj = object_try_and_get_and_verify_type(fv_idx, _object_mask_vehicle);
			if (fv_obj)
			{
				normalize3d(&fforward);
				object_set_position(fv_idx, &fpos, &fforward, &fup);
				vehicle_hover(fv_idx, TRUE);
				SET_FLAG(fv_obj->object.flags, _object_no_collisions_bit, TRUE);
				SET_FLAG(fv_obj->object.flags, _object_at_rest_bit, TRUE);
			}
			else
			{
				g_friendly_dropship.vehicle_index = NONE;
				g_friendly_dropship.phase = DROPSHIP_PHASE_NONE;
				g_friendly_dropship.payload_deployed = TRUE;
				g_friendly_dropship.squad_to_spawn = 0;
				return;
			}
		}
		g_friendly_dropship.elapsed_ticks++;
		if (g_friendly_dropship.elapsed_ticks >= 240)
		{
			if (g_friendly_dropship.vehicle_index != NONE)
			{
				object_delete(g_friendly_dropship.vehicle_index);
				g_friendly_dropship.vehicle_index = NONE;
			}
			g_friendly_dropship.phase = DROPSHIP_PHASE_NONE;
		}
	}

	/* Clean up any enemy vehicles (Ghosts, Wraiths, Banshees, etc.) whose driver died or fell off
	   so driverless Ghosts never keep driving or firing on their own, and despawn them cleanly (at 6 Hz). */
	if ((now % 5) == 0)
	{
		struct object_iterator v_iter;
		struct unit_datum *v_unit;
		long dead_vehicles[32];
		short dead_vehicle_count = 0;

		object_iterator_new(&v_iter, _object_mask_vehicle, 0);
		while ((v_unit = (struct unit_datum *)object_iterator_next(&v_iter)) != NULL && dead_vehicle_count < 32)
		{
			long v_idx = v_iter.index;
			long drv_idx;
			boolean has_living_driver = FALSE;
			boolean is_player_set_vehicle = FALSE;
			char const *v_name;
			boolean is_ghost = FALSE;
			short sv;

			if (v_idx == ff_state.active_dropship.vehicle_index ||
				v_idx == g_friendly_dropship.vehicle_index ||
				firefight_is_generator_object(v_idx, NULL) ||
				vehicle_has_player_rider(v_idx))
			{
				continue;
			}

			for (sv = 0; sv < FIREFIGHT_MAX_SET_VEHICLES; sv++)
			{
				if (ff_state.deployed_set_vehicles[sv] == v_idx)
				{
					is_player_set_vehicle = TRUE;
					break;
				}
			}

			drv_idx = v_unit->unit.driver_object_index;
			if (drv_idx != NONE)
			{
				struct unit_datum *drv = (struct unit_datum *)object_try_and_get_and_verify_type(drv_idx, _object_mask_unit);
				if (drv &&
					!TEST_FLAG(drv->object.damage_flags, _object_dead_bit) &&
					drv->object.parent_object_index == v_idx)
				{
					has_living_driver = TRUE;
				}
			}

			if (!has_living_driver)
			{
				/* Check if any living unit is still parented to this vehicle */
				long child_idx = v_unit->object.first_child_object_index;
				short safety = 0;
				while (child_idx != NONE && safety++ < 16)
				{
					struct object_datum *c_obj = object_try_and_get(child_idx);
					if (!c_obj)
						break;
					if (TEST_FLAG(_object_mask_unit, c_obj->object.type) &&
						!TEST_FLAG(c_obj->object.damage_flags, _object_dead_bit))
					{
						has_living_driver = TRUE;
						break;
					}
					child_idx = c_obj->object.next_object_index;
				}
			}

			if (!has_living_driver)
			{
				struct game_variant_options const *salv_opts = game_variant_options_get();
				boolean allow_salvage = (!salv_opts || salv_opts->firefight_enemy_vehicle_salvage != 0);

				/* Immediately stop throttle and weapon triggers on any driverless vehicle */
				v_unit->unit.throttle.i = 0.0f;
				v_unit->unit.throttle.j = 0.0f;
				v_unit->unit.throttle.k = 0.0f;
				v_unit->unit.primary_trigger = 0.0f;
				SET_FLAG(v_unit->unit.control_flags, _unit_control_weapon_primary_trigger_bit, FALSE);
				SET_FLAG(v_unit->unit.control_flags, _unit_control_weapon_secondary_trigger_bit, FALSE);
				SET_FLAG(v_unit->unit.flags, _unit_actively_controlled_bit, FALSE);
				v_unit->unit.driver_object_index = NONE;
				v_unit->unit.gunner_object_index = NONE;

				v_name = tag_get_name(v_unit->definition_index);
				is_ghost = (v_name && strstr(v_name, "ghost") != NULL);

				if (!is_player_set_vehicle &&
					(is_ghost || v_unit->object.owner_team_index != _game_team_player))
				{
					if (!allow_salvage)
					{
						dead_vehicles[dead_vehicle_count++] = v_idx;
					}
					else
					{
						short s_slot = NONE;
						short free_slot = NONE;
						short k;

						/* Neutralize ownership so players can hijack/enter empty Ghosts, Wraiths & Banshees */
						v_unit->object.owner_team_index = _game_team_default;
						for (k = 0; k < MAX_SALVAGE_VEHICLES; k++)
						{
							if (g_salvage_vehicles[k].vehicle_index == v_idx)
							{
								s_slot = k;
								break;
							}
							if (free_slot == NONE && g_salvage_vehicles[k].vehicle_index == NONE)
								free_slot = k;
						}
						if (s_slot == NONE && free_slot != NONE)
						{
							s_slot = free_slot;
							g_salvage_vehicles[s_slot].vehicle_index = v_idx;
							g_salvage_vehicles[s_slot].empty_ticks = 0;
						}
						if (s_slot != NONE)
						{
							g_salvage_vehicles[s_slot].empty_ticks += 5;
							if (g_salvage_vehicles[s_slot].empty_ticks >= FF_SALVAGE_DESPAWN_TICKS)
							{
								g_salvage_vehicles[s_slot].vehicle_index = NONE;
								g_salvage_vehicles[s_slot].empty_ticks = 0;
								dead_vehicles[dead_vehicle_count++] = v_idx;
							}
						}
					}
				}
			}
			else
			{
				short k;
				for (k = 0; k < MAX_SALVAGE_VEHICLES; k++)
				{
					if (g_salvage_vehicles[k].vehicle_index == v_idx)
					{
						g_salvage_vehicles[k].vehicle_index = NONE;
						g_salvage_vehicles[k].empty_ticks = 0;
					}
				}
			}
		}

		/* Prune stale salvage entries if occupied by player or deleted externally */
		for (i = 0; i < MAX_SALVAGE_VEHICLES; i++)
		{
			long sv_idx = g_salvage_vehicles[i].vehicle_index;
			if (sv_idx != NONE)
			{
				struct object_datum *sv_obj = object_try_and_get_and_verify_type(sv_idx, _object_mask_vehicle);
				if (!sv_obj || TEST_FLAG(sv_obj->object.damage_flags, _object_dead_bit) ||
					vehicle_has_player_rider(sv_idx))
				{
					g_salvage_vehicles[i].vehicle_index = NONE;
					g_salvage_vehicles[i].empty_ticks = 0;
				}
			}
		}

		for (i = 0; i < dead_vehicle_count; i++)
		{
			eject_all_vehicle_passengers(dead_vehicles[i]);
			object_delete(dead_vehicles[i]);
		}
	}

	/* Drive seated enemy boss vehicles every tick so Wraiths, Banshees, Ghosts, and Scorpions
	   actively steer, fly/drive toward, and fire at players even on Multiplayer maps without BSP pathfinding */
	{
		real_point3d player_positions[16];
		long player_units[16];
		short player_count = get_living_player_positions(player_positions, player_units, 16);

		if (player_count > 0)
		{
			for (i = 0; i < FIREFIGHT_MAX_TRACKED_ENEMIES; i++)
			{
				long u_idx = ff_state.tracked_enemy_units[i];
				struct unit_datum *u;
				struct unit_datum *v_unit;
				long v_idx;

				if (u_idx == NONE)
					continue;
				u = (struct unit_datum *)object_try_and_get_and_verify_type(u_idx, _object_mask_unit);
				if (!u || TEST_FLAG(u->object.damage_flags, _object_dead_bit) || u->object.parent_object_index == NONE)
					continue;

				v_idx = u->object.parent_object_index;
				v_unit = (struct unit_datum *)object_try_and_get_and_verify_type(v_idx, _object_mask_vehicle);
				if (!v_unit || TEST_FLAG(v_unit->object.damage_flags, _object_dead_bit) ||
					vehicle_has_player_rider(v_idx) ||
					firefight_is_generator_object(v_idx, NULL) ||
					v_idx == ff_state.active_dropship.vehicle_index ||
					v_idx == g_friendly_dropship.vehicle_index)
					continue;

				if (v_unit->unit.driver_object_index != u_idx)
				{
					if (v_unit->unit.driver_object_index != NONE || u->unit.parent_seat_index != 0)
						continue;
					v_unit->unit.driver_object_index = u_idx;
					v_unit->unit.gunner_object_index = u_idx;
					SET_FLAG(v_unit->unit.flags, _unit_actively_controlled_bit, TRUE);
				}
				object_activate(v_idx);

				/* Reset triggers each tick before deciding whether to fire */
				SET_FLAG(u->unit.control_flags, _unit_control_weapon_primary_trigger_bit, FALSE);
				SET_FLAG(v_unit->unit.control_flags, _unit_control_weapon_primary_trigger_bit, FALSE);
				u->unit.primary_trigger = 0.0f;
				v_unit->unit.primary_trigger = 0.0f;

				{
					real_point3d v_pos;
					short best_p = 0;
					real best_dist_sq = 999999.0f;
					short p;
					real dist;
					real_vector3d to_target;

					object_get_origin(v_idx, &v_pos);
					for (p = 0; p < player_count; p++)
					{
						real d_sq = distance_squared3d(&v_pos, &player_positions[p]);
						if (d_sq < best_dist_sq)
						{
							best_dist_sq = d_sq;
							best_p = p;
						}
					}

					dist = square_root(MAX(0.0f, best_dist_sq));
					vector_from_points3d(&v_pos, &player_positions[best_p], &to_target);
					to_target.k += 0.35f;
					if (normalize3d(&to_target) > 0.0f)
					{
						char const *v_name = tag_get_name(v_unit->definition_index);
						boolean is_banshee = (v_name && strstr(v_name, "banshee") != NULL);
						real_vector3d move_facing = to_target;
						boolean has_los = TRUE;

						u->unit.desired_aiming_vector = to_target;
						u->unit.desired_looking_vector = to_target;
						v_unit->unit.desired_aiming_vector = to_target;
						v_unit->unit.desired_looking_vector = to_target;

						if (!is_banshee)
						{
							real_point3d wp;
							if (recast_halo_is_ready(RECAST_MESH_VEHICLE) &&
								recast_halo_find_vehicle_waypoint(v_idx, &v_pos, &player_positions[best_p], &wp))
							{
								real_vector3d to_wp;
								vector_from_points3d(&v_pos, &wp, &to_wp);
								to_wp.k = 0.0f;
								if (normalize3d(&to_wp) > 0.0f)
									move_facing = to_wp;
							}
							move_facing.k = 0.0f;
						}
						if (normalize3d(&move_facing) > 0.0f)
						{
							u->unit.desired_facing_vector = move_facing;
							v_unit->unit.desired_facing_vector = move_facing;
						}

						if (magnitude_squared3d(&u->unit.throttle) < 0.01f)
						{
							if (is_banshee)
							{
								u->unit.throttle.i = 1.0f;
								u->unit.throttle.j = 0.0f;
								u->unit.throttle.k = (v_pos.z < player_positions[best_p].z + 4.0f) ? 0.35f : -0.1f;
							}
							else if (dist > 11.0f)
							{
								real_point3d probe;
								real_point3d safe_pt;
								probe.x = v_pos.x + move_facing.i * 2.2f;
								probe.y = v_pos.y + move_facing.j * 2.2f;
								probe.z = v_pos.z;
								if (!recast_halo_cliff_guard_enabled() ||
									recast_halo_point_has_walkable_floor(&probe, TRUE, &safe_pt.z))
								{
									u->unit.throttle.i = 0.90f;
									u->unit.throttle.j = 0.0f;
									u->unit.throttle.k = 0.0f;
								}
								else
								{
									real_point3d rev_probe;
									rev_probe.x = v_pos.x - move_facing.i * 1.8f;
									rev_probe.y = v_pos.y - move_facing.j * 1.8f;
									rev_probe.z = v_pos.z;
									if (recast_halo_point_has_walkable_floor(&rev_probe, TRUE, &safe_pt.z))
									{
										u->unit.throttle.i = -0.30f;
										u->unit.throttle.j = 0.60f;
									}
									else
									{
										u->unit.throttle.i = 0.0f;
										u->unit.throttle.j = 0.0f;
									}
									u->unit.throttle.k = 0.0f;
								}
							}
							else if (dist < 5.5f)
							{
								real_point3d rev_probe;
								real floor_z;
								rev_probe.x = v_pos.x - move_facing.i * 1.8f;
								rev_probe.y = v_pos.y - move_facing.j * 1.8f;
								rev_probe.z = v_pos.z;
								if (!recast_halo_cliff_guard_enabled() ||
									recast_halo_point_has_walkable_floor(&rev_probe, TRUE, &floor_z))
								{
									u->unit.throttle.i = -0.45f;
									u->unit.throttle.j = 0.25f;
								}
								else
								{
									u->unit.throttle.i = 0.0f;
									u->unit.throttle.j = 0.0f;
								}
								u->unit.throttle.k = 0.0f;
							}
							else
							{
								u->unit.throttle.i = 0.20f;
								u->unit.throttle.j = ((now / 45) & 1) ? 0.55f : -0.55f;
								u->unit.throttle.k = 0.0f;
							}
							v_unit->unit.throttle = u->unit.throttle;
						}

						if (dist < 42.0f &&
							dot_product3d(&v_unit->object.forward, &to_target) > 0.55f &&
							(now % 45) < 28)
						{
							struct collision_result los_hit;
							real_point3d ray_from = v_pos;
							real_vector3d ray_vec;
							ray_from.z += 0.9f;
							vector_from_points3d(&ray_from, &player_positions[best_p], &ray_vec);
							ray_vec.k += 0.45f;
							if (collision_test_vector(FF_WORLD_COLLISION_FLAGS, &ray_from, &ray_vec, v_idx, &los_hit))
							{
								if (los_hit.object_index != player_units[best_p] && los_hit.t < 0.92f)
									has_los = FALSE;
							}
							if (has_los)
							{
								SET_FLAG(u->unit.control_flags, _unit_control_weapon_primary_trigger_bit, TRUE);
								SET_FLAG(v_unit->unit.control_flags, _unit_control_weapon_primary_trigger_bit, TRUE);
								u->unit.primary_trigger = 1.0f;
								v_unit->unit.primary_trigger = 1.0f;
							}
						}
					}
				}
			}
		}
	}

	/* Refresh enemy perception and full-map pursuit of nearest living player or generator,
	   staggered across 30 ticks (~1 actor per tick) to eliminate per-second AI pathfinding spikes */
	if (now != g_last_aggro_refresh_tick)
	{
		real_point3d player_positions[16];
		long player_units[16];
		short player_count = get_living_player_positions(player_positions, player_units, 16);
		long open_gen_units[FIREFIGHT_MAX_GENERATORS];
		real_point3d open_gen_positions[FIREFIGHT_MAX_GENERATORS];
		short open_gen_count = 0;
		short g;
		short tick_mod = (short)((now >= 0 ? now : -now) % 30);

		for (g = 0; g < ff_state.generator_count && g < FIREFIGHT_MAX_GENERATORS; g++)
		{
			struct firefight_generator_state const *gen = &ff_state.generators[g];
			if (gen->alive && gen->lockdown_ticks == 0 && gen->object_index != NONE &&
				object_try_and_get(gen->object_index) != NULL)
			{
				open_gen_units[open_gen_count] = gen->object_index;
				open_gen_positions[open_gen_count] = gen->position;
				open_gen_count++;
			}
		}

		g_last_aggro_refresh_tick = now;
		if (player_count > 0)
		{
			for (i = 0; i < FIREFIGHT_MAX_TRACKED_ENEMIES; i++)
			{
				long u_idx;
				if (((i + tick_mod) % 30) != 0)
					continue;
				u_idx = ff_state.tracked_enemy_units[i];
				if (u_idx != NONE)
				{
					struct unit_datum *u = (struct unit_datum *)object_try_and_get_and_verify_type(
						u_idx, _object_mask_unit);
					if (u && !TEST_FLAG(u->object.damage_flags, _object_dead_bit) && u->unit.actor_index != NONE)
					{
						real_point3d u_pos;
						long chosen_target = NONE;
						short best_p = 0;
						real best_p_dist_sq = 999999.0f;
						short p;
						boolean taking_fire = (u->object.recent_body_damage > 0.01f || u->object.recent_shield_damage > 0.01f);

						object_get_origin(u_idx, &u_pos);

						for (p = 0; p < player_count; p++)
						{
							real d = distance_squared3d(&u_pos, &player_positions[p]);
							if (d < best_p_dist_sq)
							{
								best_p_dist_sq = d;
								best_p = p;
							}
						}

						/* In Generator Defense mode, enemies prioritize nearby or attacking players first;
						   only a 25% subset of unengaged enemies advance on an unlocked generator when no
						   player is closer or within 16 world units */
						if (open_gen_count > 0 && !taking_fire && best_p_dist_sq > 16.0f * 16.0f)
						{
							short best_g = 0;
							real best_g_dist_sq = 999999.0f;
							for (g = 0; g < open_gen_count; g++)
							{
								real d_sq = distance_squared3d(&u_pos, &open_gen_positions[g]);
								if (d_sq < best_g_dist_sq)
								{
									best_g_dist_sq = d_sq;
									best_g = g;
								}
							}
							if ((i & 3) == 0 && best_g_dist_sq < best_p_dist_sq)
							{
								chosen_target = open_gen_units[best_g];
							}
						}

						if (chosen_target == NONE)
							chosen_target = player_units[best_p];

						direct_actor_toward_unit(u->unit.actor_index, chosen_target);
					}
				}
			}
		}
	}
}

/* ---------- Phase 2 + M3/M4 Public Spawner Extensions */

void firefight_spawner_drop_hvt_loot(real_point3d const *pos)
{
	real_point3d drop;
	long shield_tag, camo_tag;

	if (!pos)
		return;

	drop = *pos;
	snap_resupply_point_to_ground(&drop);
	if (ff_power_weapon_tag_count > 0)
	{
		long w_tag = ff_power_weapon_tags[spawner_rand() % (unsigned long)ff_power_weapon_tag_count];
		spawn_protected_resupply_item(w_tag, &drop, 0.35f, 0.0f);
	}
	else if (ff_standard_weapon_tag_count > 0)
	{
		long w_tag = ff_standard_weapon_tags[spawner_rand() % (unsigned long)ff_standard_weapon_tag_count];
		spawn_protected_resupply_item(w_tag, &drop, 0.35f, 0.0f);
	}

	shield_tag = find_loaded_tag_by_substring(EQUIPMENT_DEFINITION_TAG, "powerups\\over shield", "over shield", NULL);
	if (shield_tag == NONE)
		shield_tag = find_loaded_tag_by_substring(EQUIPMENT_DEFINITION_TAG, "powerups\\overshield", "shield", NULL);
	if (shield_tag != NONE)
		spawn_protected_resupply_item(shield_tag, &drop, -0.35f, 0.0f);

	camo_tag = find_loaded_tag_by_substring(EQUIPMENT_DEFINITION_TAG, "powerups\\active camouflage", "camouflage", NULL);
	if (camo_tag != NONE && (spawner_rand() & 1UL))
		spawn_protected_resupply_item(camo_tag, &drop, 0.0f, 0.35f);
}

boolean firefight_spawner_spawn_hvt_boss(short set_num, short round_num, short wave_num)
{
	struct game_engine_firefight_variant const *ff = &global_variant.game_engine_variant.firefight;
	struct game_variant_options const *opts = game_variant_options_get();
	byte wave_faction = ff->wave_faction;
	short forced_team = (!opts || opts->firefight_faction_diplomacy == _firefight_diplomacy_allied_against_players) ?
		((wave_faction == _firefight_faction_unsc_humans) ? _game_team_human : _game_team_covenant) : NONE;
	real_point3d boss_pts[16];
	short boss_cnt;
	real_point3d spawn_pt;
	byte out_tier = _ff_tier_boss_heavy;
	long var_tag;
	long unit_idx;
	struct unit_datum *u;
	short title_id = _ff_hvt_title_warlord;

	(void)set_num;
	(void)round_num;
	(void)wave_num;

	boss_cnt = firefight_spawner_collect_markers_by_type(FF_SPAWN_TYPE_HVT_BOSS, boss_pts, NULL, 16);
	if (boss_cnt > 0)
	{
		spawn_pt = boss_pts[spawner_rand() % (unsigned long)boss_cnt];
	}
	else if (ff_state.wave_spawn_zone_count > 0)
	{
		spawn_pt = ff_state.wave_spawn_zones[0];
	}
	else
	{
		real dummy_facings[FIREFIGHT_MAX_SPAWN_ZONES_PER_WAVE];
		short zc = select_wave_spawn_zones(ff_state.wave_spawn_zones, dummy_facings, 1, round_num, wave_num, FALSE, TRUE);
		if (zc <= 0)
			return FALSE;
		ff_state.wave_spawn_zone_count = zc;
		spawn_pt = ff_state.wave_spawn_zones[0];
	}

	var_tag = pick_wave_enemy_variant(wave_faction, FALSE, TRUE, &out_tier);
	if (var_tag == NONE)
		return FALSE;

	unit_idx = spawn_single_actor_at(var_tag, _ff_tier_boss_heavy, &spawn_pt, 0.0f, forced_team, TRUE);
	if (unit_idx == NONE)
		return FALSE;

	u = unit_try_and_get(unit_idx);
	if (u)
	{
		char const *vname = tag_get_name(var_tag);
		u->object.maximum_body_vitality *= 1.75f;
		u->object.body_vitality = 1.0f;
		if (u->object.maximum_shield_vitality <= 0.0f)
			u->object.maximum_shield_vitality = MAX(u->object.maximum_body_vitality * 0.85f, 80.0f);
		else
			u->object.maximum_shield_vitality *= 1.75f;
		u->object.shield_vitality = 1.0f;

		if (vname)
		{
			char lower[256];
			lowercase_copy(vname, lower, sizeof(lower));
			if (strstr(lower, "hunter"))
				title_id = _ff_hvt_title_alpha_hunter;
			else if (strstr(lower, "carrier"))
				title_id = _ff_hvt_title_carrier_prime;
			else if (strstr(lower, "flood"))
				title_id = _ff_hvt_title_juggernaut;
			else if (strstr(lower, "sentinel") && strstr(lower, "major"))
				title_id = _ff_hvt_title_enforcer;
			else if (strstr(lower, "sentinel"))
				title_id = _ff_hvt_title_monitor;
			else if (strstr(lower, "marine") || strstr(lower, "odst"))
				title_id = _ff_hvt_title_commander_keyes;
			else if (strstr(lower, "stealth") || strstr(lower, "spec"))
				title_id = _ff_hvt_title_specops_cmd;
			else if (strstr(lower, "zealot") || strstr(lower, "major"))
				title_id = _ff_hvt_title_zealot_master;
			else
				title_id = (short)((spawner_rand() & 1UL) ? _ff_hvt_title_warlord : _ff_hvt_title_heretic);
		}
	}

	ff_state.hvt_active = TRUE;
	ff_state.hvt_unit_index = unit_idx;
	ff_state.hvt_title_id = title_id;
	ff_state.hvt_hp_frac = 1.0f;
	ff_state.hvt_shd_frac = 1.0f;
	spawn_insertion_beacon_effect(&spawn_pt, unit_idx, wave_faction, TRUE);
	firefight_announce_banner(_ff_banner_hvt_incoming, title_id, 4 * TICKS_PER_SECOND);
	firefight_play_audio_cue(_ff_cue_boss_incoming);
	return TRUE;
}

void firefight_spawner_clear_active_wave_enemies(void)
{
	short i;
	for (i = 0; i < FIREFIGHT_MAX_TRACKED_ENEMIES; i++)
	{
		long u_idx = ff_state.tracked_enemy_units[i];
		if (u_idx != NONE)
		{
			struct object_datum *obj = object_try_and_get_and_verify_type(u_idx, _object_mask_unit);
			if (obj)
			{
				if (obj->object.parent_object_index != NONE)
				{
					long p_idx = obj->object.parent_object_index;
					boolean can_delete_parent = FALSE;
					if (object_try_and_get_and_verify_type(p_idx, _object_mask_vehicle) &&
						!vehicle_has_player_rider(p_idx) &&
						!firefight_is_generator_object(p_idx, NULL) &&
						p_idx != ff_state.active_dropship.vehicle_index &&
						p_idx != g_friendly_dropship.vehicle_index)
					{
						short sv;
						can_delete_parent = TRUE;
						for (sv = 0; sv < FIREFIGHT_MAX_SET_VEHICLES; sv++)
						{
							if (ff_state.deployed_set_vehicles[sv] == p_idx)
							{
								can_delete_parent = FALSE;
								break;
							}
						}
					}
					object_delete(u_idx);
					if (can_delete_parent)
					{
						eject_all_vehicle_passengers(p_idx);
						object_delete(p_idx);
					}
				}
				else
				{
					object_delete(u_idx);
				}
			}
			ff_state.tracked_enemy_units[i] = NONE;
			ff_state.tracked_enemy_tiers[i] = 0;
		}
		g_straggler_slot_stall[i] = 0;
	}
	ff_state.enemies_alive = 0;
	g_queued_reinforcement_enemies = 0;
	g_dropship_squad_subtype_count = 0;
	ff_state.enemies_queued = 0;
	ff_state.active_dropship.payload_deployed = TRUE;
	ff_state.active_dropship.squad_to_spawn = 0;
	ff_state.straggler_navpoints_active = FALSE;
	if (ff_state.hvt_active)
	{
		ff_state.hvt_active = FALSE;
		ff_state.hvt_unit_index = NONE;
		ff_state.hvt_world_pos_valid = FALSE;
	}
}

void firefight_spawner_rescue_stuck_stragglers(void)
{
	real_point3d player_positions[16];
	long player_units[16];
	short player_count = get_living_player_positions(player_positions, player_units, 16);
	short i;

	if (ff_state.enemies_alive <= 0 || ff_state.enemies_alive > FIREFIGHT_STRAGGLER_THRESHOLD)
	{
		csmemset(g_straggler_slot_stall, 0, sizeof(g_straggler_slot_stall));
		ff_state.straggler_stall_ticks = 0;
		return;
	}

	if (ff_state.wave_spawn_zone_count <= 0)
		return;

	for (i = 0; i < FIREFIGHT_MAX_TRACKED_ENEMIES; i++)
	{
		long u_idx = ff_state.tracked_enemy_units[i];
		struct unit_datum *u;
		real_point3d pos;
		real d;
		long move_idx;

		if (u_idx == NONE)
		{
			g_straggler_slot_stall[i] = 0;
			continue;
		}
		u = (struct unit_datum *)object_try_and_get_and_verify_type(u_idx, _object_mask_unit);
		if (!u || TEST_FLAG(u->object.damage_flags, _object_dead_bit))
		{
			g_straggler_slot_stall[i] = 0;
			continue;
		}

		move_idx = u_idx;
		if (u->object.parent_object_index != NONE)
		{
			long p_idx = u->object.parent_object_index;
			boolean is_set_veh = FALSE;
			short sv;
			for (sv = 0; sv < FIREFIGHT_MAX_SET_VEHICLES; sv++)
			{
				if (ff_state.deployed_set_vehicles[sv] == p_idx)
				{
					is_set_veh = TRUE;
					break;
				}
			}
			if (!object_try_and_get_and_verify_type(p_idx, _object_mask_vehicle) ||
				vehicle_has_player_rider(p_idx) ||
				firefight_is_generator_object(p_idx, NULL) ||
				p_idx == ff_state.active_dropship.vehicle_index ||
				p_idx == g_friendly_dropship.vehicle_index ||
				is_set_veh)
			{
				g_straggler_slot_stall[i] = 0;
				continue;
			}
			move_idx = p_idx;
		}
		object_get_origin(move_idx, &pos);
		d = distance3d(&pos, &ff_state.straggler_last_pos[i]);
		ff_state.straggler_last_pos[i] = pos;
		if (d > 1.5f)
		{
			g_straggler_slot_stall[i] = 0;
			continue;
		}
		g_straggler_slot_stall[i] += TICKS_PER_SECOND;
		if (g_straggler_slot_stall[i] < 20 * TICKS_PER_SECOND)
			continue;

		g_straggler_slot_stall[i] = 0;
		{
			real_point3d dest = ff_state.wave_spawn_zones[0];
			short z, p;
			boolean found_dest = FALSE;
			for (z = 0; z < ff_state.wave_spawn_zone_count; z++)
			{
				real min_pd = 9999.0f;
				for (p = 0; p < player_count; p++)
				{
					real pd = distance3d(&ff_state.wave_spawn_zones[z], &player_positions[p]);
					if (pd < min_pd)
						min_pd = pd;
				}
				if (player_count == 0 || min_pd >= 15.0f)
				{
					dest = ff_state.wave_spawn_zones[z];
					found_dest = TRUE;
					break;
				}
			}
			if (!found_dest && player_count > 0)
				dest = ff_state.wave_spawn_zones[spawner_rand() % (unsigned long)ff_state.wave_spawn_zone_count];

			dest.x += spawner_rand_range(-1.5f, 1.5f);
			dest.y += spawner_rand_range(-1.5f, 1.5f);
			project_point_to_ground(&dest, (move_idx != u_idx) ? 0.65f : 0.25f);
			{
				struct object_datum *m_obj = object_try_and_get(move_idx);
				real_vector3d const *fwd = m_obj ? &m_obj->object.forward : &u->object.forward;
				object_set_position(move_idx, &dest, fwd, global_up3d);
			}
			ff_state.straggler_last_pos[i] = dest;
			if (u->unit.actor_index != NONE && player_count > 0)
				direct_actor_toward_unit(u->unit.actor_index, player_units[0]);
		}
	}
}

void firefight_spawner_spawn_custom_trigger_squad(real_point3d const *pos, short count, boolean boss)
{
	struct game_engine_firefight_variant const *ff = &global_variant.game_engine_variant.firefight;
	struct game_variant_options const *opts = game_variant_options_get();
	byte wave_faction = ff->wave_faction;
	short forced_team = (!opts || opts->firefight_faction_diplomacy == _firefight_diplomacy_allied_against_players) ?
		((wave_faction == _firefight_faction_unsc_humans) ? _game_team_human : _game_team_covenant) : NONE;
	real_point3d spawn_pt;
	short i;

	if (pos)
		spawn_pt = *pos;
	else if (ff_state.wave_spawn_zone_count > 0)
		spawn_pt = ff_state.wave_spawn_zones[0];
	else
		return;

	for (i = 0; i < MAX((short)1, count); i++)
	{
		byte out_tier = _ff_tier_infantry;
		long var_tag = pick_wave_enemy_variant(wave_faction, FALSE, boss, &out_tier);
		if (var_tag != NONE)
			spawn_single_actor_at(var_tag, out_tier, &spawn_pt, 0.0f, forced_team, TRUE);
	}
	spawn_insertion_beacon_effect(&spawn_pt, NONE, wave_faction, boss);
}

long firefight_spawner_get_custom_weapon_tag(short slot_idx, char *out_name, size_t name_sz)
{
	unsigned int base_cnt = forge_get_base_map_tag_count();
	struct tag_iterator iter;
	long tag_index;
	short found = 0;

	if (out_name && name_sz > 0)
		out_name[0] = '\0';
	if (slot_idx < 0 || base_cnt == 0 || base_cnt == 0x7FFFFFFFU)
		return NONE;

	tag_iterator_new(&iter, WEAPON_DEFINITION_TAG);
	while ((tag_index = tag_iterator_next(&iter)) != NONE)
	{
		unsigned int abs_idx = (unsigned int)DATUM_INDEX_TO_ABSOLUTE_INDEX(tag_index);
		char const *raw_name = tag_get_name(tag_index);
		char lower[256];

		if (!raw_name || abs_idx < base_cnt)
			continue;
		lowercase_copy(raw_name, lower, sizeof(lower));
		if (strstr(lower, "vehicles\\") || strstr(lower, "flag") || strstr(lower, "ball") || strstr(lower, "gun turret"))
			continue;

		if (found == slot_idx)
		{
			if (out_name && name_sz > 0)
			{
				char const *leaf = strrchr(raw_name, '\\');
				snprintf(out_name, name_sz, "[C] %.24s", leaf ? (leaf + 1) : raw_name);
			}
			return tag_index;
		}
		found++;
	}
	return NONE;
}

boolean firefight_spawner_launch_pelican_odst_drop(real_point3d const *drop_pos)
{
	static char const *const pelican_tags[] = {
		"vehicles\\pelican\\pelican",
		"vehicles\\c_dropship\\c_dropship"
	};
	real_point3d landing;
	byte wf = global_variant.game_engine_variant.firefight.wave_faction;
	short ally_team = ff_state.elite_player_mode ? _game_team_covenant :
		((wf == _firefight_faction_unsc_humans) ? _game_team_player : _game_team_human);
	struct collision_result coll;
	real_point3d ray_start;
	real_vector3d ray_up = { 0.0f, 0.0f, 10.5f };
	long dropship_tag;
	boolean has_sky_clearance = TRUE;

	if (!drop_pos)
		return FALSE;
	landing = *drop_pos;
	project_point_to_ground(&landing, 0.1f);

	ray_start = landing;
	ray_start.z += 0.5f;
	if (collision_test_vector(FF_WORLD_COLLISION_FLAGS, &ray_start, &ray_up, NONE, &coll))
	{
		if (coll.t * 10.5f < 10.0f)
			has_sky_clearance = FALSE;
	}

	dropship_tag = has_sky_clearance ? find_loaded_vehicle_tag(pelican_tags, 2) : NONE;
	if (dropship_tag != NONE)
	{
		struct object_placement_data placement;
		long d_idx;
		if (g_friendly_dropship.vehicle_index != NONE)
		{
			object_delete(g_friendly_dropship.vehicle_index);
			g_friendly_dropship.vehicle_index = NONE;
		}
		g_friendly_dropship.phase = DROPSHIP_PHASE_NONE;
		g_friendly_dropship.payload_deployed = TRUE;
		g_friendly_dropship.squad_to_spawn = 0;
		g_friendly_dropship.drop_zone = landing;
		g_friendly_dropship.approach_angle = 0.0f;
		g_friendly_dropship.start_position.x = landing.x + 35.0f;
		g_friendly_dropship.start_position.y = landing.y;
		g_friendly_dropship.start_position.z = landing.z + 16.0f;
		g_friendly_dropship.hover_position.x = landing.x;
		g_friendly_dropship.hover_position.y = landing.y;
		g_friendly_dropship.hover_position.z = landing.z + 3.5f;
		g_friendly_dropship.exit_position.x = landing.x - 45.0f;
		g_friendly_dropship.exit_position.y = landing.y;
		g_friendly_dropship.exit_position.z = landing.z + 22.0f;

		object_placement_data_new(&placement, dropship_tag, NONE);
		placement.position = g_friendly_dropship.start_position;
		placement.forward.i = -1.0f;
		placement.forward.j = 0.0f;
		placement.forward.k = 0.0f;
		placement.owner_team_index = ally_team;
		d_idx = object_new(&placement);
		if (d_idx != NONE)
		{
			struct object_datum *d_obj = object_try_and_get_and_verify_type(d_idx, _object_mask_vehicle);
			vehicle_hover(d_idx, TRUE);
			object_set_automatic_deactivation(d_idx, FALSE);
			if (d_obj)
			{
				SET_FLAG(d_obj->object.flags, _object_no_collisions_bit, TRUE);
				SET_FLAG(d_obj->object.flags, _object_at_rest_bit, TRUE);
				SET_FLAG(d_obj->object.damage_flags, _object_cannot_take_damage_bit, TRUE);
			}
			g_friendly_dropship.vehicle_index = d_idx;
			g_friendly_dropship.phase = DROPSHIP_PHASE_DESCENDING;
			g_friendly_dropship.elapsed_ticks = 0;
			g_friendly_dropship.squad_to_spawn = 3;
			g_friendly_dropship.forced_team = ally_team;
			g_friendly_dropship.payload_deployed = FALSE;
			g_friendly_dropship.is_pelican = TRUE;
			return TRUE;
		}
	}
	{
		short before_f = 0, after_f = 0, fi;
		for (fi = 0; fi < MAX_FRIENDLY_UNITS; fi++)
		{
			if (g_friendly_units[fi] != NONE)
			{
				struct unit_datum *fu = unit_try_and_get(g_friendly_units[fi]);
				if (fu && !TEST_FLAG(fu->object.damage_flags, _object_dead_bit))
					before_f++;
			}
		}
		firefight_spawn_friendly_reinforcements(3);
		for (fi = 0; fi < MAX_FRIENDLY_UNITS; fi++)
		{
			if (g_friendly_units[fi] != NONE)
			{
				struct unit_datum *fu = unit_try_and_get(g_friendly_units[fi]);
				if (fu && !TEST_FLAG(fu->object.damage_flags, _object_dead_bit))
					after_f++;
			}
		}
		return after_f > before_f;
	}
}

boolean firefight_spawner_trigger_orbital_strike(real_point3d const *hint_pos)
{
	real_point3d target;
	boolean has_target = FALSE;
	long jpt_tag = NONE;
	short k;
	target.x = 0.0f; target.y = 0.0f; target.z = 0.0f;

	for (k = 0; k < FIREFIGHT_MAX_TRACKED_ENEMIES; k++)
	{
		long u_idx = ff_state.tracked_enemy_units[k];
		struct unit_datum *u;
		if (u_idx != NONE)
		{
			u = (struct unit_datum *)object_try_and_get_and_verify_type(u_idx, _object_mask_unit);
			if (u && !TEST_FLAG(u->object.damage_flags, _object_dead_bit))
			{
				object_get_origin(u_idx, &target);
				has_target = TRUE;
				break;
			}
		}
	}
	if (!has_target && hint_pos)
	{
		target = *hint_pos;
		has_target = TRUE;
	}
	if (!has_target)
		return FALSE;

	jpt_tag = tag_loaded('jpt!', "weapons\\rocket launcher\\explosion");
	if (jpt_tag == NONE)
		jpt_tag = tag_loaded('jpt!', "weapons\\plasma grenade\\effects\\explosion");

	for (k = 0; k < 5; k++)
	{
		real_point3d blast = target;
		blast.x += spawner_rand_range(-4.5f, 4.5f);
		blast.y += spawner_rand_range(-4.5f, 4.5f);
		project_point_to_ground(&blast, 0.4f);
		spawn_insertion_beacon_effect(&blast, NONE, _firefight_faction_covenant, TRUE);
		if (jpt_tag != NONE)
		{
			struct damage_data dmg;
			damage_data_new(&dmg, jpt_tag);
			SET_FLAG(dmg.flags, _damage_area_of_effect_bit, TRUE);
			dmg.owner_team_index = _game_team_player;
			dmg.origin = blast;
			dmg.epicenter = blast;
			dmg.scale = 1.0f;
			dmg.multiplier = 2.0f;
			area_of_effect_cause_damage(&dmg, NONE);
		}
	}
	return TRUE;
}

boolean firefight_spawner_spawn_director_unit_or_vehicle(short action_idx, real_point3d const *pos)
{
	struct game_engine_firefight_variant const *ff = &global_variant.game_engine_variant.firefight;
	byte wf = ff->wave_faction;
	short enemy_team = (wf == _firefight_faction_unsc_humans) ? _game_team_human : _game_team_covenant;
	real_point3d pt;
	short count = 3;
	byte subtype = _ff_sub_grunt;
	short i;

	if (!pos)
		return FALSE;
	pt = *pos;
	project_point_to_ground(&pt, 0.25f);

	switch (action_idx)
	{
	case 0: subtype = _ff_sub_grunt; count = 4; break;
	case 1: subtype = _ff_sub_jackal; count = 3; break;
	case 2: subtype = _ff_sub_elite_major; count = 2; break;
	case 3: subtype = _ff_sub_hunter; count = 2; break;
	case 4:
		return spawn_specific_enemy_vehicle_at(FALSE, &pt, 0.0f, enemy_team, TRUE) != NONE;
	case 5:
		return spawn_specific_enemy_vehicle_at(TRUE, &pt, 0.0f, enemy_team, TRUE) != NONE;
	case 6:
		return firefight_spawner_spawn_hvt_boss(ff_state.current_set, ff_state.current_round, ff_state.current_wave);
	default:
		return FALSE;
	}

	for (i = 0; i < count; i++)
	{
		if (spawn_subtype_actor_at(subtype, wf, &pt, 0.0f, enemy_team, TRUE) == NONE)
			break;
	}
	spawn_insertion_beacon_effect(&pt, NONE, wf, action_idx >= 3);
	return TRUE;
}

long firefight_spawner_find_esc_weapon_tag(short tier_idx, byte ladder_mode, unsigned long seed)
{
	static char const *const classic_paths[14] = {
		"weapons\\rocket launcher\\rocket launcher",
		"weapons\\plasma_cannon\\plasma_cannon",
		"weapons\\sniper rifle\\sniper rifle",
		"weapons\\shotgun\\shotgun",
		"weapons\\flamethrower\\flamethrower",
		"weapons\\plasma rifle\\plasma rifle",
		"weapons\\assault rifle\\assault rifle",
		"weapons\\needler\\mp_needler",
		"weapons\\plasma pistol\\plasma pistol",
		"weapons\\pistol\\pistol",
		"weapons\\shotgun\\shotgun",
		"weapons\\plasma rifle\\plasma rifle",
		"weapons\\assault rifle\\assault rifle",
		"weapons\\pistol\\pistol"
	};
	short mapped = (short)PIN(tier_idx, 0, 13);
	long tag_idx = NONE;

	if (ladder_mode == _ff_esc_ladder_reverse)
		mapped = (short)(13 - mapped);
	else if (ladder_mode == _ff_esc_ladder_random)
		mapped = (short)(((unsigned long)mapped * 5UL + (seed % 14UL) + 3UL) % 14UL);
	else if (ladder_mode == _ff_esc_ladder_custom_c && (tier_idx & 1) == 0)
	{
		long ctag = firefight_spawner_get_custom_weapon_tag((short)(tier_idx / 2), NULL, 0);
		if (ctag != NONE)
			return ctag;
	}

	tag_idx = tag_loaded(WEAPON_DEFINITION_TAG, classic_paths[mapped]);
	if (tag_idx != NONE)
		return tag_idx;

	if (ff_standard_weapon_tag_count > 0)
		return ff_standard_weapon_tags[tier_idx % ff_standard_weapon_tag_count];
	if (ff_power_weapon_tag_count > 0)
		return ff_power_weapon_tags[tier_idx % ff_power_weapon_tag_count];
	return NONE;
}

boolean firefight_spawner_deliver_req_item(
	long player_index,
	short tab,
	short item_idx,
	long custom_weap_tag)
{
	struct player_datum *pl;
	struct unit_datum *unit;
	real_point3d ppos, drop_pt;
	long tag_idx = NONE;
	short i;

	if (player_index == NONE)
		return FALSE;
	pl = player_try_and_get(player_index);
	if (!pl || pl->unit_index == NONE)
		return FALSE;
	unit = (struct unit_datum *)object_try_and_get_and_verify_type(pl->unit_index, _object_mask_unit);
	if (!unit || TEST_FLAG(unit->object.damage_flags, _object_dead_bit))
		return FALSE;

	object_get_origin(pl->unit_index, &ppos);
	drop_pt = ppos;
	if (unit->object.forward.i != 0.0f || unit->object.forward.j != 0.0f)
	{
		drop_pt.x += unit->object.forward.i * 1.6f;
		drop_pt.y += unit->object.forward.j * 1.6f;
	}
	else
	{
		drop_pt.x += 1.6f;
	}
	snap_resupply_point_to_ground(&drop_pt);
	if (!point_is_in_valid_bsp(&drop_pt))
	{
		drop_pt = ppos;
		drop_pt.z += 0.35f;
	}

	switch (tab)
	{
	case 0: /* Weapons */
	{
		static char const *const req_weap_paths[6] = {
			"weapons\\pistol\\pistol",
			"weapons\\assault rifle\\assault rifle",
			"weapons\\shotgun\\shotgun",
			"weapons\\sniper rifle\\sniper rifle",
			"weapons\\rocket launcher\\rocket launcher",
			"weapons\\plasma_cannon\\plasma_cannon"
		};
		if (item_idx >= 0 && item_idx < 6)
		{
			tag_idx = tag_loaded(WEAPON_DEFINITION_TAG, req_weap_paths[item_idx]);
			if (tag_idx == NONE && item_idx == 5)
				tag_idx = find_loaded_tag_by_substring(WEAPON_DEFINITION_TAG, NULL, "fuel", "rod");
			if (tag_idx == NONE && ff_power_weapon_tag_count > 0)
				tag_idx = ff_power_weapon_tags[item_idx % ff_power_weapon_tag_count];
		}
		else
		{
			tag_idx = custom_weap_tag;
		}
		if (tag_idx == NONE)
			return FALSE;
		return spawn_protected_resupply_item(tag_idx, &drop_pt, 0.0f, 0.0f) != NONE;
	}
	case 1: /* Gear */
	{
		if (item_idx == 0) /* Full Ammo & Grenades */
		{
			for (i = 0; i < MAXIMUM_WEAPONS_PER_UNIT; i++)
			{
				long w_idx = unit->unit.weapon_object_indices[i];
				if (w_idx != NONE)
				{
					struct weapon_datum *w = weapon_try_and_get(w_idx);
					if (w)
					{
						struct weapon_definition *wdef = weapon_definition_get(w->definition_index);
						short m;
						w->weapon.age = 0.0f;
						w->weapon.heat = 0.0f;
						for (m = 0; wdef && m < wdef->weapon.magazines.count && m < 2; m++)
						{
							struct weapon_magazine_definition *mag_def = TAG_BLOCK_GET_ELEMENT(
								&wdef->weapon.magazines, m, struct weapon_magazine_definition);
							if (!mag_def)
								continue;
							if (mag_def->rounds_total_maximum > 0)
								w->weapon.magazines[m].rounds_total = mag_def->rounds_total_maximum;
							if (mag_def->rounds_loaded_maximum > 0)
							{
								w->weapon.magazines[m].rounds_loaded = mag_def->rounds_loaded_maximum;
								w->weapon.magazines[m].state = 0;
								w->weapon.magazines[m].state_timer = 0;
							}
						}
					}
				}
			}
			unit->unit.grenade_counts[_unit_grenade_human_fragmentation] = 4;
			unit->unit.grenade_counts[_unit_grenade_covenant_plasma] = 4;
			return TRUE;
		}
		else if (item_idx == 1) /* Health + Overshield */
		{
			unit->object.body_vitality = 1.0f;
			unit->object.shield_vitality = 2.0f;
			return TRUE;
		}
		else if (item_idx == 2) /* Active Camo */
		{
			SET_FLAG(unit->unit.flags, _unit_active_camouflaged_bit, TRUE);
			unit->unit.active_camouflage = 1.0f;
			unit->unit.active_camouflage_super_amount = 1.0f;
			return TRUE;
		}
		else if (item_idx == 3) /* Emergency Shield Overcharge */
		{
			unit->object.shield_vitality = 3.0f;
			return TRUE;
		}
		return FALSE;
	}
	case 2: /* Vehicles */
	{
		static byte const req_veh_map[6] = {
			_ff_round_veh_warthog,
			_ff_round_veh_rocket_warthog,
			_ff_round_veh_ghost,
			_ff_round_veh_scorpion,
			_ff_round_veh_banshee,
			_ff_round_veh_wraith
		};
		struct object_placement_data placement;
		long v_idx;
		real_point3d v_pt;
		if (item_idx < 0 || item_idx >= 6)
			return FALSE;
		tag_idx = resolve_round_vehicle_tag(req_veh_map[item_idx]);
		if (tag_idx == NONE)
			return FALSE;
		calculate_safe_player_resupply_point(&ppos, pl->unit_index, &v_pt);
		object_placement_data_new(&placement, tag_idx, NONE);
		placement.position = v_pt;
		placement.owner_team_index = _game_team_player;
		v_idx = object_new(&placement);
		if (v_idx == NONE)
			return FALSE;
		for (i = 0; i < FIREFIGHT_MAX_SET_VEHICLES; i++)
		{
			if (ff_state.deployed_set_vehicles[i] == NONE)
			{
				ff_state.deployed_set_vehicles[i] = v_idx;
				ff_state.deployed_set_vehicle_count++;
				break;
			}
		}
		return TRUE;
	}
	case 3: /* Strikes */
	{
		real_point3d safe_pt;
		calculate_safe_player_resupply_point(&ppos, pl->unit_index, &safe_pt);
		if (item_idx == 0)
			return firefight_spawner_launch_pelican_odst_drop(&safe_pt);
		if (item_idx == 1)
			return firefight_spawner_trigger_orbital_strike(&safe_pt);
		if (item_idx == 3)
		{
			firefight_spawn_ordnance_drop(TRUE);
			return TRUE;
		}
		return FALSE;
	}
	default:
		return FALSE;
	}
}
