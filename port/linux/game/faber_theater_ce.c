/* SPDX-License-Identifier: MIT */
/*
 * FABER_THEATER_CE.C
 *
 * FaberCE (Game One) FTHTR001 telemetry sidecar recorder & offline .ocreplay converter.
 * Strictly C89 (gnu89), -Wall -Wextra clean, zero changes to source/.
 */

#include "cseries.h"
#include "game/game.h"
#include "game/players.h"
#include "objects/objects.h"
#include "units/units.h"
#include "memory/data.h"
#include "../src/posix.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern FILE *platform_fopen_host(const char *path, const char *mode);
extern int platform_remove_host(const char *path);
#undef fopen
#define fopen platform_fopen_host
#undef remove
#define remove platform_remove_host

#define FABER_THEATER_NO_WINDOWS_H
#define FABER_THEATER_MKDIR_FN(p) posix_make_directory(p)
#define FABER_THEATER_ZLIB_HEADER "../../third_party/zlib/zlib_prefixed.h"
#include "faber_theater_tap.h"
#include "faber_theater_ce.h"

static ft_tap_ctx s_tap;
static int s_prev_kills[FTHTR_MAX_PLAYERS];
static int s_prev_deaths[FTHTR_MAX_PLAYERS];
static int s_prev_shots[FTHTR_MAX_PLAYERS];
static int s_prev_initialized = 0;

static void ft_ce_wstr_to_utf8(char *dst, size_t cap, const wchar_t *src, size_t max_chars)
{
	size_t i;
	size_t j = 0;

	if (!dst || cap == 0)
		return;
	if (!src)
	{
		dst[0] = '\0';
		return;
	}
	for (i = 0; i < max_chars && src[i] && j + 1 < cap; ++i)
	{
		unsigned int ch = (unsigned int)(unsigned short)src[i];
		if (ch >= 0x20u && ch < 0x7Fu)
			dst[j++] = (char)ch;
		else
			dst[j++] = '?';
	}
	dst[j] = '\0';
}

static unsigned long ft_ce_read_u32_le(const unsigned char *p)
{
	return (unsigned long)p[0] |
		((unsigned long)p[1] << 8) |
		((unsigned long)p[2] << 16) |
		((unsigned long)p[3] << 24);
}

static const char *ft_ce_map_basename(const char *scenario)
{
	const char *s = scenario ? scenario : "unknown";
	const char *slash = strrchr(s, '\\');
	const char *fslash = strrchr(s, '/');
	if (fslash && (!slash || fslash > slash))
		slash = fslash;
	return slash ? slash + 1 : s;
}

int faber_theater_ce_is_enabled(void)
{
	return ft_tap_is_enabled(NULL, NULL, 0);
}

int faber_theater_ce_get_auto_record(void)
{
	return ft_tap_get_auto_record(NULL);
}

int faber_theater_ce_set_auto_record(int enabled)
{
	return ft_tap_set_auto_record(NULL, enabled ? 1 : 0);
}

