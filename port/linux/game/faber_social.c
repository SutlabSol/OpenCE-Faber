/*
 * FABER_SOCIAL.C
 *
 * Built-in MCC-style collapsible Social Roster ([F10]), Global / Party / Direct
 * Friend Chat ([T]), live Invite Toasts ([F9]/[F8]), 15s rich presence heartbeat,
 * lobby cosmetic synchronization, and remote Service Record inspection
 * tied 1:1 to https://halostats.cc/api/social.
 */

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cseries/cseries.h"
#include "game/game.h"
#include "game/players.h"
#include "input/input.h"
#include "interface/player_ui.h"
#include "main/console.h"
#include "main/main.h"
#include "networking/network_game_manager.h"
#include "rasterizer/rasterizer.h"
#include "saved games/player_profile.h"
#include "scenario/scenario.h"
#include "tag_files/tag_files.h"
#include "tag_files/tag_groups.h"
#include "text/draw_string.h"
#include "text/font_group.h"

#include "faber_social.h"
#include "faber_armor.h"
#include "halo_firefight.h"
#include "text_filter.h"
#include "../src/community_net.h"
#include "../src/p2p.h"

unsigned long system_milliseconds(void);
int config_boolean(char const *name);
void draw_quad(rectangle2d const *rect, pixel32 color);
void rasterizer_text_set_scale(real scale, real origin_x, real origin_y);
boolean network_chat_typing(void);
struct network_game_server;
void *global_network_game_client_get(void);
struct network_game_server *global_network_game_server_get(void);
struct network_game *network_game_client_get_game(void *client);
struct network_game *network_game_server_get_game(void *server);

/* ---------- constants */

#define SOCIAL_HEARTBEAT_INTERVAL_MS 15000UL
#define SOCIAL_POLL_OPEN_MS          3000UL
#define SOCIAL_POLL_IDLE_MS          12000UL
#define SOCIAL_INVITE_EXPIRE_MS      25000UL
#define SOCIAL_POST_BUF_MAX          4096
#define SOCIAL_ANS_BUF_MAX           32768

/* ---------- state */

static boolean s_initialized = FALSE;
static boolean s_drawer_open = FALSE;
static boolean s_chat_open = FALSE;
static boolean s_chat_input_active = FALSE;
static boolean s_add_friend_active = FALSE;
static short s_drawer_tab = _social_tab_friends;
static short s_chat_channel = _chat_channel_global;
static short s_drawer_scroll = 0;
static short s_chat_scroll = 0;
static long s_last_msg_id = 0;
static long s_unread_dm_count = 0;
static short s_online_total = 0;

static char s_chat_input[FABER_SOCIAL_MAX_CHAT_LEN];
static short s_chat_input_len = 0;
static char s_add_friend_buf[36];
static short s_add_friend_len = 0;
static char s_dm_target_id[24] = "";
static char s_dm_target_name[32] = "";
static char s_status_toast[64] = "";
static unsigned long s_status_toast_until_ms = 0;

static struct faber_social_friend s_friends[FABER_SOCIAL_MAX_FRIENDS];
static short s_friend_count = 0;
static struct faber_social_request s_requests[FABER_SOCIAL_MAX_REQUESTS];
static short s_request_count = 0;
static struct faber_social_message s_messages[FABER_SOCIAL_MAX_MESSAGES];
static short s_message_count = 0;
static struct faber_social_invite s_invite;
static struct faber_remote_profile s_remote_profile;
static boolean s_pending_inspect_open = FALSE;

/* Non-blocking request tickets */
static int s_hb_ticket = 0;
static unsigned long s_last_hb_ms = 0;
static int s_poll_ticket = 0;
static unsigned long s_last_poll_ms = 0;
static int s_action_ticket = 0;
static int s_inspect_ticket = 0;

static boolean s_prev_f10 = FALSE;
static boolean s_prev_t = FALSE;
static boolean s_prev_f9 = FALSE;
static boolean s_prev_f8 = FALSE;
static boolean s_prev_esc = FALSE;
static short s_hover_x = -1;
static short s_hover_y = -1;

/* ---------- small drawing helpers */

static void soc_quad(short x0, short y0, short x1, short y1, pixel32 col)
{
	rectangle2d r;
	if (x1 <= x0 || y1 <= y0)
		return;
	r.x0 = x0; r.y0 = y0; r.x1 = x1; r.y1 = y1;
	draw_quad(&r, col);
}

static void soc_border_box(short x0, short y0, short x1, short y1, pixel32 fill, pixel32 border)
{
	soc_quad(x0, y0, x1, y1, fill);
	soc_quad(x0, y0, x1, (short)(y0 + 1), border);
	soc_quad(x0, (short)(y1 - 1), x1, y1, border);
	soc_quad(x0, y0, (short)(x0 + 1), y1, border);
	soc_quad((short)(x1 - 1), y0, x1, y1, border);
}

static void soc_widen(wchar_t *dst, size_t cap, char const *src)
{
	size_t i = 0;
	if (!dst || cap == 0)
		return;
	if (src)
	{
		for (; src[i] && i + 1 < cap; i++)
			dst[i] = (wchar_t)(unsigned char)src[i];
	}
	dst[i] = 0;
}

static void soc_draw_text(
	short x0, short x1, real mid_y,
	long font_tag, real base_scale,
	short just, real_argb_color const *col,
	char const *ascii)
{
	wchar_t wide[256];
	rectangle2d measure_bounds, text_bounds, cursor_bounds, draw_bounds;
	real scale = base_scale;
	real avail_w = (real)(x1 - x0);
	real raw_w;
	short cap_mid, draw_y;

	if (font_tag == NONE || !ascii || !ascii[0] || x1 <= x0)
		return;
	soc_widen(wide, NUMBEROF(wide), ascii);
	measure_bounds.x0 = 0; measure_bounds.y0 = 0;
	measure_bounds.x1 = 2000; measure_bounds.y1 = 200;
	draw_string_set_draw_mode(font_tag, NONE, 0, 0, col);
	draw_unicode_string_compute_bounds(&measure_bounds, wide, &text_bounds, &cursor_bounds);
	raw_w = (real)(text_bounds.x1 - text_bounds.x0);
	if (raw_w * scale > avail_w && raw_w > 1.0f)
	{
		scale = avail_w / raw_w;
		if (scale < 0.45f)
			scale = 0.45f;
	}
	cap_mid = draw_unicode_string_capital_middle(&measure_bounds, wide);
	if (cap_mid <= 0)
		cap_mid = 8;
	draw_y = (short)(mid_y - (real)cap_mid * scale + 0.5f);
	draw_bounds.x0 = x0;
	draw_bounds.y0 = draw_y;
	draw_bounds.x1 = (short)(x0 + (short)(avail_w / scale) + 16);
	draw_bounds.y1 = (short)(draw_y + 48);

	rasterizer_text_set_scale(scale, (real)x0, (real)draw_y);
	draw_string_set_draw_mode(font_tag, NONE, just, 0, col);
	rasterizer_draw_unicode_string(&draw_bounds, &draw_bounds, NULL, 0, wide);
	rasterizer_text_set_scale(1.0f, 0.0f, 0.0f);
}

static void soc_set_toast(char const *msg)
{
	if (!msg)
		return;
	snprintf(s_status_toast, sizeof(s_status_toast), "%s", msg);
	s_status_toast_until_ms = system_milliseconds() + 4000UL;
}

/* ---------- JSON escape & minimal scanner helpers */

static void json_escape(char const *src, char *dst, size_t cap)
{
	size_t i = 0;
	if (!dst || cap == 0)
		return;
	if (!src) { dst[0] = '\0'; return; }
	while (*src && i + 2 < cap)
	{
		unsigned char c = (unsigned char)*src++;
		if (c == '"' || c == '\\')
		{
			dst[i++] = '\\';
			dst[i++] = (char)c;
		}
		else if (c >= 32 && c < 127)
		{
			dst[i++] = (char)c;
		}
	}
	dst[i] = '\0';
}

static char const *find_matching_brace(char const *open_p, char open_ch, char close_ch)
{
	int depth = 0;
	boolean in_str = FALSE;
	char const *p = open_p;
	if (!p || *p != open_ch)
		return NULL;
	while (*p)
	{
		if (*p == '"' && (p == open_p || p[-1] != '\\'))
			in_str = !in_str;
		else if (!in_str)
		{
			if (*p == open_ch) depth++;
			else if (*p == close_ch)
			{
				depth--;
				if (depth == 0)
					return p;
			}
		}
		p++;
	}
	return NULL;
}

static boolean j_str(char const *obj, char const *end, char const *key, char *out, size_t out_sz)
{
	char pat[48];
	char const *p, *q;
	size_t i = 0;
	if (!obj || !key || !out || out_sz == 0)
		return FALSE;
	out[0] = '\0';
	snprintf(pat, sizeof(pat), "\"%s\"", key);
	p = strstr(obj, pat);
	if (!p || (end && p >= end))
		return FALSE;
	p += strlen(pat);
	while (*p && (unsigned char)*p <= ' ') p++;
	if (*p != ':') return FALSE;
	p++;
	while (*p && (unsigned char)*p <= ' ') p++;
	if (*p != '"') return FALSE;
	p++;
	q = p;
	while (*q && *q != '"' && (!end || q < end))
	{
		if (*q == '\\' && q[1]) q++;
		if (i + 1 < out_sz) out[i++] = *q;
		q++;
	}
	out[i] = '\0';
	return TRUE;
}

