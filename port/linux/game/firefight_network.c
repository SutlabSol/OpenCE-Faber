/*
FIREFIGHT_NETWORK.C

Host -> Client Firefight state synchronization:
- Synchronizes Set, Round, Wave, Phase, Session Elapsed Time, Next Wave Timer,
  Shared Lives Pool, Active Skulls, Team Score, Enemies Alive, Generator Health/Shield/Lockdown,
  and Per-Player Scores/Kills/Assists.
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cseries/cseries.h"
#include "memory/data.h"
#include "game/game.h"
#include "game/game_engine.h"
#include "game/players.h"

#include "network_distributed.h"
#include "halo_firefight.h"
#include "halo_skulls.h"

/* ---------- structures */

#define FIREFIGHT_NET_V2_MAGIC 0x46465632UL /* 'FFV2' */

struct firefight_net_packet
{
	short current_set;
	short current_round;
	short current_wave;
	short phase_state;
	long phase_timer_ticks;
	long session_elapsed_ticks;
	long next_wave_timer_ticks;
	short shared_lives_remaining;
	short enemies_alive;
	unsigned long active_skulls;
	long team_score;
	real active_multiplier;
	real set_vitality_scale;
	byte in_bonus_round;
	byte match_won;
	byte match_lost;
	byte generator_count;
	short gen_health[FIREFIGHT_MAX_GENERATORS];
	short gen_max_health[FIREFIGHT_MAX_GENERATORS];
	short gen_shield[FIREFIGHT_MAX_GENERATORS];
	short gen_max_shield[FIREFIGHT_MAX_GENERATORS];
	short gen_lockdown_ticks[FIREFIGHT_MAX_GENERATORS];
	byte gen_alive[FIREFIGHT_MAX_GENERATORS];
	short banner_type;
	short banner_data;
	short banner_timer_ticks;
	byte koth_active;
	byte koth_contested;
	byte active_wave_twist;
	byte active_bonus_style;
	short koth_hill_index;
	short koth_progress_ticks;
	short koth_target_ticks;
	real koth_hill_x;
	real koth_hill_y;
	real koth_hill_z;
	real koth_hill_radius;
	byte hvt_active;
	byte hvt_hp_pct;
	byte hvt_shd_pct;
	byte net_pad0;
	short hvt_title_id;
	short combo_tier;
	short combo_timer_ticks;
	real combo_multiplier;
	short versus_raider_lives_remaining;
	short director_budget;
	short director_skull_trap_id;
	short director_skull_trap_ticks;
	long player_score[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];
	short player_kills[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];
	short player_assists[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];
	unsigned short req_credits[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];
	byte esc_tier[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];
	byte esc_tier_kills[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];
};

struct firefight_net_player_entry
{
	byte slot;
	byte esc_tier;
	byte esc_tier_kills;
	byte pad;
	long score;
	short kills;
	short assists;
	unsigned short req_credits;
	short pad2;
};

struct firefight_net_packet_v2_header
{
	unsigned long magic;
	short current_set;
	short current_round;
	short current_wave;
	short phase_state;
	long phase_timer_ticks;
	long session_elapsed_ticks;
	long next_wave_timer_ticks;
	short shared_lives_remaining;
	short enemies_alive;
	unsigned long active_skulls;
	long team_score;
	real active_multiplier;
	real set_vitality_scale;
	byte in_bonus_round;
	byte match_won;
	byte match_lost;
	byte generator_count;
	short gen_health[FIREFIGHT_MAX_GENERATORS];
	short gen_max_health[FIREFIGHT_MAX_GENERATORS];
	short gen_shield[FIREFIGHT_MAX_GENERATORS];
	short gen_max_shield[FIREFIGHT_MAX_GENERATORS];
	short gen_lockdown_ticks[FIREFIGHT_MAX_GENERATORS];
	byte gen_alive[FIREFIGHT_MAX_GENERATORS];
	short banner_type;
	short banner_data;
	short banner_timer_ticks;
	byte koth_active;
	byte koth_contested;
	byte active_wave_twist;
	byte active_bonus_style;
	short koth_hill_index;
	short koth_progress_ticks;
	short koth_target_ticks;
	real koth_hill_x;
	real koth_hill_y;
	real koth_hill_z;
	real koth_hill_radius;
	byte hvt_active;
	byte hvt_hp_pct;
	byte hvt_shd_pct;
	byte net_pad0;
	short hvt_title_id;
	short combo_tier;
	short combo_timer_ticks;
	real combo_multiplier;
	short versus_raider_lives_remaining;
	short director_budget;
	short director_skull_trap_id;
	short director_skull_trap_ticks;
	byte player_entry_count;
	byte v2_pad[3];
};