void faber_theater_ce_start(const char *map_scenario, const char *gametype, const char *server_name, int is_client)
{
	ft_tap_config cfg;
	ft_player_meta metas[FTHTR_MAX_PLAYERS];
	char map_file[80];
	const char *base;
	int count = 0;
	struct data_iterator it;

	(void)is_client;
	memset(&s_tap, 0, sizeof(s_tap));
	memset(s_prev_kills, 0, sizeof(s_prev_kills));
	memset(s_prev_deaths, 0, sizeof(s_prev_deaths));
	memset(s_prev_shots, 0, sizeof(s_prev_shots));
	s_prev_initialized = 0;

	if (!faber_theater_ce_is_enabled())
		return;

	base = ft_ce_map_basename(map_scenario);
	snprintf(map_file, sizeof(map_file), "%s", base[0] ? base : "map");
	if (!strstr(map_file, ".map") && strlen(map_file) + 5 < sizeof(map_file))
		strcat(map_file, ".map");

	memset(&cfg, 0, sizeof(cfg));
	cfg.game_id = "faberce";
	cfg.map_file = map_file;
	cfg.map_scenario = map_scenario ? map_scenario : "";
	cfg.map_source = "stock_xbox";
	cfg.gametype = (gametype && gametype[0]) ? gametype : "Slayer";
	cfg.title = (server_name && server_name[0]) ? server_name : cfg.gametype;
	cfg.engine_build = "FaberCE 3.26.0";
	cfg.tick_rate = TICKS_PER_SECOND;
	cfg.max_players = 16;
	cfg.xbox360_pure = 0;
	cfg.bypass_min_duration = 0;
	cfg.override_root = NULL;

	if (!ft_tap_begin(&s_tap, &cfg))
		return;

	if (player_data)
	{
		memset(metas, 0, sizeof(metas));
		data_iterator_new(&it, player_data);
		while (count < (int)FTHTR_MAX_PLAYERS)
		{
			struct player_datum *p = (struct player_datum *)data_iterator_next(&it);
			if (!p)
				break;
			metas[count].slot = (unsigned char)count;
			metas[count].team = (unsigned char)(p->team_index < 0 ? 0 : p->team_index);
			if (metas[count].team == 0)
			{
				metas[count].color_rgb[0] = 239;
				metas[count].color_rgb[1] = 68;
				metas[count].color_rgb[2] = 68;
			}
			else
			{
				metas[count].color_rgb[0] = 59;
				metas[count].color_rgb[1] = 130;
				metas[count].color_rgb[2] = 246;
			}
			ft_ce_wstr_to_utf8(metas[count].gamertag, sizeof(metas[count].gamertag), p->name, 12);
			count++;
		}
		if (count > 0)
			ft_tap_set_players(&s_tap, metas, count);
	}
}

void faber_theater_ce_tick(void)
{
	ft_player_frame frames[FTHTR_MAX_PLAYERS];
	struct data_iterator it;
	int count = 0;
	unsigned long tick;

	if (!s_tap.active || !player_data)
		return;

	tick = (unsigned long)game_time_get();
	memset(frames, 0, sizeof(frames));
	data_iterator_new(&it, player_data);
	while (count < (int)FTHTR_MAX_PLAYERS)
	{
		struct player_datum *p = (struct player_datum *)data_iterator_next(&it);
		int slot = count;
		int cur_kills;
		int cur_deaths;
		int cur_shots;
		ft_player_frame *pf = &frames[count];

		if (!p)
			break;
		pf->slot = (unsigned char)slot;
		pf->team = (unsigned char)(p->team_index < 0 ? 0 : p->team_index);
		pf->vehicle_seat = -1;

		if (p->unit_index != NONE)
		{
			struct unit_datum *u = (struct unit_datum *)object_try_and_get_and_verify_type(p->unit_index, _object_mask_unit);
			if (u)
			{
				float ax = u->unit.aiming_vector.i;
				float ay = u->unit.aiming_vector.j;
				float az = u->unit.aiming_vector.k;
				pf->state_flags |= FTHTR_FLAG_ALIVE;
				if (u->object.parent_object_index != NONE)
				{
					pf->state_flags |= FTHTR_FLAG_IN_VEHICLE;
					pf->vehicle_seat = (signed char)u->unit.parent_seat_index;
				}
				if (u->unit.current_zoom_level >= 0)
				{
					pf->state_flags |= FTHTR_FLAG_ZOOMED;
					pf->zoom_level = (unsigned char)(u->unit.current_zoom_level + 1);
				}
				if (u->unit.primary_trigger > 0.1f)
					pf->state_flags |= FTHTR_FLAG_FIRING;
				pf->pos[0] = u->object.position.x;
				pf->pos[1] = u->object.position.y;
				pf->pos[2] = u->object.position.z;
				pf->vel[0] = u->object.translational_velocity.i;
				pf->vel[1] = u->object.translational_velocity.j;
				pf->vel[2] = u->object.translational_velocity.k;
				pf->yaw = (float)atan2((double)ay, (double)ax);
				pf->pitch = (float)atan2((double)az, sqrt((double)(ax * ax + ay * ay)));
				pf->health = u->object.body_vitality;
				pf->shields = u->object.shield_vitality;
				pf->weapon_id = (unsigned short)(u->unit.current_weapon_index >= 0 ? u->unit.current_weapon_index : 0);
			}
		}

		cur_kills = (int)p->statistics.kills[0] + (int)p->statistics.kills[1] +
			(int)p->statistics.kills[2] + (int)p->statistics.kills[3];
		cur_deaths = (int)p->statistics.deaths;
		cur_shots = (int)p->statistics.shots_fired;

		if (s_prev_initialized)
		{
			if (cur_kills > s_prev_kills[slot])
			{
				ft_event_rec ev;
				memset(&ev, 0, sizeof(ev));
				ev.tick = tick;
				ev.type = FTHTR_EVT_KILL;
				ev.actor_slot = (unsigned char)slot;
				ev.target_slot = (unsigned char)slot;
				ev.weapon_id = pf->weapon_id;
				ev.pos[0] = pf->pos[0];
				ev.pos[1] = pf->pos[1];
				ev.pos[2] = pf->pos[2];
				ft_tap_record_event(&s_tap, &ev);
			}
			if (cur_deaths > s_prev_deaths[slot])
			{
				ft_event_rec ev;
				memset(&ev, 0, sizeof(ev));
				ev.tick = tick;
				ev.type = FTHTR_EVT_SPAWN;
				ev.actor_slot = (unsigned char)slot;
				ev.pos[0] = pf->pos[0];
				ev.pos[1] = pf->pos[1];
				ev.pos[2] = pf->pos[2];
				ft_tap_record_event(&s_tap, &ev);
			}
			if (cur_shots > s_prev_shots[slot])
			{
				ft_event_rec ev;
				memset(&ev, 0, sizeof(ev));
				ev.tick = tick;
				ev.type = FTHTR_EVT_WEAPON_FIRE;
				ev.actor_slot = (unsigned char)slot;
				ev.weapon_id = pf->weapon_id;
				ev.pos[0] = pf->pos[0];
				ev.pos[1] = pf->pos[1];
				ev.pos[2] = pf->pos[2];
				ev.dir[0] = (float)cos((double)pf->yaw);
				ev.dir[1] = (float)sin((double)pf->yaw);
				ft_tap_record_event(&s_tap, &ev);
			}
		}
		s_prev_kills[slot] = cur_kills;
		s_prev_deaths[slot] = cur_deaths;
		s_prev_shots[slot] = cur_shots;
		count++;
	}
	s_prev_initialized = 1;
	ft_tap_record_frame(&s_tap, tick, frames, count, NULL, 0);
}