static boolean j_long(char const *obj, char const *end, char const *key, long *out_val)
{
	char pat[48];
	char const *p;
	if (!obj || !key || !out_val)
		return FALSE;
	snprintf(pat, sizeof(pat), "\"%s\"", key);
	p = strstr(obj, pat);
	if (!p || (end && p >= end))
		return FALSE;
	p += strlen(pat);
	while (*p && (unsigned char)*p <= ' ') p++;
	if (*p != ':') return FALSE;
	p++;
	while (*p && (unsigned char)*p <= ' ') p++;
	if (*p == 't' && strncmp(p, "true", 4) == 0) { *out_val = 1; return TRUE; }
	if (*p == 'f' && strncmp(p, "false", 5) == 0) { *out_val = 0; return TRUE; }
	if (!isdigit((unsigned char)*p) && *p != '-')
		return FALSE;
	*out_val = strtol(p, NULL, 10);
	return TRUE;
}

static void parse_emblem_obj(char const *obj_s, char const *obj_e, struct firefight_emblem_info *emb)
{
	long v;
	if (!obj_s || !obj_e || !emb)
		return;
	if (j_long(obj_s, obj_e, "fg", &v)) emb->foreground = (short)PIN(v, 0, FIREFIGHT_EMBLEM_FOREGROUND_COUNT - 1);
	if (j_long(obj_s, obj_e, "bg", &v)) emb->background = (short)PIN(v, 0, FIREFIGHT_EMBLEM_BACKGROUND_COUNT - 1);
	if (j_long(obj_s, obj_e, "toggle", &v)) emb->secondary_layer = (v != 0);
	if (j_long(obj_s, obj_e, "c1", &v)) emb->primary_color = (short)PIN(v, 0, FIREFIGHT_EMBLEM_COLOR_COUNT - 1);
	if (j_long(obj_s, obj_e, "c2", &v)) emb->secondary_color = (short)PIN(v, 0, FIREFIGHT_EMBLEM_COLOR_COUNT - 1);
	if (j_long(obj_s, obj_e, "c3", &v)) emb->background_color = (short)PIN(v, 0, FIREFIGHT_EMBLEM_COLOR_COUNT - 1);
	if (j_long(obj_s, obj_e, "nameplate", &v)) emb->nameplate = (short)PIN(v, 0, FIREFIGHT_NAMEPLATE_COUNT - 1);
}

static void parse_armor_obj(char const *obj_s, char const *obj_e, struct faber_armor_loadout *ar)
{
	long v;
	char const *reg;
	if (!obj_s || !obj_e || !ar)
		return;
	if (j_long(obj_s, obj_e, "species", &v)) ar->species = (byte)PIN(v, 0, 1);
	if (j_long(obj_s, obj_e, "elite_preset", &v)) ar->elite_preset = (byte)PIN(v, 0, FABER_ELITE_PRESET_COUNT - 1);
	if (j_long(obj_s, obj_e, "spartan_preset", &v)) ar->spartan_preset = (byte)PIN(v, 0, FABER_SPARTAN_PRESET_COUNT - 1);
	if (j_long(obj_s, obj_e, "primary_color", &v)) ar->primary_color = (byte)PIN(v, 0, 17);
	if (j_long(obj_s, obj_e, "secondary_color", &v)) ar->secondary_color = (byte)PIN(v, 0, 17);
	if (j_long(obj_s, obj_e, "visor_color", &v)) ar->visor_color = (byte)PIN(v, 0, 17);
	reg = strstr(obj_s, "\"regions\"");
	if (reg && reg < obj_e)
	{
		char const *rb = strchr(reg, '[');
		if (rb && rb < obj_e)
		{
			char const *p = rb + 1;
			short k;
			for (k = 0; k < FABER_ARMOR_REGION_SLOTS && *p && *p != ']' && p < obj_e; k++)
			{
				while (*p && !isdigit((unsigned char)*p) && *p != '-' && *p != ']' && p < obj_e) p++;
				if (*p == ']' || p >= obj_e) break;
				ar->region_perms[k] = (byte)PIN(strtol(p, (char **)&p, 10), 0L, 15L);
			}
		}
	}
}

/* ---------- Identity & activity gatherers */

static void get_local_identity(char *out_id, size_t id_sz, char *out_gt, size_t gt_sz, char *out_fc, size_t fc_sz)
{
	struct player_profile prof;
	long pidx = player_ui_get_active_player_profile_index(0);
	size_t i = 0;

	if (pidx == NONE)
		pidx = player_ui_get_player1_last_used_profile_index();
	firefight_stats_get_player_id(pidx, out_id, id_sz);
	firefight_stats_get_friend_code(pidx, out_fc, fc_sz);

	out_gt[0] = '\0';
	if (pidx != NONE && player_profile_get(pidx, &prof))
	{
		for (; i < MAXIMUM_PLAYER_PROFILE_NAME_LENGTH && prof.player_name[i] && i + 1 < gt_sz; i++)
		{
			wchar_t ch = prof.player_name[i];
			out_gt[i] = (ch >= 32 && ch < 127) ? (char)ch : '_';
		}
	}
	out_gt[i] = '\0';
	if (!out_gt[0])
		snprintf(out_gt, gt_sz, "Spartan");
}

static void build_local_activity(char *out_act, size_t act_sz, short *out_cur, short *out_max, char *out_join, size_t join_sz)
{
	short cur = 1, max_p = 1;
	struct network_game *ng = NULL;
	void *srv = global_network_game_server_get();
	void *cli = global_network_game_client_get();

	out_join[0] = '\0';
	if (srv)
	{
		ng = network_game_server_get_game(srv);
		p2p_invite_link(out_join, (int)join_sz);
	}
	else if (cli)
	{
		ng = network_game_client_get_game(cli);
	}

	if (!game_in_progress())
	{
		if (ng && ng->player_count > 0)
		{
			cur = ng->player_count;
			max_p = ng->maximum_players > 0 ? ng->maximum_players : 16;
			snprintf(out_act, act_sz, "Multiplayer Lobby (%d/%d)", (int)cur, (int)max_p);
		}
		else
		{
			snprintf(out_act, act_sz, "Main Menu");
		}
		*out_cur = cur;
		*out_max = max_p;
		return;
	}

	{
		char const *raw = (global_scenario_index != NONE) ? tag_get_name(global_scenario_index) : "map";
		char const *slash = strrchr(raw, '\\');
		char const *mname = slash ? (slash + 1) : raw;
		if (firefight_active())
		{
			cur = ng ? MAX(1, ng->player_count) : 1;
			max_p = ng ? MAX(1, (int)ng->maximum_players) : 4;
			snprintf(out_act, act_sz, "Firefight - %s (Set %d)", mname, (int)ff_state.current_set);
		}
		else if (ng || game_engine_running())
		{
			cur = ng ? MAX(1, ng->player_count) : 1;
			max_p = ng ? MAX(1, (int)ng->maximum_players) : 16;
			snprintf(out_act, act_sz, "Multiplayer - %s (%d/%d)", mname, (int)cur, (int)max_p);
		}
		else
		{
			snprintf(out_act, act_sz, "Campaign - %s", mname);
		}
	}
	*out_cur = cur;
	*out_max = max_p;
}

static void get_lobby_player_csv(char *out_csv, size_t csv_sz)
{
	struct network_game *ng = NULL;
	void *srv = global_network_game_server_get();
	void *cli = global_network_game_client_get();
	size_t pos = 0;
	short i;

	out_csv[0] = '\0';
	if (srv) ng = network_game_server_get_game(srv);
	else if (cli) ng = network_game_client_get_game(cli);
	if (!ng)
		return;

	for (i = 0; i < (short)NUMBEROF(ng->players) && pos + 36 < csv_sz; i++)
	{
		if (network_player_is_valid(&ng->players[i]))
		{
			char pname[24];
			size_t j = 0;
			for (; j < 12 && ng->players[i].name[j] && j + 1 < sizeof(pname); j++)
			{
				wchar_t ch = ng->players[i].name[j];
				pname[j] = (isalnum((unsigned char)ch) || ch == '-' || ch == '_') ? (char)ch : '_';
			}
			pname[j] = '\0';
			if (pname[0])
				pos += (size_t)snprintf(out_csv + pos, csv_sz - pos, "%s%s", (pos > 0) ? "," : "", pname);
		}
	}
}

/* ---------- Network sync dispatch & parsing */