/* Quantize continuous timers on the wire so distributed_checksum() stays stable between real changes. */
static long ff_quantize_down_ticks(long ticks)
{
	if (ticks <= 0)
		return 0;
	return ((ticks + TICKS_PER_SECOND - 1) / TICKS_PER_SECOND) * TICKS_PER_SECOND;
}

static void ff_sync_countdown_ticks(long *local_ticks, long incoming_ticks, boolean first)
{
	if (!local_ticks)
		return;
	if (first || incoming_ticks <= 0)
	{
		*local_ticks = MAX(0L, incoming_ticks);
		return;
	}
	if (*local_ticks <= 0 || labs(*local_ticks - incoming_ticks) > TICKS_PER_SECOND + 6)
		*local_ticks = incoming_ticks;
}

static void ff_sync_countdown_short(short *local_ticks, short incoming_ticks, boolean first)
{
	long val = *local_ticks;
	ff_sync_countdown_ticks(&val, (long)incoming_ticks, first);
	*local_ticks = (short)val;
}

/* ---------- public code */

long firefight_write_network_state(
	byte *buffer,
	long size)
{
	struct firefight_net_packet_v2_header hdr;
	struct firefight_net_player_entry entries[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];
	short entry_count = 0;
	short i;
	long total_size;

	if (!buffer || size < (long)sizeof(hdr))
		return 0;

	csmemset(&hdr, 0, sizeof(hdr));
	hdr.magic = FIREFIGHT_NET_V2_MAGIC;
	hdr.current_set = ff_state.current_set;
	hdr.current_round = ff_state.current_round;
	hdr.current_wave = ff_state.current_wave;
	hdr.phase_state = ff_state.phase_state;
	hdr.phase_timer_ticks = ff_quantize_down_ticks(ff_state.phase_timer_ticks);
	hdr.session_elapsed_ticks = (ff_state.session_elapsed_ticks / (5 * TICKS_PER_SECOND)) * (5 * TICKS_PER_SECOND);
	hdr.next_wave_timer_ticks = ff_quantize_down_ticks(ff_state.next_wave_timer_ticks);
	hdr.shared_lives_remaining = ff_state.shared_lives_remaining;
	hdr.enemies_alive = ff_state.enemies_alive;
	hdr.active_skulls = ff_state.active_skulls;
	hdr.team_score = ff_state.team_score;
	hdr.active_multiplier = ff_state.active_multiplier;
	hdr.set_vitality_scale = ff_state.set_vitality_scale;
	hdr.in_bonus_round = ff_state.in_bonus_round ? 1 : 0;
	hdr.match_won = ff_state.match_won ? 1 : 0;
	hdr.match_lost = ff_state.match_lost ? 1 : 0;
	hdr.generator_count = (byte)PIN(ff_state.generator_count, 0, FIREFIGHT_MAX_GENERATORS);

	for (i = 0; i < FIREFIGHT_MAX_GENERATORS; i++)
	{
		hdr.gen_health[i] = ff_state.generators[i].health;
		hdr.gen_max_health[i] = ff_state.generators[i].max_health;
		hdr.gen_shield[i] = ff_state.generators[i].shield;
		hdr.gen_max_shield[i] = ff_state.generators[i].max_shield;
		hdr.gen_lockdown_ticks[i] = (short)ff_quantize_down_ticks(ff_state.generators[i].lockdown_ticks);
		hdr.gen_alive[i] = ff_state.generators[i].alive ? 1 : 0;
	}

	hdr.banner_type = ff_state.banner_type;
	hdr.banner_data = ff_state.banner_data;
	hdr.banner_timer_ticks = (short)ff_quantize_down_ticks(ff_state.banner_timer_ticks);

	hdr.koth_active = ff_state.koth_active ? 1 : 0;
	hdr.koth_contested = ff_state.koth_contested ? 1 : 0;
	hdr.active_wave_twist = ff_state.active_wave_twist;
	hdr.active_bonus_style = ff_state.active_bonus_style;
	hdr.koth_hill_index = ff_state.koth_hill_index;
	hdr.koth_progress_ticks = (short)((ff_state.koth_progress_ticks / TICKS_PER_SECOND) * TICKS_PER_SECOND);
	hdr.koth_target_ticks = ff_state.koth_target_ticks;
	hdr.koth_hill_x = ff_state.koth_hill_pos.x;
	hdr.koth_hill_y = ff_state.koth_hill_pos.y;
	hdr.koth_hill_z = ff_state.koth_hill_pos.z;
	hdr.koth_hill_radius = ff_state.koth_hill_radius;
	hdr.hvt_active = ff_state.hvt_active ? 1 : 0;
	hdr.hvt_title_id = ff_state.hvt_title_id;
	hdr.hvt_hp_pct = (byte)PIN((long)(ff_state.hvt_hp_frac * 100.0f + 0.5f), 0L, 100L);
	hdr.hvt_shd_pct = (byte)PIN((long)(ff_state.hvt_shd_frac * 100.0f + 0.5f), 0L, 100L);
	hdr.combo_tier = ff_state.combo_tier;
	hdr.combo_timer_ticks = (short)ff_quantize_down_ticks(ff_state.combo_timer_ticks);
	hdr.combo_multiplier = ff_state.combo_multiplier;
	hdr.versus_raider_lives_remaining = ff_state.versus_raider_lives_remaining;
	hdr.director_budget = ff_state.director_budget;
	hdr.director_skull_trap_id = ff_state.director_skull_trap_id;
	hdr.director_skull_trap_ticks = (short)ff_quantize_down_ticks(ff_state.director_skull_trap_ticks);

	for (i = 0; i < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; i++)
	{
		boolean slot_active = FALSE;
		if (player_data && player_data->valid && i < player_data->maximum_count)
		{
			struct datum_header const *dh = (struct datum_header const *)((byte const *)player_data->data +
				player_data->size * i);
			if (dh && dh->identifier != 0)
				slot_active = TRUE;
		}
		if (!slot_active &&
			ff_state.player_stats[i].score == 0 &&
			ff_state.player_stats[i].kills == 0 &&
			ff_state.player_stats[i].assists == 0 &&
			ff_state.req_credits[i] == 0 &&
			ff_state.esc_tier[i] == 0 &&
			ff_state.esc_tier_kills[i] == 0)
		{
			continue;
		}
		if ((long)sizeof(hdr) + ((long)entry_count + 1L) * (long)sizeof(entries[0]) > size)
			break;
		csmemset(&entries[entry_count], 0, sizeof(entries[entry_count]));
		entries[entry_count].slot = (byte)i;
		entries[entry_count].esc_tier = (byte)PIN(ff_state.esc_tier[i], 0, 20);
		entries[entry_count].esc_tier_kills = (byte)PIN(ff_state.esc_tier_kills[i], 0, 255);
		entries[entry_count].score = ff_state.player_stats[i].score;
		entries[entry_count].kills = ff_state.player_stats[i].kills;
		entries[entry_count].assists = ff_state.player_stats[i].assists;
		entries[entry_count].req_credits = (unsigned short)PIN(ff_state.req_credits[i], 0L, 65535L);
		entry_count++;
	}

	hdr.player_entry_count = (byte)entry_count;
	total_size = (long)sizeof(hdr) + (long)entry_count * (long)sizeof(entries[0]);
	csmemcpy(buffer, &hdr, sizeof(hdr));
	if (entry_count > 0)
		csmemcpy(buffer + sizeof(hdr), entries, (size_t)entry_count * sizeof(entries[0]));
	return total_size;
}