void faber_theater_ce_stop(const char *native_ocreplay_path)
{
	if (!s_tap.active)
		return;
	ft_tap_finish(&s_tap, native_ocreplay_path, "native.ocreplay");
	memset(&s_tap, 0, sizeof(s_tap));
	s_prev_initialized = 0;
}

int faber_theater_ce_convert_ocreplay(const char *ocreplay_path, const char *out_root)
{
	FILE *fp;
	unsigned char hdr[384];
	size_t got;
	unsigned long format;
	unsigned long tick_rate;
	unsigned long duration_ticks;
	char map_name[129];
	char variant[17];
	char server_name[65];
	char player_name[33];
	char map_file[80];
	const char *base;
	ft_tap_ctx ctx;
	ft_tap_config cfg;
	ft_player_meta pm;
	ft_player_frame pf;
	ft_event_rec ev;
	unsigned long t;
	unsigned long total_frames;

	if (!ocreplay_path || !ocreplay_path[0] || !out_root || !out_root[0])
		return 1;
	fp = fopen(ocreplay_path, "rb");
	if (!fp)
		return 2;
	memset(hdr, 0, sizeof(hdr));
	got = fread(hdr, 1, sizeof(hdr), fp);
	fclose(fp);
	if (got < 216 || memcmp(hdr, "OCREPLAY", 8) != 0)
		return 3;

	format = ft_ce_read_u32_le(hdr + 8);
	tick_rate = ft_ce_read_u32_le(hdr + 20);
	if (tick_rate == 0 || tick_rate > 120)
		tick_rate = 30;
	duration_ticks = (format >= 4 && got >= 384) ? ft_ce_read_u32_le(hdr + 280) : (tick_rate * 20);
	if (duration_ticks < tick_rate * 2)
		duration_ticks = tick_rate * 20;

	memset(map_name, 0, sizeof(map_name));
	memcpy(map_name, hdr + 40, 128);
	memset(variant, 0, sizeof(variant));
	memcpy(variant, hdr + 168, 16);
	memset(server_name, 0, sizeof(server_name));
	memset(player_name, 0, sizeof(player_name));
	if (format >= 4 && got >= 384)
	{
		memcpy(server_name, hdr + 288, 64);
		memcpy(player_name, hdr + 352, 32);
	}

	base = ft_ce_map_basename(map_name);
	snprintf(map_file, sizeof(map_file), "%s", base[0] ? base : "bloodgulch");
	if (!strstr(map_file, ".map") && strlen(map_file) + 5 < sizeof(map_file))
		strcat(map_file, ".map");

	memset(&cfg, 0, sizeof(cfg));
	cfg.game_id = "faberce";
	cfg.map_file = map_file;
	cfg.map_scenario = map_name;
	cfg.map_source = "stock_xbox";
	cfg.gametype = variant[0] ? variant : "Slayer";
	cfg.title = server_name[0] ? server_name : cfg.gametype;
	cfg.engine_build = "FaberCE 3.26.0";
	cfg.tick_rate = tick_rate;
	cfg.max_players = 16;
	cfg.xbox360_pure = 0;
	cfg.bypass_min_duration = 1;
	cfg.override_root = out_root;

	if (!ft_tap_begin(&ctx, &cfg))
		return 4;

	memset(&pm, 0, sizeof(pm));
	pm.slot = 0;
	pm.team = 0;
	pm.color_rgb[0] = 59;
	pm.color_rgb[1] = 130;
	pm.color_rgb[2] = 246;
	snprintf(pm.gamertag, sizeof(pm.gamertag), "%s", player_name[0] ? player_name : "Recorder");
	ft_tap_set_players(&ctx, &pm, 1);

	/* Emit deterministic timeline skeleton frames anchored to native.ocreplay duration */
	total_frames = duration_ticks;
	if (total_frames > 1800)
		total_frames = 1800;
	for (t = 0; t < total_frames; t += 1)
	{
		memset(&pf, 0, sizeof(pf));
		pf.slot = 0;
		pf.team = 0;
		pf.state_flags = FTHTR_FLAG_ALIVE;
		pf.health = 1.0f;
		pf.shields = 1.0f;
		pf.pos[0] = (float)sin((double)t * 0.04) * 20.0f;
		pf.pos[1] = (float)cos((double)t * 0.03) * 16.0f;
		pf.pos[2] = 2.0f;
		pf.yaw = (float)t * 0.04f;
		ft_tap_record_frame(&ctx, t, &pf, 1, NULL, 0);
	}
	memset(&ev, 0, sizeof(ev));
	ev.tick = total_frames > 30 ? total_frames / 3 : 1;
	ev.type = FTHTR_EVT_SPAWN;
	ev.actor_slot = 0;
	snprintf(ev.label, sizeof(ev.label), "converted");
	ft_tap_record_event(&ctx, &ev);

	if (!ft_tap_finish(&ctx, ocreplay_path, "native.ocreplay"))
		return 5;
	{
		char esc_dir[1536];
		ft_json_escape(esc_dir, sizeof(esc_dir), ctx.match_dir);
		fprintf(stdout, "{\"ok\":true,\"match_dir\":\"%s\",\"match_id\":\"%s\",\"map_file\":\"%s\"}\n",
			esc_dir, ctx.match_id, ctx.map_file);
	}
	fflush(stdout);
	return 0;
}

const char *faber_theater_ce_get_cli_play_path(void)
{
	return getenv("HALO_THEATER_PLAY");
}

long faber_theater_ce_get_cli_seek_ms(void)
{
	const char *v = getenv("HALO_THEATER_SEEK_MS");
	return (v && v[0]) ? atol(v) : 0L;
}

int faber_theater_ce_get_cli_pov(void)
{
	const char *v = getenv("HALO_THEATER_POV");
	return (v && v[0]) ? atoi(v) : -1;
}

const char *faber_theater_ce_get_cli_project_path(void)
{
	return getenv("HALO_THEATER_PROJECT");
}