static void parse_poll_json(char const *json)
{
	long online_v = 0;
	char const *arr, *cur, *arr_end;

	if (!json || !json[0])
		return;

	if (j_long(json, NULL, "online_count", &online_v))
		s_online_total = (short)MAX(0L, online_v);

	/* 1. friends[] */
	arr = strstr(json, "\"friends\"");
	if (arr && (arr = strchr(arr, '[')) != NULL && (arr_end = find_matching_brace(arr, '[', ']')) != NULL)
	{
		short cnt = 0;
		cur = arr + 1;
		while (cur < arr_end && cnt < FABER_SOCIAL_MAX_FRIENDS)
		{
			char const *os = strchr(cur, '{');
			char const *oe;
			if (!os || os >= arr_end) break;
			oe = find_matching_brace(os, '{', '}');
			if (!oe || oe > arr_end) break;
			{
				struct faber_social_friend *f = &s_friends[cnt];
				long lv = 0;
				char const *sub;
				csmemset(f, 0, sizeof(*f));
				j_str(os, oe, "player_id", f->player_id, sizeof(f->player_id));
				j_str(os, oe, "gamertag", f->gamertag, sizeof(f->gamertag));
				j_str(os, oe, "friend_code", f->friend_code, sizeof(f->friend_code));
				j_str(os, oe, "activity", f->activity, sizeof(f->activity));
				j_str(os, oe, "join_address", f->join_address, sizeof(f->join_address));
				if (j_long(os, oe, "online", &lv)) f->online = (lv != 0);
				if (j_long(os, oe, "joinable", &lv)) f->joinable = (lv != 0);
				if (j_long(os, oe, "country_idx", &lv)) f->country_idx = (short)PIN(lv, 0, 11);
				if (j_long(os, oe, "players_cur", &lv)) f->players_cur = (short)lv;
				if (j_long(os, oe, "players_max", &lv)) f->players_max = (short)lv;
				if ((sub = strstr(os, "\"emblem\"")) != NULL && sub < oe && (sub = strchr(sub, '{')) != NULL)
					parse_emblem_obj(sub, find_matching_brace(sub, '{', '}'), &f->emblem);
				if ((sub = strstr(os, "\"armor_loadout\"")) != NULL && sub < oe && (sub = strchr(sub, '{')) != NULL)
					parse_armor_obj(sub, find_matching_brace(sub, '{', '}'), &f->armor);
				if (f->player_id[0] || f->gamertag[0])
					cnt++;
			}
			cur = oe + 1;
		}
		s_friend_count = cnt;
	}

	/* 2. requests[] */
	arr = strstr(json, "\"requests\"");
	if (arr && (arr = strchr(arr, '[')) != NULL && (arr_end = find_matching_brace(arr, '[', ']')) != NULL)
	{
		short cnt = 0;
		cur = arr + 1;
		while (cur < arr_end && cnt < FABER_SOCIAL_MAX_REQUESTS)
		{
			char const *os = strchr(cur, '{');
			char const *oe;
			if (!os || os >= arr_end) break;
			oe = find_matching_brace(os, '{', '}');
			if (!oe || oe > arr_end) break;
			{
				struct faber_social_request *rq = &s_requests[cnt];
				long lv = 1;
				csmemset(rq, 0, sizeof(*rq));
				j_str(os, oe, "player_id", rq->player_id, sizeof(rq->player_id));
				j_str(os, oe, "gamertag", rq->gamertag, sizeof(rq->gamertag));
				j_str(os, oe, "friend_code", rq->friend_code, sizeof(rq->friend_code));
				if (j_long(os, oe, "incoming", &lv)) rq->incoming = (lv != 0);
				else rq->incoming = TRUE;
				if (rq->player_id[0]) cnt++;
			}
			cur = oe + 1;
		}
		s_request_count = cnt;
	}

	/* 3. messages[] */
	arr = strstr(json, "\"messages\"");
	if (arr && (arr = strchr(arr, '[')) != NULL && (arr_end = find_matching_brace(arr, '[', ']')) != NULL)
	{
		cur = arr + 1;
		while (cur < arr_end)
		{
			char const *os = strchr(cur, '{');
			char const *oe;
			if (!os || os >= arr_end) break;
			oe = find_matching_brace(os, '{', '}');
			if (!oe || oe > arr_end) break;
			{
				struct faber_social_message msg;
				long mid = 0, ch = 0, cidx = 0, ts = 0;
				boolean dup = FALSE;
				short k;
				csmemset(&msg, 0, sizeof(msg));
				j_long(os, oe, "id", &mid);
				j_long(os, oe, "channel", &ch);
				j_long(os, oe, "country_idx", &cidx);
				j_long(os, oe, "ts", &ts);
				j_str(os, oe, "sender_id", msg.sender_id, sizeof(msg.sender_id));
				j_str(os, oe, "sender_name", msg.sender_name, sizeof(msg.sender_name));
				j_str(os, oe, "target_id", msg.target_id, sizeof(msg.target_id));
				j_str(os, oe, "body", msg.body, sizeof(msg.body));
				j_str(os, oe, "join_code", msg.join_code, sizeof(msg.join_code));
				msg.id = mid;
				msg.channel = (short)PIN(ch, 0, FABER_CHAT_CHANNEL_COUNT - 1);
				msg.country_idx = (short)PIN(cidx, 0, 11);
				msg.timestamp_sec = ts;
				if (mid > s_last_msg_id) s_last_msg_id = mid;

				for (k = 0; k < s_message_count; k++)
				{
					if (s_messages[k].id == msg.id && msg.id > 0)
					{
						dup = TRUE;
						break;
					}
				}
				if (!dup && msg.body[0])
				{
					if (s_message_count >= FABER_SOCIAL_MAX_MESSAGES)
					{
						memmove(&s_messages[0], &s_messages[1],
							sizeof(s_messages[0]) * (FABER_SOCIAL_MAX_MESSAGES - 1));
						s_message_count = FABER_SOCIAL_MAX_MESSAGES - 1;
					}
					s_messages[s_message_count++] = msg;
					if (msg.channel == _chat_channel_dm && !s_chat_open)
						s_unread_dm_count++;
				}
			}
			cur = oe + 1;
		}
	}

	/* 4. invites[] -> show latest active invite toast */
	arr = strstr(json, "\"invites\"");
	if (arr && (arr = strchr(arr, '[')) != NULL && (arr_end = find_matching_brace(arr, '[', ']')) != NULL)
	{
		char const *os = strchr(arr + 1, '{');
		char const *oe = (os && os < arr_end) ? find_matching_brace(os, '{', '}') : NULL;
		if (os && oe && oe <= arr_end)
		{
			long iid = 0;
			j_long(os, oe, "id", &iid);
			if (iid != 0 && iid != s_invite.id)
			{
				csmemset(&s_invite, 0, sizeof(s_invite));
				s_invite.id = iid;
				j_str(os, oe, "from_id", s_invite.from_id, sizeof(s_invite.from_id));
				j_str(os, oe, "from_name", s_invite.from_name, sizeof(s_invite.from_name));
				j_str(os, oe, "map_mode", s_invite.map_mode, sizeof(s_invite.map_mode));
				j_str(os, oe, "join_address", s_invite.join_address, sizeof(s_invite.join_address));
				s_invite.received_ms = system_milliseconds();
				s_invite.active = TRUE;
			}
		}
	}

	/* 5. lobby_cosmetics[] -> feed into faber_armor peer cache for live OpenCE-safe rendering */
	arr = strstr(json, "\"lobby_cosmetics\"");
	if (arr && (arr = strchr(arr, '[')) != NULL && (arr_end = find_matching_brace(arr, '[', ']')) != NULL)
	{
		cur = arr + 1;
		while (cur < arr_end)
		{
			char const *os = strchr(cur, '{');
			char const *oe;
			if (!os || os >= arr_end) break;
			oe = find_matching_brace(os, '{', '}');
			if (!oe || oe > arr_end) break;
			{
				char pname[32] = "";
				struct faber_armor_loadout lo;
				char const *sub;
				csmemset(&lo, 0, sizeof(lo));
				j_str(os, oe, "gamertag", pname, sizeof(pname));
				if ((sub = strstr(os, "\"armor_loadout\"")) != NULL && sub < oe && (sub = strchr(sub, '{')) != NULL)
				{
					parse_armor_obj(sub, find_matching_brace(sub, '{', '}'), &lo);
					if (pname[0])
						faber_armor_set_peer_cosmetics(pname, &lo);
				}
			}
			cur = oe + 1;
		}
	}
}

static void parse_remote_profile_json(char const *json)
{
	char const *prof_s, *prof_e, *sub;
	long v;
	if (!json || !json[0])
		return;
	prof_s = strstr(json, "\"profile\"");
	prof_s = prof_s ? strchr(prof_s, '{') : strchr(json, '{');
	prof_e = prof_s ? find_matching_brace(prof_s, '{', '}') : NULL;
	if (!prof_s || !prof_e)
		return;

	s_remote_profile.loading = FALSE;
	s_remote_profile.loaded = TRUE;
	j_str(prof_s, prof_e, "player_id", s_remote_profile.player_id, sizeof(s_remote_profile.player_id));
	j_str(prof_s, prof_e, "gamertag", s_remote_profile.gamertag, sizeof(s_remote_profile.gamertag));
	j_str(prof_s, prof_e, "friend_code", s_remote_profile.friend_code, sizeof(s_remote_profile.friend_code));
	j_str(prof_s, prof_e, "activity", s_remote_profile.activity, sizeof(s_remote_profile.activity));
	if (j_long(prof_s, prof_e, "online", &v)) s_remote_profile.online = (v != 0);
	if (j_long(prof_s, prof_e, "country_idx", &v)) s_remote_profile.country_idx = (short)PIN(v, 0, 11);
	if (j_long(prof_s, prof_e, "total_kills", &v)) s_remote_profile.total_kills = v;
	if (j_long(prof_s, prof_e, "total_deaths", &v)) s_remote_profile.total_deaths = v;
	if (j_long(prof_s, prof_e, "total_assists", &v)) s_remote_profile.total_assists = v;
	if (j_long(prof_s, prof_e, "total_headshots", &v)) s_remote_profile.total_headshots = v;
	if (j_long(prof_s, prof_e, "total_matches", &v)) s_remote_profile.total_matches = v;
	if (j_long(prof_s, prof_e, "total_seconds", &v)) s_remote_profile.total_seconds = v;
	if (j_long(prof_s, prof_e, "best_spree", &v)) s_remote_profile.best_spree = v;
	if (j_long(prof_s, prof_e, "ranked_wins", &v)) s_remote_profile.ranked_wins = v;
	if (j_long(prof_s, prof_e, "ranked_losses", &v)) s_remote_profile.ranked_losses = v;
	if (j_long(prof_s, prof_e, "achievement_score", &v)) s_remote_profile.achievement_score = (short)v;
	if (j_long(prof_s, prof_e, "achievements_unlocked", &v)) s_remote_profile.achievements_unlocked = (short)v;
	if (j_long(prof_s, prof_e, "total_medals", &v)) s_remote_profile.total_medals = v;
	if (j_long(prof_s, prof_e, "career_xp", &v)) s_remote_profile.mcc_rank.total_xp = v;
	if (j_long(prof_s, prof_e, "mcc_tour", &v)) s_remote_profile.mcc_rank.tour_number = (short)MAX(1L, v);
	if (j_long(prof_s, prof_e, "mcc_rank", &v)) s_remote_profile.mcc_rank.rank_in_tour = (short)MAX(1L, v);
	if (j_long(prof_s, prof_e, "ranked_rank_index", &v)) s_remote_profile.h3_ranked.rank_index = (short)PIN(v, 0L, 41L);
	if (j_long(prof_s, prof_e, "ranked_points", &v)) s_remote_profile.h3_ranked.points = v;

	if ((sub = strstr(prof_s, "\"emblem\"")) != NULL && sub < prof_e && (sub = strchr(sub, '{')) != NULL)
		parse_emblem_obj(sub, find_matching_brace(sub, '{', '}'), &s_remote_profile.emblem);
	if ((sub = strstr(prof_s, "\"armor_loadout\"")) != NULL && sub < prof_e && (sub = strchr(sub, '{')) != NULL)
		parse_armor_obj(sub, find_matching_brace(sub, '{', '}'), &s_remote_profile.armor);

	if ((sub = strstr(prof_s, "\"weapon_kills\"")) != NULL && sub < prof_e)
	{
		char const *rb = strchr(sub, '[');
		if (rb && rb < prof_e)
		{
			char const *p = rb + 1;
			short w;
			for (w = 0; w < FIREFIGHT_MASTERY_WEAPON_COUNT && *p && *p != ']' && p < prof_e; w++)
			{
				while (*p && !isdigit((unsigned char)*p) && *p != ']' && p < prof_e) p++;
				if (*p == ']' || p >= prof_e) break;
				s_remote_profile.weapon_kills[w] = strtol(p, (char **)&p, 10);
			}
		}
	}
}