boolean firefight_read_network_state(
	byte const *buffer,
	long size,
	boolean first)
{
	short i;

	if (!buffer)
		return FALSE;

	if (size >= (long)sizeof(struct firefight_net_packet_v2_header))
	{
		struct firefight_net_packet_v2_header hdr;
		csmemcpy(&hdr, buffer, sizeof(hdr));
		if (hdr.magic == FIREFIGHT_NET_V2_MAGIC)
		{
			long expected_size = (long)sizeof(hdr) + (long)hdr.player_entry_count * (long)sizeof(struct firefight_net_player_entry);
			if (size < expected_size)
				return FALSE;

			ff_state.current_set = hdr.current_set;
			ff_state.current_round = hdr.current_round;
			ff_state.current_wave = hdr.current_wave;
			ff_state.phase_state = hdr.phase_state;
			ff_sync_countdown_ticks(&ff_state.phase_timer_ticks, hdr.phase_timer_ticks, first);
			if (first || labs(ff_state.session_elapsed_ticks - hdr.session_elapsed_ticks) > 6 * TICKS_PER_SECOND)
				ff_state.session_elapsed_ticks = hdr.session_elapsed_ticks;
			ff_sync_countdown_ticks(&ff_state.next_wave_timer_ticks, hdr.next_wave_timer_ticks, first);
			ff_state.shared_lives_remaining = hdr.shared_lives_remaining;
			ff_state.enemies_alive = hdr.enemies_alive;
			ff_state.active_skulls = hdr.active_skulls;
			ff_state.team_score = hdr.team_score;
			ff_state.active_multiplier = hdr.active_multiplier;
			ff_state.set_vitality_scale = hdr.set_vitality_scale;
			ff_state.in_bonus_round = hdr.in_bonus_round != 0;
			ff_state.match_won = hdr.match_won != 0;
			ff_state.match_lost = hdr.match_lost != 0;
			ff_state.generator_count = PIN(hdr.generator_count, 0, FIREFIGHT_MAX_GENERATORS);
			ff_state.generators_alive = 0;

			for (i = 0; i < FIREFIGHT_MAX_GENERATORS; i++)
			{
				ff_state.generators[i].health = hdr.gen_health[i];
				ff_state.generators[i].max_health = hdr.gen_max_health[i];
				ff_state.generators[i].shield = hdr.gen_shield[i];
				ff_state.generators[i].max_shield = hdr.gen_max_shield[i];
				ff_sync_countdown_short(&ff_state.generators[i].lockdown_ticks, hdr.gen_lockdown_ticks[i], first);
				ff_state.generators[i].alive = hdr.gen_alive[i] != 0;
				ff_state.generators[i].active = (i < ff_state.generator_count);
				if (ff_state.generators[i].active && ff_state.generators[i].alive)
					ff_state.generators_alive++;
			}

			if (hdr.banner_timer_ticks > 0 && hdr.banner_type != _ff_banner_none)
			{
				if (first ||
					hdr.banner_type != ff_state.banner_type ||
					hdr.banner_data != ff_state.banner_data ||
					ff_state.banner_timer_ticks <= 0 ||
					labs((long)ff_state.banner_timer_ticks - (long)hdr.banner_timer_ticks) > TICKS_PER_SECOND + 6)
				{
					ff_state.banner_type = hdr.banner_type;
					ff_state.banner_data = hdr.banner_data;
					ff_state.banner_timer_ticks = hdr.banner_timer_ticks;
				}
			}

			ff_state.koth_active = hdr.koth_active != 0;
			ff_state.koth_contested = hdr.koth_contested != 0;
			ff_state.active_wave_twist = hdr.active_wave_twist;
			ff_state.active_bonus_style = hdr.active_bonus_style;
			ff_state.koth_hill_index = hdr.koth_hill_index;
			ff_state.koth_progress_ticks = hdr.koth_progress_ticks;
			ff_state.koth_target_ticks = hdr.koth_target_ticks;
			ff_state.koth_hill_pos.x = hdr.koth_hill_x;
			ff_state.koth_hill_pos.y = hdr.koth_hill_y;
			ff_state.koth_hill_pos.z = hdr.koth_hill_z;
			ff_state.koth_hill_radius = hdr.koth_hill_radius;
			ff_state.hvt_active = hdr.hvt_active != 0;
			ff_state.hvt_title_id = hdr.hvt_title_id;
			ff_state.hvt_hp_frac = (real)hdr.hvt_hp_pct / 100.0f;
			ff_state.hvt_shd_frac = (real)hdr.hvt_shd_pct / 100.0f;
			ff_state.combo_tier = hdr.combo_tier;
			ff_sync_countdown_short(&ff_state.combo_timer_ticks, hdr.combo_timer_ticks, first);
			ff_state.combo_multiplier = hdr.combo_multiplier;
			ff_state.versus_raider_lives_remaining = hdr.versus_raider_lives_remaining;
			ff_state.director_budget = hdr.director_budget;
			ff_state.director_skull_trap_id = hdr.director_skull_trap_id;
			ff_sync_countdown_short(&ff_state.director_skull_trap_ticks, hdr.director_skull_trap_ticks, first);

			for (i = 0; i < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; i++)
			{
				ff_state.player_stats[i].score = 0;
				ff_state.player_stats[i].kills = 0;
				ff_state.player_stats[i].assists = 0;
				ff_state.req_credits[i] = 0;
				ff_state.esc_tier[i] = 0;
				ff_state.esc_tier_kills[i] = 0;
			}
			for (i = 0; i < (short)hdr.player_entry_count; i++)
			{
				struct firefight_net_player_entry pe;
				csmemcpy(&pe, buffer + sizeof(hdr) + (size_t)i * sizeof(pe), sizeof(pe));
				if (pe.slot < HALO_PORT_MAXIMUM_NETWORK_PLAYERS)
				{
					ff_state.player_stats[pe.slot].score = pe.score;
					ff_state.player_stats[pe.slot].kills = pe.kills;
					ff_state.player_stats[pe.slot].assists = pe.assists;
					ff_state.req_credits[pe.slot] = pe.req_credits;
					ff_state.esc_tier[pe.slot] = (short)pe.esc_tier;
					ff_state.esc_tier_kills[pe.slot] = (short)pe.esc_tier_kills;
				}
			}
			return TRUE;
		}
	}

	if (size < (long)sizeof(struct firefight_net_packet))
		return FALSE;

	{
		struct firefight_net_packet pkt;
		csmemcpy(&pkt, buffer, sizeof(pkt));

		ff_state.current_set = pkt.current_set;
		ff_state.current_round = pkt.current_round;
		ff_state.current_wave = pkt.current_wave;
		ff_state.phase_state = pkt.phase_state;
		ff_state.phase_timer_ticks = pkt.phase_timer_ticks;
		ff_state.session_elapsed_ticks = pkt.session_elapsed_ticks;
		ff_state.next_wave_timer_ticks = pkt.next_wave_timer_ticks;
		ff_state.shared_lives_remaining = pkt.shared_lives_remaining;
		ff_state.enemies_alive = pkt.enemies_alive;
		ff_state.active_skulls = pkt.active_skulls;
		ff_state.team_score = pkt.team_score;
		ff_state.active_multiplier = pkt.active_multiplier;
		ff_state.set_vitality_scale = pkt.set_vitality_scale;
		ff_state.in_bonus_round = pkt.in_bonus_round != 0;
		ff_state.match_won = pkt.match_won != 0;
		ff_state.match_lost = pkt.match_lost != 0;
		ff_state.generator_count = PIN(pkt.generator_count, 0, FIREFIGHT_MAX_GENERATORS);
		ff_state.generators_alive = 0;

		for (i = 0; i < FIREFIGHT_MAX_GENERATORS; i++)
		{
			ff_state.generators[i].health = pkt.gen_health[i];
			ff_state.generators[i].max_health = pkt.gen_max_health[i];
			ff_state.generators[i].shield = pkt.gen_shield[i];
			ff_state.generators[i].max_shield = pkt.gen_max_shield[i];
			ff_state.generators[i].lockdown_ticks = pkt.gen_lockdown_ticks[i];
			ff_state.generators[i].alive = pkt.gen_alive[i] != 0;
			ff_state.generators[i].active = (i < ff_state.generator_count);
			if (ff_state.generators[i].active && ff_state.generators[i].alive)
				ff_state.generators_alive++;
		}

		if (pkt.banner_timer_ticks > 0 && pkt.banner_type != _ff_banner_none)
		{
			ff_state.banner_type = pkt.banner_type;
			ff_state.banner_data = pkt.banner_data;
			ff_state.banner_timer_ticks = pkt.banner_timer_ticks;
		}

		ff_state.koth_active = pkt.koth_active != 0;
		ff_state.koth_contested = pkt.koth_contested != 0;
		ff_state.active_wave_twist = pkt.active_wave_twist;
		ff_state.active_bonus_style = pkt.active_bonus_style;
		ff_state.koth_hill_index = pkt.koth_hill_index;
		ff_state.koth_progress_ticks = pkt.koth_progress_ticks;
		ff_state.koth_target_ticks = pkt.koth_target_ticks;
		ff_state.koth_hill_pos.x = pkt.koth_hill_x;
		ff_state.koth_hill_pos.y = pkt.koth_hill_y;
		ff_state.koth_hill_pos.z = pkt.koth_hill_z;
		ff_state.koth_hill_radius = pkt.koth_hill_radius;
		ff_state.hvt_active = pkt.hvt_active != 0;
		ff_state.hvt_title_id = pkt.hvt_title_id;
		ff_state.hvt_hp_frac = (real)pkt.hvt_hp_pct / 100.0f;
		ff_state.hvt_shd_frac = (real)pkt.hvt_shd_pct / 100.0f;
		ff_state.combo_tier = pkt.combo_tier;
		ff_state.combo_timer_ticks = pkt.combo_timer_ticks;
		ff_state.combo_multiplier = pkt.combo_multiplier;
		ff_state.versus_raider_lives_remaining = pkt.versus_raider_lives_remaining;
		ff_state.director_budget = pkt.director_budget;
		ff_state.director_skull_trap_id = pkt.director_skull_trap_id;
		ff_state.director_skull_trap_ticks = pkt.director_skull_trap_ticks;

		for (i = 0; i < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; i++)
		{
			ff_state.player_stats[i].score = pkt.player_score[i];
			ff_state.player_stats[i].kills = pkt.player_kills[i];
			ff_state.player_stats[i].assists = pkt.player_assists[i];
			ff_state.req_credits[i] = pkt.req_credits[i];
			ff_state.esc_tier[i] = (short)pkt.esc_tier[i];
			ff_state.esc_tier_kills[i] = (short)pkt.esc_tier_kills[i];
		}
	}

	return TRUE;
}

