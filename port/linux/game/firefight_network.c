/*
FIREFIGHT_NETWORK.C

Host -> Client Firefight state synchronization:
- Synchronizes Set, Round, Wave, Phase, Session Elapsed Time, Next Wave Timer,
  Shared Lives Pool, Active Skulls, Team Score, Enemies Alive, Generator Health/Shield/Lockdown,
  and Per-Player Scores/Kills/Assists.
*/

#include <stdio.h>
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

/* ---------- public code */

long firefight_write_network_state(
	byte *buffer,
	long size)
{
	struct firefight_net_packet pkt;
	short i;

	if (!buffer || size < (long)sizeof(pkt))
		return 0;

	csmemset(&pkt, 0, sizeof(pkt));
	pkt.current_set = ff_state.current_set;
	pkt.current_round = ff_state.current_round;
	pkt.current_wave = ff_state.current_wave;
	pkt.phase_state = ff_state.phase_state;
	pkt.phase_timer_ticks = ff_state.phase_timer_ticks;
	pkt.session_elapsed_ticks = ff_state.session_elapsed_ticks;
	pkt.next_wave_timer_ticks = ff_state.next_wave_timer_ticks;
	pkt.shared_lives_remaining = ff_state.shared_lives_remaining;
	pkt.enemies_alive = ff_state.enemies_alive;
	pkt.active_skulls = ff_state.active_skulls;
	pkt.team_score = ff_state.team_score;
	pkt.active_multiplier = ff_state.active_multiplier;
	pkt.set_vitality_scale = ff_state.set_vitality_scale;
	pkt.in_bonus_round = ff_state.in_bonus_round ? 1 : 0;
	pkt.match_won = ff_state.match_won ? 1 : 0;
	pkt.match_lost = ff_state.match_lost ? 1 : 0;
	pkt.generator_count = (byte)PIN(ff_state.generator_count, 0, FIREFIGHT_MAX_GENERATORS);

	for (i = 0; i < FIREFIGHT_MAX_GENERATORS; i++)
	{
		pkt.gen_health[i] = ff_state.generators[i].health;
		pkt.gen_max_health[i] = ff_state.generators[i].max_health;
		pkt.gen_shield[i] = ff_state.generators[i].shield;
		pkt.gen_max_shield[i] = ff_state.generators[i].max_shield;
		pkt.gen_lockdown_ticks[i] = ff_state.generators[i].lockdown_ticks;
		pkt.gen_alive[i] = ff_state.generators[i].alive ? 1 : 0;
	}

	pkt.banner_type = ff_state.banner_type;
	pkt.banner_data = ff_state.banner_data;
	pkt.banner_timer_ticks = ff_state.banner_timer_ticks;

	pkt.koth_active = ff_state.koth_active ? 1 : 0;
	pkt.koth_contested = ff_state.koth_contested ? 1 : 0;
	pkt.active_wave_twist = ff_state.active_wave_twist;
	pkt.active_bonus_style = ff_state.active_bonus_style;
	pkt.koth_hill_index = ff_state.koth_hill_index;
	pkt.koth_progress_ticks = ff_state.koth_progress_ticks;
	pkt.koth_target_ticks = ff_state.koth_target_ticks;
	pkt.koth_hill_x = ff_state.koth_hill_pos.x;
	pkt.koth_hill_y = ff_state.koth_hill_pos.y;
	pkt.koth_hill_z = ff_state.koth_hill_pos.z;
	pkt.koth_hill_radius = ff_state.koth_hill_radius;
	pkt.hvt_active = ff_state.hvt_active ? 1 : 0;
	pkt.hvt_title_id = ff_state.hvt_title_id;
	pkt.hvt_hp_pct = (byte)PIN((long)(ff_state.hvt_hp_frac * 100.0f + 0.5f), 0L, 100L);
	pkt.hvt_shd_pct = (byte)PIN((long)(ff_state.hvt_shd_frac * 100.0f + 0.5f), 0L, 100L);
	pkt.combo_tier = ff_state.combo_tier;
	pkt.combo_timer_ticks = ff_state.combo_timer_ticks;
	pkt.combo_multiplier = ff_state.combo_multiplier;
	pkt.versus_raider_lives_remaining = ff_state.versus_raider_lives_remaining;
	pkt.director_budget = ff_state.director_budget;
	pkt.director_skull_trap_id = ff_state.director_skull_trap_id;
	pkt.director_skull_trap_ticks = ff_state.director_skull_trap_ticks;

	for (i = 0; i < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; i++)
	{
		pkt.player_score[i] = ff_state.player_stats[i].score;
		pkt.player_kills[i] = ff_state.player_stats[i].kills;
		pkt.player_assists[i] = ff_state.player_stats[i].assists;
		pkt.req_credits[i] = (unsigned short)PIN(ff_state.req_credits[i], 0L, 65535L);
		pkt.esc_tier[i] = (byte)PIN(ff_state.esc_tier[i], 0, 20);
		pkt.esc_tier_kills[i] = (byte)PIN(ff_state.esc_tier_kills[i], 0, 255);
	}

	csmemcpy(buffer, &pkt, sizeof(pkt));
	return (long)sizeof(pkt);
}

boolean firefight_read_network_state(
	byte const *buffer,
	long size,
	boolean first)
{
	struct firefight_net_packet pkt;
	short i;

	(void)first;
	if (!buffer || size < (long)sizeof(pkt))
		return FALSE;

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