static void dispatch_social_post(char const *json_body)
{
	char api_base[256];
	char url[320];
	char headers[768];
	if (!json_body || !json_body[0] || !config_boolean("stats.web_sync"))
		return;
	firefight_stats_get_api_base_url(api_base, sizeof(api_base));
	snprintf(url, sizeof(url), "%s/api/social", api_base);
	firefight_stats_build_signed_headers("/api/social", json_body, headers, sizeof(headers));
	if (s_action_ticket > 0)
		community_net_forget(s_action_ticket);
	s_action_ticket = community_net_post_url(url, headers, json_body, 8192);
}

static void send_heartbeat_now(void)
{
	char pid[24], gt[32], fc[16], act[80], jaddr[64];
	char e_gt[64], e_act[160], e_jaddr[128];
	short cur = 1, maxp = 1;
	struct firefight_emblem_info emb;
	struct faber_armor_loadout lo;
	char body[SOCIAL_POST_BUF_MAX];
	char api_base[256], url[320];
	short cidx;
	boolean show_pres = (config_boolean("social.show_presence") != 0);

	get_local_identity(pid, sizeof(pid), gt, sizeof(gt), fc, sizeof(fc));
	build_local_activity(act, sizeof(act), &cur, &maxp, jaddr, sizeof(jaddr));
	if (!show_pres)
	{
		snprintf(act, sizeof(act), "Online");
		jaddr[0] = '\0';
	}
	firefight_stats_get_emblem(NONE, &emb);
	faber_armor_get_loadout(NONE, &lo);
	cidx = firefight_stats_get_country_code_idx(NONE);

	json_escape(gt, e_gt, sizeof(e_gt));
	json_escape(act, e_act, sizeof(e_act));
	json_escape(jaddr, e_jaddr, sizeof(e_jaddr));

	snprintf(
		body,
		sizeof(body),
		"{\"action\":\"heartbeat\",\"player_id\":\"%s\",\"gamertag\":\"%s\",\"friend_code\":\"%s\","
		"\"activity\":\"%s\",\"players_cur\":%d,\"players_max\":%d,\"join_address\":\"%s\",\"country_idx\":%d,"
		"\"emblem\":{\"fg\":%d,\"bg\":%d,\"toggle\":%d,\"c1\":%d,\"c2\":%d,\"c3\":%d,\"nameplate\":%d},"
		"\"armor_loadout\":{\"species\":%d,\"elite_preset\":%d,\"spartan_preset\":%d,"
		"\"primary_color\":%d,\"secondary_color\":%d,\"visor_color\":%d,\"regions\":[%d,%d,%d,%d,%d,%d,%d,%d]}}",
		pid, e_gt, fc, e_act, (int)cur, (int)maxp, e_jaddr, (int)cidx,
		(int)emb.foreground, (int)emb.background, emb.secondary_layer ? 1 : 0,
		(int)emb.primary_color, (int)emb.secondary_color, (int)emb.background_color, (int)emb.nameplate,
		(int)lo.species, (int)lo.elite_preset, (int)lo.spartan_preset,
		(int)lo.primary_color, (int)lo.secondary_color, (int)lo.visor_color,
		(int)lo.region_perms[0], (int)lo.region_perms[1], (int)lo.region_perms[2], (int)lo.region_perms[3],
		(int)lo.region_perms[4], (int)lo.region_perms[5], (int)lo.region_perms[6], (int)lo.region_perms[7]);

	{
		char headers[768];
		firefight_stats_get_api_base_url(api_base, sizeof(api_base));
		snprintf(url, sizeof(url), "%s/api/social", api_base);
		firefight_stats_build_signed_headers("/api/social", body, headers, sizeof(headers));
		s_hb_ticket = community_net_post_url(url, headers, body, 4096);
	}
}

static void send_chat_message(short channel, char const *raw_text)
{
	char pid[24], gt[32], fc[16];
	char clean[FABER_SOCIAL_MAX_CHAT_LEN];
	char e_gt[64], e_body[384], e_tgt[48];
	char body[1024];

	if (!raw_text || !raw_text[0])
		return;
	snprintf(clean, sizeof(clean), "%s", raw_text);

	/* /join <address> command */
	if (strncmp(clean, "/join ", 6) == 0 && clean[6])
	{
		if (p2p_join_invite(clean + 6))
			soc_set_toast("Joining session...");
		else
			soc_set_toast("Failed to join invite address");
		return;
	}

	/* /w <name> <msg> quick whisper */
	if (strncmp(clean, "/w ", 3) == 0 && clean[3])
	{
		char *sp = strchr(clean + 3, ' ');
		if (sp && sp[1])
		{
			char target_name[32];
			size_t nlen = (size_t)(sp - (clean + 3));
			short i;
			if (nlen >= sizeof(target_name)) nlen = sizeof(target_name) - 1;
			memcpy(target_name, clean + 3, nlen);
			target_name[nlen] = '\0';
			channel = _chat_channel_dm;
			snprintf(s_dm_target_name, sizeof(s_dm_target_name), "%s", target_name);
			s_dm_target_id[0] = '\0';
			for (i = 0; i < s_friend_count; i++)
			{
				if (_stricmp(s_friends[i].gamertag, target_name) == 0)
				{
					snprintf(s_dm_target_id, sizeof(s_dm_target_id), "%s", s_friends[i].player_id);
					break;
				}
			}
			memmove(clean, sp + 1, strlen(sp + 1) + 1);
		}
	}

	if (channel == _chat_channel_global && !config_boolean("social.global_chat"))
	{
		soc_set_toast("Global Chat is disabled in Settings");
		return;
	}

	get_local_identity(pid, sizeof(pid), gt, sizeof(gt), fc, sizeof(fc));
	json_escape(gt, e_gt, sizeof(e_gt));
	json_escape(clean, e_body, sizeof(e_body));
	json_escape(s_dm_target_id[0] ? s_dm_target_id : s_dm_target_name, e_tgt, sizeof(e_tgt));

	snprintf(
		body,
		sizeof(body),
		"{\"action\":\"chat_send\",\"player_id\":\"%s\",\"gamertag\":\"%s\","
		"\"channel\":%d,\"target_id\":\"%s\",\"country_idx\":%d,\"body\":\"%s\"}",
		pid, e_gt, (int)channel, e_tgt, (int)firefight_stats_get_country_code_idx(NONE), e_body);
	dispatch_social_post(body);
	s_last_poll_ms = 0; /* trigger quick refresh */
}

/* ---------- public API */

void faber_social_initialize(void)
{
	if (s_initialized)
		return;
	s_initialized = TRUE;
	csmemset(&s_invite, 0, sizeof(s_invite));
	csmemset(&s_remote_profile, 0, sizeof(s_remote_profile));
}

void faber_social_toggle_drawer(void)
{
	s_drawer_open = !s_drawer_open;
	if (!s_drawer_open)
		s_add_friend_active = FALSE;
	else
		s_last_poll_ms = 0;
}

boolean faber_social_is_drawer_open(void) { return s_drawer_open; }
boolean faber_social_is_chat_open(void)   { return s_chat_open; }
boolean faber_social_is_typing(void)      { return (s_chat_open && s_chat_input_active) || (s_drawer_open && s_add_friend_active); }