long game_engine_firefight_write_network_state(
	byte *buffer,
	long size)
{
	return firefight_write_network_state(buffer, size);
}

boolean game_engine_firefight_read_network_state(
	byte const *buffer,
	long size,
	boolean first)
{
	return firefight_read_network_state(buffer, size, first);
}

struct ff_chat_cmd_packet
{
	struct distributed_message_header header;
	byte player_index;
	byte flags;
	byte pad[2];
	char text[64];
};

void firefight_network_send_client_command(char const *text)
{
	struct ff_chat_cmd_packet pkt;
	if (!text || !text[0])
		return;
	csmemset(&pkt, 0, sizeof(pkt));
	pkt.player_index = 0;
	pkt.flags = 0;
	snprintf(pkt.text, sizeof(pkt.text), "%s", text);
	distributed_send(&pkt, _distributed_message_chat_up, 1, sizeof(pkt), _distributed_to_host_reliably);
}

int firefight_network_intercept_chat_packet(long machine_index, char const *text, int is_from_client_to_host)
{
	if (!text || text[0] != '!' || text[1] != 'F' || text[2] != 'F')
		return 0;

	if (!is_from_client_to_host || game_connection() != _game_connection_network_server)
		return 1;

	if (strncmp(text, "!FFREQ:", 7) == 0)
	{
		int tab = 0, item = 0;
		if (sscanf(text + 7, "%d:%d", &tab, &item) == 2 && player_data)
		{
			struct data_iterator iter;
			struct player_datum *p;
			data_iterator_new(&iter, player_data);
			while ((p = (struct player_datum *)data_iterator_next(&iter)) != NULL)
			{
				short slot = (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(iter.datum_index);
				if (slot >= 0 && slot < HALO_PORT_MAXIMUM_NETWORK_PLAYERS &&
					distributed_machine_has_player(machine_index, slot))
				{
					firefight_handle_req_purchase(
						iter.datum_index,
						(short)tab,
						(short)item);
					break;
				}
			}
		}
		return 1;
	}

	if (strncmp(text, "!FFDIR:", 7) == 0)
	{
		int act = 0;
		float x = 0.0f, y = 0.0f, z = 0.0f;
		if (sscanf(text + 7, "%d:%f:%f:%f", &act, &x, &y, &z) == 4 && player_data)
		{
			boolean authorized = FALSE;
			short total_p = 0;
			struct data_iterator iter;
			struct player_datum *p;
			data_iterator_new(&iter, player_data);
			while ((p = (struct player_datum *)data_iterator_next(&iter)) != NULL)
			{
				if (!p->quit_out_of_game)
					total_p++;
			}
			data_iterator_new(&iter, player_data);
			while ((p = (struct player_datum *)data_iterator_next(&iter)) != NULL)
			{
				short slot = (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(iter.datum_index);
				if (slot >= 0 && slot < HALO_PORT_MAXIMUM_NETWORK_PLAYERS &&
					distributed_machine_has_player(machine_index, slot) &&
					(p->team_index == 1 || total_p <= 1))
				{
					authorized = TRUE;
					break;
				}
			}
			if (authorized)
				firefight_handle_director_command((short)act, (real)x, (real)y, (real)z);
		}
		return 1;
	}

	return 1;
}