void faber_social_open_dm(char const *player_id, char const *gamertag)
{
	s_chat_open = TRUE;
	s_chat_input_active = TRUE;
	s_add_friend_active = FALSE;
	s_chat_channel = _chat_channel_dm;
	s_unread_dm_count = 0;
	snprintf(s_dm_target_id, sizeof(s_dm_target_id), "%s", player_id ? player_id : "");
	snprintf(s_dm_target_name, sizeof(s_dm_target_name), "%s", gamertag ? gamertag : "Friend");
}

void faber_social_request_friend(char const *code_or_name)
{
	char pid[24], gt[32], fc[16], e_gt[64], e_q[64], body[320];
	if (!code_or_name || !code_or_name[0])
		return;
	get_local_identity(pid, sizeof(pid), gt, sizeof(gt), fc, sizeof(fc));
	json_escape(gt, e_gt, sizeof(e_gt));
	json_escape(code_or_name, e_q, sizeof(e_q));
	snprintf(body, sizeof(body),
		"{\"action\":\"friend_request\",\"player_id\":\"%s\",\"gamertag\":\"%s\",\"target\":\"%s\"}",
		pid, e_gt, e_q);
	dispatch_social_post(body);
	soc_set_toast("Friend request sent!");
	s_last_poll_ms = 0;
}

void faber_social_send_invite(char const *player_id)
{
	char pid[24], gt[32], fc[16], act[80], jaddr[64];
	char e_gt[64], e_tgt[48], e_act[160], e_j[128], body[512];
	short cur = 1, maxp = 4;

	if (!player_id || !player_id[0])
		return;
	get_local_identity(pid, sizeof(pid), gt, sizeof(gt), fc, sizeof(fc));
	build_local_activity(act, sizeof(act), &cur, &maxp, jaddr, sizeof(jaddr));
	json_escape(gt, e_gt, sizeof(e_gt));
	json_escape(player_id, e_tgt, sizeof(e_tgt));
	json_escape(act, e_act, sizeof(e_act));
	json_escape(jaddr, e_j, sizeof(e_j));

	snprintf(body, sizeof(body),
		"{\"action\":\"invite_send\",\"player_id\":\"%s\",\"gamertag\":\"%s\","
		"\"to_id\":\"%s\",\"map_mode\":\"%s\",\"join_address\":\"%s\"}",
		pid, e_gt, e_tgt, e_act, e_j);
	dispatch_social_post(body);
	soc_set_toast("Lobby invite sent!");
}

void faber_social_inspect_profile(char const *player_id, char const *gamertag)
{
	char api_base[256], url[384], e_tgt[48];
	if ((!player_id || !player_id[0]) && (!gamertag || !gamertag[0]))
		return;
	csmemset(&s_remote_profile, 0, sizeof(s_remote_profile));
	snprintf(s_remote_profile.player_id, sizeof(s_remote_profile.player_id), "%s", player_id ? player_id : "");
	snprintf(s_remote_profile.gamertag, sizeof(s_remote_profile.gamertag), "%s", gamertag ? gamertag : "Spartan");
	s_remote_profile.loading = TRUE;
	s_remote_profile.loaded = TRUE;
	s_pending_inspect_open = TRUE;

	if (!config_boolean("stats.web_sync"))
		return;
	firefight_stats_get_api_base_url(api_base, sizeof(api_base));
	json_escape((player_id && player_id[0]) ? player_id : gamertag, e_tgt, sizeof(e_tgt));
	snprintf(url, sizeof(url), "%s/api/social?action=profile&target_id=%s", api_base, e_tgt);
	if (s_inspect_ticket > 0)
		community_net_forget(s_inspect_ticket);
	s_inspect_ticket = community_net_get(url, NULL, 16384);
}

boolean faber_social_consume_pending_inspect(struct faber_remote_profile *out_prof)
{
	if (!s_pending_inspect_open)
		return FALSE;
	s_pending_inspect_open = FALSE;
	if (out_prof)
		*out_prof = s_remote_profile;
	return TRUE;
}

struct faber_remote_profile const *faber_social_get_cached_profile(void)
{
	return &s_remote_profile;
}

void faber_social_close_remote_profile(void)
{
	s_remote_profile.loaded = FALSE;
	s_remote_profile.loading = FALSE;
	s_pending_inspect_open = FALSE;
}

static void handle_typing_keys(void)
{
	struct key_stroke ks;
	int guard = 0;

	while (guard++ < 16 && input_get_key(&ks))
	{
		if (ks.key_code == _key_escape)
		{
			s_chat_input_active = FALSE;
			s_add_friend_active = FALSE;
			break;
		}
		if (ks.key_code == _key_return || ks.key_code == _keypad_enter)
		{
			if (s_add_friend_active)
			{
				if (s_add_friend_len > 0)
					faber_social_request_friend(s_add_friend_buf);
				s_add_friend_len = 0;
				s_add_friend_buf[0] = '\0';
				s_add_friend_active = FALSE;
			}
			else if (s_chat_input_active)
			{
				if (s_chat_input_len > 0)
					send_chat_message(s_chat_channel, s_chat_input);
				s_chat_input_len = 0;
				s_chat_input[0] = '\0';
				s_chat_input_active = FALSE;
			}
			break;
		}
		if (ks.key_code == _key_backspace)
		{
			if (s_add_friend_active && s_add_friend_len > 0)
				s_add_friend_buf[--s_add_friend_len] = '\0';
			else if (s_chat_input_active && s_chat_input_len > 0)
				s_chat_input[--s_chat_input_len] = '\0';
			continue;
		}
		if ((unsigned char)ks.ascii_code >= 32 && (unsigned char)ks.ascii_code < 127)
		{
			char ch = ks.ascii_code;
			if (s_add_friend_active && s_add_friend_len + 1 < (short)sizeof(s_add_friend_buf))
			{
				s_add_friend_buf[s_add_friend_len++] = ch;
				s_add_friend_buf[s_add_friend_len] = '\0';
			}
			else if (s_chat_input_active && s_chat_input_len + 1 < (short)sizeof(s_chat_input))
			{
				s_chat_input[s_chat_input_len++] = ch;
				s_chat_input[s_chat_input_len] = '\0';
			}
		}
	}
}

void faber_social_update(void)
{
	unsigned long now_ms;
	boolean blocked_by_engine;
	boolean f10_down, t_down, f9_down, f8_down, esc_down;

	faber_social_initialize();
	now_ms = system_milliseconds();

	if (s_invite.active && (now_ms - s_invite.received_ms) > SOCIAL_INVITE_EXPIRE_MS)
		s_invite.active = FALSE;

	/* Poll completed async tickets */
	if (s_hb_ticket > 0)
	{
		static char s_hb_ans[1024];
		int st = 0;
		int rc = community_net_poll(s_hb_ticket, &st, s_hb_ans, sizeof(s_hb_ans));
		if (rc != _community_net_waiting)
			s_hb_ticket = 0;
	}
	if (s_action_ticket > 0)
	{
		static char s_act_ans[2048];
		int st = 0;
		int rc = community_net_poll(s_action_ticket, &st, s_act_ans, sizeof(s_act_ans));
		if (rc != _community_net_waiting)
			s_action_ticket = 0;
	}
	if (s_inspect_ticket > 0)
	{
		static char s_insp_ans[16384];
		int st = 0;
		int rc = community_net_poll(s_inspect_ticket, &st, s_insp_ans, sizeof(s_insp_ans));
		if (rc != _community_net_waiting)
		{
			s_inspect_ticket = 0;
			if (rc == _community_net_answered && st >= 200 && st < 300)
				parse_remote_profile_json(s_insp_ans);
			else
				s_remote_profile.loading = FALSE;
		}
	}
	if (s_poll_ticket > 0)
	{
		static char s_poll_ans[SOCIAL_ANS_BUF_MAX];
		int st = 0;
		int rc = community_net_poll(s_poll_ticket, &st, s_poll_ans, sizeof(s_poll_ans));
		if (rc != _community_net_waiting)
		{
			s_poll_ticket = 0;
			if (rc == _community_net_answered && st >= 200 && st < 300)
				parse_poll_json(s_poll_ans);
		}
	}

	/* Dispatch periodic heartbeat & social poll */
	if (config_boolean("stats.web_sync"))
	{
		if (s_hb_ticket == 0 && (s_last_hb_ms == 0 || (now_ms - s_last_hb_ms) >= SOCIAL_HEARTBEAT_INTERVAL_MS))
		{
			s_last_hb_ms = now_ms ? now_ms : 1UL;
			send_heartbeat_now();
		}
		{
			unsigned long poll_iv = (s_drawer_open || s_chat_open) ? SOCIAL_POLL_OPEN_MS : SOCIAL_POLL_IDLE_MS;
			if (s_poll_ticket == 0 && (s_last_poll_ms == 0 || (now_ms - s_last_poll_ms) >= poll_iv))
			{
				char pid[24], gt[32], fc[16], lobby_csv[320], api_base[256], url[640];
				s_last_poll_ms = now_ms ? now_ms : 1UL;
				get_local_identity(pid, sizeof(pid), gt, sizeof(gt), fc, sizeof(fc));
				get_lobby_player_csv(lobby_csv, sizeof(lobby_csv));
				firefight_stats_get_api_base_url(api_base, sizeof(api_base));
				snprintf(url, sizeof(url),
					"%s/api/social?action=poll&player_id=%s&since=%ld&lobby_names=%s",
					api_base, pid, s_last_msg_id, lobby_csv);
				s_poll_ticket = community_net_get(url, NULL, SOCIAL_ANS_BUF_MAX);
			}
		}
	}

	blocked_by_engine = console_is_active() || network_chat_typing();
	if (blocked_by_engine)
	{
		s_prev_f10 = input_key_is_down(_key_f10);
		s_prev_t = input_key_is_down(_key_t);
		s_prev_f9 = input_key_is_down(_key_f9);
		s_prev_f8 = input_key_is_down(_key_f8);
		s_prev_esc = input_key_is_down(_key_escape);
		return;
	}

	if (faber_social_is_typing())
	{
		handle_typing_keys();
		s_prev_f10 = input_key_is_down(_key_f10);
		s_prev_t = input_key_is_down(_key_t);
		s_prev_f9 = input_key_is_down(_key_f9);
		s_prev_f8 = input_key_is_down(_key_f8);
		s_prev_esc = input_key_is_down(_key_escape);
		return;
	}

	f10_down = input_key_is_down(_key_f10);
	t_down   = input_key_is_down(_key_t);
	f9_down  = input_key_is_down(_key_f9);
	f8_down  = input_key_is_down(_key_f8);
	esc_down = input_key_is_down(_key_escape);

	if (f10_down && !s_prev_f10)
	{
		faber_social_toggle_drawer();
	}
	if (t_down && !s_prev_t && !game_in_progress())
	{
		if (!s_chat_open)
		{
			s_chat_open = TRUE;
			s_chat_input_active = TRUE;
			s_unread_dm_count = 0;
		}
		else
		{
			s_chat_input_active = !s_chat_input_active;
		}
	}
	if (s_invite.active && f9_down && !s_prev_f9)
	{
		if (s_invite.join_address[0] && p2p_join_invite(s_invite.join_address))
			soc_set_toast("Accepted invite - connecting...");
		else
			soc_set_toast("Invite accepted (no host IP advertised)");
		s_invite.active = FALSE;
	}
	if (s_invite.active && f8_down && !s_prev_f8)
	{
		s_invite.active = FALSE;
	}
	if (esc_down && !s_prev_esc)
	{
		if (s_remote_profile.loaded)
			faber_social_close_remote_profile();
		else if (s_chat_open)
			s_chat_open = FALSE;
		else if (s_drawer_open)
			s_drawer_open = FALSE;
	}

	s_prev_f10 = f10_down;
	s_prev_t = t_down;
	s_prev_f9 = f9_down;
	s_prev_f8 = f8_down;
	s_prev_esc = esc_down;
}

void faber_social_draw(boolean in_main_menu)
{
	short screen_left = (short)(-(halo_screen_width() - 640) / 2);
	short screen_right = (short)(640 + (halo_screen_width() - 640) / 2);
	long small_font = tag_loaded('font', "ui\\small_ui");
	long large_font = tag_loaded('font', "ui\\large_ui");
	real_argb_color white = { 1.0f, { 0.96f, 0.98f, 1.0f } };
	real_argb_color cyan  = { 1.0f, { 0.45f, 0.80f, 1.0f } };
	real_argb_color muted = { 1.0f, { 0.65f, 0.76f, 0.88f } };
	real_argb_color green = { 1.0f, { 0.35f, 0.94f, 0.56f } };
	real_argb_color gold  = { 1.0f, { 1.00f, 0.82f, 0.30f } };
	real_argb_color red   = { 1.0f, { 1.00f, 0.42f, 0.34f } };
	short online_friends = 0, i;

	if (small_font == NONE) small_font = large_font;
	if (small_font == NONE) return;

	for (i = 0; i < s_friend_count; i++)
		if (s_friends[i].online) online_friends++;

	/* 1. Compact Bottom-Left Status Chip when in main menu */
	if (in_main_menu && !s_chat_open)
	{
		char chip[96];
		short cx0 = (short)(screen_left + 8), cy0 = 446, cx1 = (short)(cx0 + 220), cy1 = 466;
		boolean chip_hov = (s_hover_x >= cx0 && s_hover_x <= cx1 && s_hover_y >= cy0 && s_hover_y <= cy1);
		firefight_draw_social_header(cx0, cy0, (short)(cx1 - cx0), (short)(cy1 - cy0), s_drawer_open || chip_hov, 0.94f);
		firefight_draw_social_icon(
			(online_friends > 0 || s_online_total > 0) ? FIREFIGHT_SOCIAL_ICON_ONLINE : FIREFIGHT_SOCIAL_ICON_OFFLINE,
			(short)(cx0 + 5), (short)(cy0 + 4), 12,
			(online_friends > 0 || s_online_total > 0) ? 0xFF3CE07AUL : 0xFF8AA4C4UL);
		snprintf(chip, sizeof(chip), "[F10] SOCIAL (%d) | [T] CHAT%s",
			(int)online_friends, (s_unread_dm_count > 0) ? " *" : "");
		soc_draw_text((short)(cx0 + 21), (short)(cx1 - 4), 456.0f, small_font, 0.62f, 0, &white, chip);
	}

	/* 2. Right-Edge Collapsible Social Roster Drawer ([F10]) */
	if (s_drawer_open)
	{
		static char const *const s_tabs[4] = { "FRIENDS", "LOBBY", "RECENT", "REQ" };
		short dx0 = (short)(screen_right - 254), dy0 = 54, dx1 = (short)(screen_right - 6), dy1 = 444;
		char pid[24], gt[32], fc[16], hdr[64];
		short t;

		get_local_identity(pid, sizeof(pid), gt, sizeof(gt), fc, sizeof(fc));
		firefight_draw_social_panel(dx0, dy0, (short)(dx1 - dx0), (short)(dy1 - dy0), 0.96f);
		firefight_draw_social_header((short)(dx0 + 4), (short)(dy0 + 4), (short)(dx1 - dx0 - 8), 22, FALSE, 0.96f);
		firefight_draw_social_icon(FIREFIGHT_SOCIAL_ICON_FRIENDS, (short)(dx0 + 9), (short)(dy0 + 7), 15, 0xFF72E2FFUL);

		snprintf(hdr, sizeof(hdr), "SOCIAL ROSTER | %s", fc);
		soc_draw_text((short)(dx0 + 28), (short)(dx1 - 24), (real)(dy0 + 15), small_font, 0.66f, 0, &cyan, hdr);
		firefight_draw_social_icon(FIREFIGHT_SOCIAL_ICON_CLOSE, (short)(dx1 - 20), (short)(dy0 + 7), 14, 0xFFFF7A7AUL);

		/* 4 Roster Tabs */
		for (t = 0; t < 4; t++)
		{
			short tw = (short)((dx1 - dx0 - 16) / 4);
			short tx0 = (short)(dx0 + 8 + t * tw);
			short tx1 = (short)(tx0 + tw - 2);
			char tlbl[20];
			boolean act = (s_drawer_tab == t);
			boolean hov = (s_hover_x >= tx0 && s_hover_x <= tx1 && s_hover_y >= (short)(dy0 + 30) && s_hover_y <= (short)(dy0 + 48));
			if (t == 3 && s_request_count > 0)
				snprintf(tlbl, sizeof(tlbl), "REQ(%d)", (int)s_request_count);
			else
				snprintf(tlbl, sizeof(tlbl), "%s", s_tabs[t]);
			firefight_draw_social_header(tx0, (short)(dy0 + 30), (short)(tx1 - tx0), 17, act || (t == 3 && s_request_count > 0), act ? 0.98f : (hov ? 0.88f : 0.65f));
			soc_draw_text((short)(tx0 + 2), (short)(tx1 - 2), (real)(dy0 + 38), small_font, 0.56f, 2,
				act ? &white : (hov ? &gold : &cyan), tlbl);
		}

		/* + ADD FRIEND Input Bar */
		soc_border_box((short)(dx0 + 8), (short)(dy0 + 50), (short)(dx1 - 8), (short)(dy0 + 68),
			s_add_friend_active ? 0xEE0D263EUL : 0xCC071322UL,
			s_add_friend_active ? 0xFF72E2FFUL : 0x99389EFFUL);
		{
			char af[48];
			firefight_draw_social_icon(FIREFIGHT_SOCIAL_ICON_KEY, (short)(dx0 + 12), (short)(dy0 + 52), 13, 0xFF72E2FFUL);
			if (s_add_friend_active)
				snprintf(af, sizeof(af), "ADD: %s_", s_add_friend_buf);
			else
				snprintf(af, sizeof(af), "+ ADD FRIEND (CLICK / TYPE CODE)");
			soc_draw_text((short)(dx0 + 28), (short)(dx1 - 12), (real)(dy0 + 59), small_font, 0.55f, 0,
				s_add_friend_active ? &white : &muted, af);
		}

		/* Roster Cards */
		if (s_drawer_tab == _social_tab_requests)
		{
			if (s_request_count == 0)
			{
				soc_draw_text((short)(dx0 + 14), (short)(dx1 - 14), (real)(dy0 + 112), small_font, 0.66f, 2,
					&muted, "NO PENDING REQUESTS");
			}
			for (i = 0; i < 6 && (s_drawer_scroll + i) < s_request_count; i++)
			{
				struct faber_social_request const *rq = &s_requests[s_drawer_scroll + i];
				short ry0 = (short)(dy0 + 74 + i * 48);
				short ry1 = (short)(ry0 + 42);
				soc_border_box((short)(dx0 + 8), ry0, (short)(dx1 - 8), ry1, 0xCC0A1828UL, 0x993CB4FFUL);
				soc_draw_text((short)(dx0 + 14), (short)(dx1 - 14), (real)(ry0 + 11), small_font, 0.66f, 0,
					&white, rq->gamertag[0] ? rq->gamertag : rq->player_id);
				soc_border_box((short)(dx0 + 14), (short)(ry0 + 22), (short)(dx0 + 114), (short)(ry1 - 4), 0xCC0A3018UL, 0xFF3CE07AUL);
				soc_draw_text((short)(dx0 + 14), (short)(dx0 + 114), (real)(ry0 + 30), small_font, 0.55f, 2, &green, "ACCEPT");
				soc_border_box((short)(dx0 + 122), (short)(ry0 + 22), (short)(dx1 - 14), (short)(ry1 - 4), 0xCC2C1010UL, 0xFFFF5858UL);
				soc_draw_text((short)(dx0 + 122), (short)(dx1 - 14), (real)(ry0 + 30), small_font, 0.55f, 2, &red, "DECLINE");
			}
		}
		else if (s_drawer_tab == _social_tab_lobby)
		{
			void *srv = global_network_game_server_get();
			void *cli = global_network_game_client_get();
			struct network_game *ng = srv ? network_game_server_get_game(srv) :
				(cli ? network_game_client_get_game(cli) : NULL);
			short shown = 0;
			if (ng)
			{
				for (i = 0; i < (short)NUMBEROF(ng->players) && shown < 6; i++)
				{
					if (network_player_is_valid(&ng->players[i]))
					{
						char pname[28];
						size_t j = 0;
						short ry0 = (short)(dy0 + 74 + shown * 48);
						short ry1 = (short)(ry0 + 42);
						for (; j < 12 && ng->players[i].name[j] && j + 1 < sizeof(pname); j++)
							pname[j] = (char)(ng->players[i].name[j] & 0x7F);
						pname[j] = '\0';
						soc_border_box((short)(dx0 + 8), ry0, (short)(dx1 - 8), ry1, 0xCC0A1828UL, 0xAA2896FFUL);
						firefight_draw_social_icon(FIREFIGHT_SOCIAL_ICON_CROWN, (short)(dx0 + 12), (short)(ry0 + 5), 14, 0xFFFFD040UL);
						soc_draw_text((short)(dx0 + 30), (short)(dx1 - 14), (real)(ry0 + 12), small_font, 0.68f, 0, &white, pname);
						soc_draw_text((short)(dx0 + 14), (short)(dx1 - 14), (real)(ry0 + 29), small_font, 0.54f, 0, &cyan, "IN CURRENT LOBBY");
						shown++;
					}
				}
			}
			if (shown == 0)
			{
				soc_draw_text((short)(dx0 + 14), (short)(dx1 - 14), (real)(dy0 + 112), small_font, 0.64f, 2,
					&muted, "NO ACTIVE MP LOBBY");
			}
		}
		else
		{
			if (s_friend_count == 0)
			{
				soc_draw_text((short)(dx0 + 14), (short)(dx1 - 14), (real)(dy0 + 114), small_font, 0.64f, 2,
					&muted, "NO FRIENDS ADDED YET");
				soc_draw_text((short)(dx0 + 14), (short)(dx1 - 14), (real)(dy0 + 134), small_font, 0.56f, 2,
					&cyan, "SHARE YOUR CODE ABOVE");
			}
			for (i = 0; i < 6 && (s_drawer_scroll + i) < s_friend_count; i++)
			{
				struct faber_social_friend const *f = &s_friends[s_drawer_scroll + i];
				short ry0 = (short)(dy0 + 74 + i * 54);
				short ry1 = (short)(ry0 + 48);
				boolean row_hov = (s_hover_x >= (short)(dx0 + 8) && s_hover_x <= (short)(dx1 - 8) && s_hover_y >= ry0 && s_hover_y <= ry1);
				firefight_draw_mcc_nameplate((short)(dx0 + 8), ry0, (short)(dx1 - 8), (short)(ry0 + 26),
					f->emblem.nameplate, 0, f->online ? 0.95f : 0.45f);
				soc_quad((short)(dx0 + 8), (short)(ry0 + 26), (short)(dx1 - 8), ry1, 0xDD071222UL);
				soc_border_box((short)(dx0 + 8), ry0, (short)(dx1 - 8), ry1, 0x00000000UL,
					row_hov ? 0xFF72E2FFUL : (f->online ? 0xAA3CE07AUL : 0x663A4A5AUL));
				firefight_draw_player_emblem((short)(dx0 + 12), (short)(ry0 + 4), 18, &f->emblem, f->online ? 1.0f : 0.55f);
				firefight_draw_social_icon(
					f->online ? FIREFIGHT_SOCIAL_ICON_ONLINE : FIREFIGHT_SOCIAL_ICON_OFFLINE,
					(short)(dx0 + 34), (short)(ry0 + 7), 11,
					f->online ? 0xFF3CE07AUL : 0xFF667482UL);
				soc_draw_text((short)(dx0 + 48), (short)(dx1 - 12), (real)(ry0 + 13), small_font, 0.66f, 0,
					f->online ? &white : &muted, f->gamertag);

				soc_draw_text((short)(dx0 + 12), (short)(dx1 - 12), (real)(ry0 + 31), small_font, 0.52f, 0,
					f->online ? &cyan : &muted, f->online ? (f->activity[0] ? f->activity : "Online") : "Offline");

				/* Mini action chips: JOIN / INV / MSG / PROF */
				if (f->joinable && f->join_address[0])
				{
					soc_border_box((short)(dx0 + 12), (short)(ry1 - 12), (short)(dx0 + 56), (short)(ry1 - 2), 0xCC0D3620UL, 0xFF3CE07AUL);
					soc_draw_text((short)(dx0 + 12), (short)(dx0 + 56), (real)(ry1 - 7), small_font, 0.46f, 2, &green, "JOIN");
				}
				soc_border_box((short)(dx0 + 60), (short)(ry1 - 12), (short)(dx0 + 106), (short)(ry1 - 2), 0xCC102B44UL, 0xAA3CB4FFUL);
				soc_draw_text((short)(dx0 + 60), (short)(dx0 + 106), (real)(ry1 - 7), small_font, 0.46f, 2, &cyan, "INV");

				soc_border_box((short)(dx0 + 110), (short)(ry1 - 12), (short)(dx0 + 156), (short)(ry1 - 2), 0xCC102B44UL, 0xAA3CB4FFUL);
				soc_draw_text((short)(dx0 + 110), (short)(dx0 + 156), (real)(ry1 - 7), small_font, 0.46f, 2, &white, "MSG");

				soc_border_box((short)(dx0 + 160), (short)(ry1 - 12), (short)(dx1 - 12), (short)(ry1 - 2), 0xCC182438UL, 0xAAFFD040UL);
				soc_draw_text((short)(dx0 + 160), (short)(dx1 - 12), (real)(ry1 - 7), small_font, 0.46f, 2, &gold, "PROFILE");
			}
		}

		/* Footer hint */
		soc_draw_text((short)(dx0 + 8), (short)(dx1 - 8), (real)(dy1 - 10), small_font, 0.54f, 2, &muted,
			"[F10] HIDE  |  [T] CHAT");
	}

	/* 3. Bottom-Left Docked Chat Panel ([T]) */
	if (s_chat_open)
	{
		static char const *const s_ch_names[3] = { "GLOBAL", "PARTY", "DM" };
		short cx0 = (short)(screen_left + 8), cy0 = 264, cx1 = (short)(cx0 + 324), cy1 = 468;
		short shown = 0;

		firefight_draw_social_panel(cx0, cy0, (short)(cx1 - cx0), (short)(cy1 - cy0), 0.96f);
		firefight_draw_social_header((short)(cx0 + 4), (short)(cy0 + 4), (short)(cx1 - cx0 - 8), 20, FALSE, 0.95f);
		firefight_draw_social_icon(FIREFIGHT_SOCIAL_ICON_CHAT, (short)(cx0 + 8), (short)(cy0 + 6), 14, 0xFF72E2FFUL);

		for (i = 0; i < 3; i++)
		{
			short tx0 = (short)(cx0 + 26 + i * 68);
			short tx1 = (short)(tx0 + 64);
			boolean act = (s_chat_channel == i);
			firefight_draw_social_header(tx0, (short)(cy0 + 4), (short)(tx1 - tx0), 17, act, act ? 0.98f : 0.72f);
			soc_draw_text((short)(tx0 + 2), (short)(tx1 - 2), (real)(cy0 + 12), small_font, 0.55f, 2,
				act ? &white : &cyan, s_ch_names[i]);
		}
		if (s_chat_channel == _chat_channel_dm && s_dm_target_name[0])
			soc_draw_text((short)(cx0 + 234), (short)(cx1 - 24), (real)(cy0 + 12), small_font, 0.54f, 0, &gold, s_dm_target_name);
		firefight_draw_social_icon(FIREFIGHT_SOCIAL_ICON_CLOSE, (short)(cx1 - 19), (short)(cy0 + 6), 13, 0xFFFF7A7AUL);

		/* Messages feed (up to 9 visible matching channel) */
		for (i = (short)(s_message_count - 1 - s_chat_scroll); i >= 0 && shown < 9; i--)
		{
			struct faber_social_message const *m = &s_messages[i];
			char line[240];
			char body_clean[FABER_SOCIAL_MAX_CHAT_LEN];
			if (m->channel != s_chat_channel)
				continue;
			snprintf(body_clean, sizeof(body_clean), "%s", m->body);
			if (config_boolean("social.profanity_filter"))
				text_filter_utf8(body_clean);
			snprintf(line, sizeof(line), "[%s] %s: %s",
				firefight_stats_country_code_str(m->country_idx), m->sender_name, body_clean);
			soc_draw_text((short)(cx0 + 8), (short)(cx1 - 8),
				(real)(cy1 - 34 - shown * 17), small_font, 0.58f, 0,
				(m->channel == _chat_channel_dm) ? &gold : &white, line);
			shown++;
		}
		if (shown == 0)
		{
			soc_draw_text((short)(cx0 + 10), (short)(cx1 - 10), (real)(cy0 + 96), small_font, 0.62f, 2,
				&muted, "NO MESSAGES IN THIS CHANNEL YET");
		}

		/* Input bar */
		soc_border_box((short)(cx0 + 6), (short)(cy1 - 24), (short)(cx1 - 6), (short)(cy1 - 5),
			s_chat_input_active ? 0xEE0D263EUL : 0xBB071322UL,
			s_chat_input_active ? 0xFF72E2FFUL : 0x882896FFUL);
		{
			char inp[FABER_SOCIAL_MAX_CHAT_LEN + 24];
			if (s_chat_input_active)
				snprintf(inp, sizeof(inp), "> %s_", s_chat_input);
			else
				snprintf(inp, sizeof(inp), "Click here or press [T] to type (/w name msg)...");
			soc_draw_text((short)(cx0 + 10), (short)(cx1 - 10), (real)(cy1 - 14), small_font, 0.58f, 0,
				s_chat_input_active ? &white : &muted, inp);
		}
	}

	/* 4. Live Invite Toast (when not covered by chat) */
	if (s_invite.active)
	{
		short ix0 = (short)(screen_left + 8), iy0 = s_chat_open ? 210 : 396;
		short ix1 = (short)(ix0 + 292), iy1 = (short)(iy0 + 46);
		char title[96];
		firefight_draw_social_panel(ix0, iy0, (short)(ix1 - ix0), (short)(iy1 - iy0), 0.96f);
		firefight_draw_social_header((short)(ix0 + 3), (short)(iy0 + 3), (short)(ix1 - ix0 - 6), 16, TRUE, 0.95f);
		firefight_draw_social_icon(FIREFIGHT_SOCIAL_ICON_INVITE, (short)(ix0 + 7), (short)(iy0 + 5), 12, 0xFFFFD040UL);
		snprintf(title, sizeof(title), "INVITE FROM %s", s_invite.from_name[0] ? s_invite.from_name : "FRIEND");
		soc_draw_text((short)(ix0 + 23), (short)(ix1 - 8), (real)(iy0 + 11), small_font, 0.64f, 0, &gold, title);
		soc_draw_text((short)(ix0 + 8), (short)(ix1 - 8), (real)(iy0 + 25), small_font, 0.54f, 0, &white, s_invite.map_mode);
		soc_draw_text((short)(ix0 + 8), (short)(ix1 - 8), (real)(iy0 + 38), small_font, 0.54f, 0, &green,
			"[F9] ACCEPT   |   [F8] DECLINE");
	}

	/* 5. Transient Status Toast */
	if (s_status_toast[0] && system_milliseconds() < s_status_toast_until_ms)
	{
		firefight_draw_social_header((short)(screen_right - 254), 446, 248, 22, TRUE, 0.94f);
		soc_draw_text((short)(screen_right - 248), (short)(screen_right - 12), 457.0f, small_font, 0.60f, 2,
			&green, s_status_toast);
	}
}

boolean faber_social_handle_pointer(struct halo_ui_pointer const *pointer)
{
	short screen_left = (short)(-(halo_screen_width() - 640) / 2);
	short screen_right = (short)(640 + (halo_screen_width() - 640) / 2);
	short cx, cy, i;

	if (!pointer)
		return FALSE;

	s_hover_x = pointer->x;
	s_hover_y = pointer->y;

	/* Scroll wheel over open drawer or chat */
	if (pointer->wheel_steps != 0)
	{
		short dx0 = (short)(screen_right - 254);
		if (s_drawer_open && pointer->x >= dx0)
		{
			s_drawer_scroll = (short)PIN(s_drawer_scroll - pointer->wheel_steps, 0, MAX(0, s_friend_count - 4));
			return TRUE;
		}
		if (s_chat_open && pointer->x <= (short)(screen_left + 332) && pointer->y >= 264)
		{
			s_chat_scroll = (short)PIN(s_chat_scroll + pointer->wheel_steps, 0, MAX(0, s_message_count - 6));
			return TRUE;
		}
	}

	if (pointer->left_clicks == 0)
		return FALSE;

	cx = pointer->click_x;
	cy = pointer->click_y;

	/* Status chip click */
	if (!s_chat_open && cx >= (short)(screen_left + 8) && cx <= (short)(screen_left + 228) && cy >= 446 && cy <= 466)
	{
		faber_social_toggle_drawer();
		return TRUE;
	}

	/* Invite toast click */
	if (s_invite.active)
	{
		short iy0 = s_chat_open ? 210 : 396;
		if (cx >= (short)(screen_left + 8) && cx <= (short)(screen_left + 300) && cy >= iy0 && cy <= (short)(iy0 + 46))
		{
			if (cx < (short)(screen_left + 150))
			{
				if (s_invite.join_address[0]) p2p_join_invite(s_invite.join_address);
				s_invite.active = FALSE;
			}
			else
			{
				s_invite.active = FALSE;
			}
			return TRUE;
		}
	}

	/* Chat panel clicks */
	if (s_chat_open)
	{
		short cx0 = (short)(screen_left + 8), cy0 = 264, cx1 = (short)(cx0 + 324), cy1 = 468;
		if (cx >= cx0 && cx <= cx1 && cy >= cy0 && cy <= cy1)
		{
			if (cx >= (short)(cx1 - 22) && cy <= (short)(cy0 + 22))
			{
				s_chat_open = FALSE;
				s_chat_input_active = FALSE;
				return TRUE;
			}
			if (cy >= (short)(cy0 + 2) && cy <= (short)(cy0 + 22))
			{
				for (i = 0; i < 3; i++)
				{
					short tx0 = (short)(cx0 + 26 + i * 68);
					if (cx >= tx0 && cx <= (short)(tx0 + 64))
					{
						s_chat_channel = i;
						s_chat_scroll = 0;
						if (i == _chat_channel_dm) s_unread_dm_count = 0;
						return TRUE;
					}
				}
			}
			if (cy >= (short)(cy1 - 26))
			{
				s_chat_input_active = TRUE;
				s_add_friend_active = FALSE;
			}
			return TRUE;
		}
	}

	/* Social Drawer clicks */
	if (s_drawer_open)
	{
		short dx0 = (short)(screen_right - 254), dy0 = 54, dx1 = (short)(screen_right - 6), dy1 = 444;
		if (cx >= dx0 && cx <= dx1 && cy >= dy0 && cy <= dy1)
		{
			/* Close X */
			if (cx >= (short)(dx1 - 24) && cy <= (short)(dy0 + 24))
			{
				s_drawer_open = FALSE;
				s_add_friend_active = FALSE;
				return TRUE;
			}
			/* Tabs */
			if (cy >= (short)(dy0 + 28) && cy <= (short)(dy0 + 48))
			{
				short tw = (short)((dx1 - dx0 - 16) / 4);
				short t = (short)PIN((cx - (dx0 + 8)) / MAX(1, tw), 0, 3);
				s_drawer_tab = t;
				s_drawer_scroll = 0;
				return TRUE;
			}
			/* Add Friend bar */
			if (cy >= (short)(dy0 + 49) && cy <= (short)(dy0 + 69))
			{
				s_add_friend_active = TRUE;
				s_chat_input_active = FALSE;
				return TRUE;
			}
			/* Requests buttons */
			if (s_drawer_tab == _social_tab_requests)
			{
				for (i = 0; i < 6 && (s_drawer_scroll + i) < s_request_count; i++)
				{
					short ry0 = (short)(dy0 + 74 + i * 48);
					short ry1 = (short)(ry0 + 42);
					if (cy >= ry0 && cy <= ry1)
					{
						char pid[24], gt[32], fc[16], e_tgt[48], body[256];
						boolean acc = (cx < (short)(dx0 + 118));
						get_local_identity(pid, sizeof(pid), gt, sizeof(gt), fc, sizeof(fc));
						json_escape(s_requests[s_drawer_scroll + i].player_id, e_tgt, sizeof(e_tgt));
						snprintf(body, sizeof(body),
							"{\"action\":\"friend_respond\",\"player_id\":\"%s\",\"from_id\":\"%s\",\"accept\":%s}",
							pid, e_tgt, acc ? "true" : "false");
						dispatch_social_post(body);
						s_last_poll_ms = 0;
						soc_set_toast(acc ? "Friend added!" : "Request declined");
						return TRUE;
					}
				}
			}
			else if (s_drawer_tab == _social_tab_friends || s_drawer_tab == _social_tab_recent)
			{
				for (i = 0; i < 6 && (s_drawer_scroll + i) < s_friend_count; i++)
				{
					short ry0 = (short)(dy0 + 74 + i * 54);
					short ry1 = (short)(ry0 + 48);
					struct faber_social_friend const *f = &s_friends[s_drawer_scroll + i];
					if (cy >= ry0 && cy <= ry1)
					{
						if (cy >= (short)(ry1 - 14))
						{
							if (cx <= (short)(dx0 + 58) && f->joinable && f->join_address[0])
								p2p_join_invite(f->join_address);
							else if (cx <= (short)(dx0 + 108))
								faber_social_send_invite(f->player_id);
							else if (cx <= (short)(dx0 + 158))
								faber_social_open_dm(f->player_id, f->gamertag);
							else
								faber_social_inspect_profile(f->player_id, f->gamertag);
						}
						else
						{
							faber_social_inspect_profile(f->player_id, f->gamertag);
						}
						return TRUE;
					}
				}
			}
			return TRUE;
		}
	}

	return FALSE;
}
