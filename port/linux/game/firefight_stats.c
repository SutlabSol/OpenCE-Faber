/*
FIREFIGHT_STATS.C

Persistent per-profile Firefight statistics, personal best record tracker,
and web-ready JSON exporter:
- Per-Profile Identity (`player_id` 16-hex public ID + `stats_key` 32-hex secret key)
- Per-Map Firefight Personal Best High Scores (best_score, best_set, best_round,
  best_wave, best_seconds, best_difficulty, best_skulls, best_medals)
- Lifetime Firefight Career Stats (total_matches, total_sets_completed,
  total_waves_cleared, total_kills, total_boss_kills, total_score,
  total_seconds, total_deaths, total_assists, best_kill_spree, medal_counts[38])
- Saved in each player profile's directory as `firefight_records.txt`
- Exported as `firefight_stats_export.json` for web dashboard sync & local viewing
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <time.h>

#include "cseries/cseries.h"
#include <xtl.h>
#include "game/cheats.h"
#include "game/game.h"
#include "game/game_engine.h"
#include "game/game_engine_place.h"
#include "game/players.h"
#include "game_modes.h"
#include "interface/player_ui.h"
#include "memory/data.h"
#include "saved games/player_profile.h"
#include "objects/objects.h"
#include "units/units.h"
#include "scenario/scenario.h"
#include "scenario/scenario_definitions.h"
#include "tag_files/tag_files.h"
#include "tag_files/tag_groups.h"

#include "halo_firefight.h"
#include "halo_skulls.h"
#include "campaign_score.h"
#include "campaign_medals.h"
#include "faber_events.h"
#include "faber_armor.h"
#include "faber_guide.h"
#include "faber_lite_loader.h"
#include "interface/hud_messaging.h"
#include "../src/posix.h"

/* ---------- constants */

#define FIREFIGHT_RECORDS_FILE "firefight_records.txt"
#define FIREFIGHT_EXPORT_JSON_FILE "firefight_stats_export.json"
#define DEFAULT_HALO_STATS_API_URL "https://halostats.cc/api/stats"
#define MAX_TRACKED_MAPS 64

/* ---------- externs */

struct network_game_server;
extern struct game_variant global_variant;
extern int g_forge_session_enabled;
extern struct network_game_server *global_network_game_server_get(void);
void platform_log(const char *format, ...);
FILE *platform_fopen_host(const char *path, const char *mode);
boolean multiplayer_gamemode_is_ranked(void);
boolean player_profile_get_enclosing_directory_path(long profile, char *full_path);
int config_boolean(const char *name);
const char *config_string(const char *name);
int config_write(const char *name, const char *value);
int platform_open_url(const char *url);
int platform_open_web_overlay(const char *url);
void platform_clipboard_set(const char *text);
unsigned long system_milliseconds(void);
void p2p_hardware_id(char *hex, int size);
void p2p_ed25519_public(const unsigned char *seed, unsigned char *public_key, unsigned char *x25519_secret);
void p2p_ed25519_sign(const unsigned char *seed, const unsigned char *public_key, const void *message, int size, unsigned char *signature);
int posix_command_line_argument(int index, char *buffer, unsigned long size);
int posix_register_url_scheme(const char *scheme, const char *description);
int posix_socket(int family, int type, int protocol);
int posix_socket_close(int socket);
int posix_socket_bind(int socket, const void *address, int address_length);
int posix_socket_connect(int socket, const void *address, int address_length);
int posix_socket_listen(int socket, int backlog);
int posix_socket_accept(int socket, void *address, int *address_length);
int posix_socket_send(int socket, const void *buffer, int length, int flags);
int posix_socket_recv(int socket, void *buffer, int length, int flags);
int posix_socket_setsockopt(int socket, int level, int name, const void *value, int length);
int update_request(
	const char *method,
	const char *url,
	const char *headers,
	const char *body,
	char *response,
	int response_size,
	char *error,
	int error_size);

/* ---------- structures */

struct halo_achievement_def
{
	char const *key;
	wchar_t const *title;
	wchar_t const *desc;
	short points;
};

static struct halo_achievement_def const s_achievement_defs[HALO_ACHIEVEMENT_COUNT] =
{
	/* 0..9: Finishing each Campaign level (10 x 10 = 100 pts) */
	{ "camp_a10", L"PILLAR OF AUTUMN", L"FINISH LEVEL A10", 10 },
	{ "camp_a30", L"HALO", L"FINISH LEVEL A30", 10 },
	{ "camp_a50", L"TRUTH & RECON", L"FINISH LEVEL A50", 10 },
	{ "camp_b30", L"SILENT CARTOG.", L"FINISH LEVEL B30", 10 },
	{ "camp_b40", L"CONTROL ROOM", L"FINISH LEVEL B40", 10 },
	{ "camp_c10", L"343 GUILTY SPARK", L"FINISH LEVEL C10", 10 },
	{ "camp_c20", L"THE LIBRARY", L"FINISH LEVEL C20", 10 },
	{ "camp_c40", L"TWO BETRAYALS", L"FINISH LEVEL C40", 10 },
	{ "camp_d20", L"KEYES", L"FINISH LEVEL D20", 10 },
	{ "camp_d40", L"THE MAW", L"FINISH LEVEL D40", 10 },
	/* 10..12: Finishing a Campaign level on Normal, Heroic, Legendary (10 + 15 + 25 = 50 pts) */
	{ "lvl_normal", L"LVL: NORMAL", L"LEVEL ON NORMAL", 10 },
	{ "lvl_heroic", L"LVL: HEROIC", L"LEVEL ON HEROIC", 15 },
	{ "lvl_legendary", L"LVL: LEGENDARY", L"LEVEL ON LEGENDARY", 25 },
	/* 13..16: Finishing full Campaign & on Normal, Heroic, Legendary (40 + 50 + 75 + 125 = 290 pts) */
	{ "camp_complete", L"FINISH CAMPAIGN", L"ALL 10 MISSIONS", 40 },
	{ "camp_normal", L"CAMP: NORMAL", L"CAMPAIGN NORMAL", 50 },
	{ "camp_heroic", L"CAMP: HEROIC", L"CAMPAIGN HEROIC", 75 },
	{ "camp_legendary", L"CAMP: LEGENDARY", L"CAMPAIGN LEGENDARY", 125 },
	/* 17..27: Complete 1 Set Firefight + 1 Set on each map (30 + 10 x 25 = 280 pts) */
	{ "ff_first_set", L"FF: 1ST SET", L"COMPLETE 1 SET", 30 },
	{ "ff_set_a10", L"FF SET: A10", L"1 SET ON AUTUMN", 25 },
	{ "ff_set_a30", L"FF SET: A30", L"1 SET ON HALO", 25 },
	{ "ff_set_a50", L"FF SET: A50", L"1 SET ON T&R", 25 },
	{ "ff_set_b30", L"FF SET: B30", L"1 SET ON CARTOG.", 25 },
	{ "ff_set_b40", L"FF SET: B40", L"1 SET ON AOTCR", 25 },
	{ "ff_set_c10", L"FF SET: C10", L"1 SET ON 343 GS", 25 },
	{ "ff_set_c20", L"FF SET: C20", L"1 SET ON LIBRARY", 25 },
	{ "ff_set_c40", L"FF SET: C40", L"1 SET ON TB", 25 },
	{ "ff_set_d20", L"FF SET: D20", L"1 SET ON KEYES", 25 },
	{ "ff_set_d40", L"FF SET: D40", L"1 SET ON THE MAW", 25 },
	/* 28..38: Achievements for each Skull that appears on a map + Elite Skull-Carrier (10 x 25 + 30 = 280 pts) */
	{ "skull_iron", L"SKULL: IRON", L"FOUND ON A10", 25 },
	{ "skull_mythic", L"SKULL: MYTHIC", L"FOUND ON A30", 25 },
	{ "skull_boom", L"SKULL: BOOM", L"FOUND ON A50", 25 },
	{ "skull_bandanna", L"SKULL: BANDANNA", L"FOUND ON B30", 25 },
	{ "skull_fog", L"SKULL: FOG", L"FOUND ON B40", 25 },
	{ "skull_famine", L"SKULL: FAMINE", L"FOUND ON C10", 25 },
	{ "skull_black_eye", L"SKULL: BLACK EYE", L"FOUND ON C20", 25 },
	{ "skull_eye_patch", L"SKULL: EYE PATCH", L"FOUND ON C40", 25 },
	{ "skull_recession", L"SKULL: RECESSION", L"FOUND ON D20", 25 },
	{ "skull_malfunction", L"SKULL: MALFUNC.", L"FOUND ON D40", 25 },
	{ "skull_elite_hunter", L"SKULL: ELITE DROP", L"SLAIN ELITE CARRIER", 30 },
	{ "skull_collector", L"HEADHUNTER", L"UNLOCK ALL 40 SKULLS", 50 }
};

struct firefight_stored_map_entry
{
	char map_key[32];
	boolean valid;
	struct firefight_map_record record;
};

struct firefight_telemetry_session
{
	char category[24];          /* "campaign" | "firefight" | "multiplayer" | "ranked" | "auto_sync" */
	char player_name[64];
	char map_name[32];
	short difficulty;
	long score;
	long kills;
	long deaths;
	long sets_completed;
	long rounds_completed;
	long waves_completed;
	long generators_defended;
	long duration_seconds;
	long skulls_unlocked_count;
	/* Ranked peer attestation metadata (only populated on untainted Ranked matches) */
	boolean has_attestation;
	char att_match_id[20];
	short att_player_count;
	short att_won;
	long att_kills;
	long att_deaths;
	long att_score;
	boolean att_is_host;
};

struct firefight_telemetry_post_job
{
	char url[512];
	char headers[768];
	char *json_payload;
};

/* ---------- globals */

static struct firefight_career_stats g_career_stats;
static struct firefight_emblem_info g_profile_emblem = { 0, 1, TRUE, 11, 0, 3, 0 };
static long s_session_player_medals[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];
static short s_session_player_medal_counts[HALO_PORT_MAXIMUM_NETWORK_PLAYERS][38];
static long s_session_start_xp = -1;
static long s_session_combat_xp = 0;
static long s_session_medal_xp = 0;
static long s_session_bonus_xp = 0;
static boolean g_career_loaded = FALSE;
static boolean g_profile_records_dirty = FALSE;
static struct firefight_stored_map_entry g_map_records[MAX_TRACKED_MAPS];
static short g_map_record_count = 0;
static long g_loaded_profile_index = NONE;
static char g_player_id[17] = "";
static char g_stats_key[33] = "";
static char g_cached_dev_id[17] = "";
static char g_cached_dev_key[33] = "";
static boolean g_cached_dev_identity_checked = FALSE;
static boolean g_cached_dev_identity_valid = FALSE;
static char g_active_link_code[8] = "";
static unsigned long g_active_link_expiry_ms = 0;
static volatile boolean g_pending_link_popup = FALSE;
static boolean g_loopback_server_started = FALSE;
static volatile long s_loopback_stop = 0;

static struct firefight_campaign_mission_rec g_camp_missions[FIREFIGHT_CAMPAIGN_MISSION_COUNT];
static struct firefight_recent_match g_recent_matches[FIREFIGHT_RECENT_MATCH_MAX];
static short g_recent_match_count = 0;
static struct firefight_gametype_stats g_gametype_stats[FIREFIGHT_MP_GAMETYPE_COUNT];
static struct firefight_gametype_stats g_custom_social_stats;
static long g_total_challenges_completed = 0;
static short g_pinned_achievements[4] =
{
	_ach_camp_legendary, _ach_ff_first_set, _ach_skull_elite_hunter, _ach_skull_collector
};
static short g_country_code_idx = 0;
static char g_clan_tag[8] = "";

static char const *const s_mp_gametype_keys[FIREFIGHT_MP_GAMETYPE_COUNT] =
{
	"slayer", "ctf", "oddball", "koth", "race", "swat", "infection", "gun_game"
};

static char const *const s_country_codes[FIREFIGHT_NAMEPLATE_FLAG_COUNT] =
{
	"AU", "NZ", "US", "UK", "CA", "JP", "DE", "FR", "BR", "MX", "SE", "KR",
	"IE", "SC", "ES", "IT", "NL", "PL", "NO", "FI", "AR", "CL", "PH", "ZA"
};

static char const *const s_country_names[FIREFIGHT_NAMEPLATE_FLAG_COUNT] =
{
	"Australia", "New Zealand", "United States", "United Kingdom",
	"Canada", "Japan", "Germany", "France",
	"Brazil", "Mexico", "Sweden", "South Korea",
	"Ireland", "Scotland", "Spain", "Italy",
	"Netherlands", "Poland", "Norway", "Finland",
	"Argentina", "Chile", "Philippines", "South Africa"
};

static short s_cos_armor_fx = 0;
static short s_cos_weapon_skin = 0;
static short s_cos_armor_skin = 0;
static boolean s_cos_visor_enabled = TRUE;
static boolean s_cos_armor_fx_enabled = TRUE;
static boolean s_cos_wskin_enabled = TRUE;
static boolean s_cos_askin_enabled = TRUE;

static void reset_extended_profile_state(void)
{
	short i;
	for (i = 0; i < FIREFIGHT_CAMPAIGN_MISSION_COUNT; i++)
	{
		csmemset(&g_camp_missions[i], 0, sizeof(g_camp_missions[i]));
		g_camp_missions[i].best_difficulty = -1;
	}
	csmemset(g_recent_matches, 0, sizeof(g_recent_matches));
	g_recent_match_count = 0;
	csmemset(g_gametype_stats, 0, sizeof(g_gametype_stats));
	csmemset(&g_custom_social_stats, 0, sizeof(g_custom_social_stats));
	g_total_challenges_completed = 0;
	g_pinned_achievements[0] = _ach_camp_legendary;
	g_pinned_achievements[1] = _ach_ff_first_set;
	g_pinned_achievements[2] = _ach_skull_elite_hunter;
	g_pinned_achievements[3] = _ach_skull_collector;
	g_country_code_idx = 0;
	g_clan_tag[0] = '\0';
	s_cos_armor_fx = 0;
	s_cos_weapon_skin = 0;
	s_cos_armor_skin = 0;
	s_cos_visor_enabled = TRUE;
	s_cos_armor_fx_enabled = TRUE;
	s_cos_wskin_enabled = TRUE;
	s_cos_askin_enabled = TRUE;
	faber_events_reset_profile_state();
	faber_armor_reset_profile_state();
}

static void sanitize_colon_field(char const *src, char *dst, size_t cap)
{
	size_t i = 0;
	if (!dst || cap == 0)
		return;
	if (!src)
	{
		dst[0] = '\0';
		return;
	}
	while (*src && i + 1 < cap)
	{
		unsigned char c = (unsigned char)*src++;
		if (c == ':' || c == '\r' || c == '\n')
			dst[i++] = '_';
		else if (c >= 32 && c < 127)
			dst[i++] = (char)c;
	}
	dst[i] = '\0';
}

static void record_recent_match_entry_ext(
	char const *map_key,
	char const *mode_name,
	char const *gametype_key,
	char const *variant_name,
	boolean modified,
	char const *mod_tags,
	boolean won,
	short kills,
	short deaths,
	short assists,
	long score)
{
	struct firefight_recent_match m;
	csmemset(&m, 0, sizeof(m));
	snprintf(m.map_name, sizeof(m.map_name), "%s", (map_key && map_key[0]) ? map_key : "map");
	snprintf(m.mode_name, sizeof(m.mode_name), "%s", (mode_name && mode_name[0]) ? mode_name : "Match");
	if (gametype_key && gametype_key[0])
		sanitize_colon_field(gametype_key, m.gametype_key, sizeof(m.gametype_key));
	if (variant_name && variant_name[0])
		sanitize_colon_field(variant_name, m.variant_name, sizeof(m.variant_name));
	m.modified = modified ? TRUE : FALSE;
	if (mod_tags && mod_tags[0])
		sanitize_colon_field(mod_tags, m.mod_tags, sizeof(m.mod_tags));
	m.won = won ? TRUE : FALSE;
	m.kills = kills;
	m.deaths = deaths;
	m.assists = assists;
	m.score = score;
	m.timestamp_utc = (long)time(NULL);

	if (g_recent_match_count >= FIREFIGHT_RECENT_MATCH_MAX)
	{
		memmove(&g_recent_matches[1], &g_recent_matches[0],
			sizeof(g_recent_matches[0]) * (FIREFIGHT_RECENT_MATCH_MAX - 1));
	}
	else
	{
		if (g_recent_match_count > 0)
		{
			memmove(&g_recent_matches[1], &g_recent_matches[0],
				sizeof(g_recent_matches[0]) * (size_t)g_recent_match_count);
		}
		g_recent_match_count++;
	}
	g_recent_matches[0] = m;
}

static void record_recent_match_entry(
	char const *map_key,
	char const *mode_name,
	boolean won,
	short kills,
	short deaths,
	short assists,
	long score)
{
	record_recent_match_entry_ext(map_key, mode_name, "", "", FALSE, "", won, kills, deaths, assists, score);
}

/* ---------- Pure-C89 SHA-256 & HMAC-SHA256 Anti-Spoofing Helpers ---------- */

#define FABER_ROTR32(x, n) (((x) >> (n)) | ((x) << (32 - (n))))

struct faber_sha256_ctx
{
	uint32_t state[8];
	uint64_t total_len;
	unsigned char buf[64];
	size_t buf_len;
};

static uint32_t const s_sha256_k[64] =
{
	0x428a2f98U, 0x71374491U, 0xb5c0fbcfU, 0xe9b5dba5U, 0x3956c25bU, 0x59f111f1U, 0x923f82a4U, 0xab1c5ed5U,
	0xd807aa98U, 0x12835b01U, 0x243185beU, 0x550c7dc3U, 0x72be5d74U, 0x80deb1feU, 0x9bdc06a7U, 0xc19bf174U,
	0xe49b69c1U, 0xefbe4786U, 0x0fc19dc6U, 0x240ca1ccU, 0x2de92c6fU, 0x4a7484aaU, 0x5cb0a9dcU, 0x76f988daU,
	0x983e5152U, 0xa831c66dU, 0xb00327c8U, 0xbf597fc7U, 0xc6e00bf3U, 0xd5a79147U, 0x06ca6351U, 0x14292967U,
	0x27b70a85U, 0x2e1b2138U, 0x4d2c6dfcU, 0x53380d13U, 0x650a7354U, 0x766a0abbU, 0x81c2c92eU, 0x92722c85U,
	0xa2bfe8a1U, 0xa81a664bU, 0xc24b8b70U, 0xc76c51a3U, 0xd192e819U, 0xd6990624U, 0xf40e3585U, 0x106aa070U,
	0x19a4c116U, 0x1e376c08U, 0x2748774cU, 0x34b0bcb5U, 0x391c0cb3U, 0x4ed8aa4aU, 0x5b9cca4fU, 0x682e6ff3U,
	0x748f82eeU, 0x78a5636fU, 0x84c87814U, 0x8cc70208U, 0x90befffaU, 0xa4506cebU, 0xbef9a3f7U, 0xc67178f2U
};

static void faber_sha256_transform(struct faber_sha256_ctx *ctx, unsigned char const block[64])
{
	uint32_t w[64];
	uint32_t a, b, c, d, e, f, g, h;
	int i;

	for (i = 0; i < 16; i++)
	{
		int o = i * 4;
		w[i] = ((uint32_t)block[o] << 24) | ((uint32_t)block[o + 1] << 16) |
			((uint32_t)block[o + 2] << 8) | (uint32_t)block[o + 3];
	}
	for (i = 16; i < 64; i++)
	{
		uint32_t s0 = FABER_ROTR32(w[i - 15], 7) ^ FABER_ROTR32(w[i - 15], 18) ^ (w[i - 15] >> 3);
		uint32_t s1 = FABER_ROTR32(w[i - 2], 17) ^ FABER_ROTR32(w[i - 2], 19) ^ (w[i - 2] >> 10);
		w[i] = w[i - 16] + s0 + w[i - 7] + s1;
	}
	a = ctx->state[0]; b = ctx->state[1]; c = ctx->state[2]; d = ctx->state[3];
	e = ctx->state[4]; f = ctx->state[5]; g = ctx->state[6]; h = ctx->state[7];
	for (i = 0; i < 64; i++)
	{
		uint32_t S1 = FABER_ROTR32(e, 6) ^ FABER_ROTR32(e, 11) ^ FABER_ROTR32(e, 25);
		uint32_t ch = (e & f) ^ ((~e) & g);
		uint32_t t1 = h + S1 + ch + s_sha256_k[i] + w[i];
		uint32_t S0 = FABER_ROTR32(a, 2) ^ FABER_ROTR32(a, 13) ^ FABER_ROTR32(a, 22);
		uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
		uint32_t t2 = S0 + maj;
		h = g; g = f; f = e; e = d + t1;
		d = c; c = b; b = a; a = t1 + t2;
	}
	ctx->state[0] += a; ctx->state[1] += b; ctx->state[2] += c; ctx->state[3] += d;
	ctx->state[4] += e; ctx->state[5] += f; ctx->state[6] += g; ctx->state[7] += h;
}

static void faber_sha256_init(struct faber_sha256_ctx *ctx)
{
	ctx->state[0] = 0x6a09e667U; ctx->state[1] = 0xbb67ae85U;
	ctx->state[2] = 0x3c6ef372U; ctx->state[3] = 0xa54ff53aU;
	ctx->state[4] = 0x510e527fU; ctx->state[5] = 0x9b05688cU;
	ctx->state[6] = 0x1f83d9abU; ctx->state[7] = 0x5be0cd19U;
	ctx->total_len = 0;
	ctx->buf_len = 0;
}

static void faber_sha256_update(struct faber_sha256_ctx *ctx, void const *data, size_t len)
{
	unsigned char const *p = (unsigned char const *)data;
	while (len > 0)
	{
		size_t take = 64 - ctx->buf_len;
		if (take > len) take = len;
		memcpy(ctx->buf + ctx->buf_len, p, take);
		ctx->buf_len += take;
		ctx->total_len += (uint64_t)take;
		p += take;
		len -= take;
		if (ctx->buf_len == 64)
		{
			faber_sha256_transform(ctx, ctx->buf);
			ctx->buf_len = 0;
		}
	}
}

static void faber_sha256_final(struct faber_sha256_ctx *ctx, unsigned char out[32])
{
	uint64_t bit_len = ctx->total_len * 8ULL;
	size_t i;
	ctx->buf[ctx->buf_len++] = 0x80;
	if (ctx->buf_len > 56)
	{
		while (ctx->buf_len < 64)
			ctx->buf[ctx->buf_len++] = 0;
		faber_sha256_transform(ctx, ctx->buf);
		ctx->buf_len = 0;
	}
	while (ctx->buf_len < 56)
		ctx->buf[ctx->buf_len++] = 0;
	for (i = 0; i < 8; i++)
		ctx->buf[56 + i] = (unsigned char)((bit_len >> (56 - i * 8)) & 0xFF);
	faber_sha256_transform(ctx, ctx->buf);
	for (i = 0; i < 8; i++)
	{
		out[i * 4 + 0] = (unsigned char)((ctx->state[i] >> 24) & 0xFF);
		out[i * 4 + 1] = (unsigned char)((ctx->state[i] >> 16) & 0xFF);
		out[i * 4 + 2] = (unsigned char)((ctx->state[i] >> 8) & 0xFF);
		out[i * 4 + 3] = (unsigned char)(ctx->state[i] & 0xFF);
	}
}

static void faber_sha256(void const *data, size_t len, unsigned char out[32])
{
	struct faber_sha256_ctx ctx;
	faber_sha256_init(&ctx);
	if (data && len > 0)
		faber_sha256_update(&ctx, data, len);
	faber_sha256_final(&ctx, out);
}

static void faber_bytes_to_hex(unsigned char const *bytes, size_t len, char *out_hex)
{
	static char const hex_lut[] = "0123456789abcdef";
	size_t i;
	for (i = 0; i < len; i++)
	{
		out_hex[i * 2] = hex_lut[(bytes[i] >> 4) & 0x0F];
		out_hex[i * 2 + 1] = hex_lut[bytes[i] & 0x0F];
	}
	out_hex[len * 2] = '\0';
}

static void faber_hmac_sha256(
	void const *key,
	size_t key_len,
	void const *data,
	size_t data_len,
	unsigned char out[32])
{
	unsigned char k_pad[64];
	unsigned char i_pad[64];
	unsigned char o_pad[64];
	unsigned char inner_hash[32];
	struct faber_sha256_ctx ctx;
	size_t i;

	memset(k_pad, 0, sizeof(k_pad));
	if (key && key_len > 64)
		faber_sha256(key, key_len, k_pad);
	else if (key && key_len > 0)
		memcpy(k_pad, key, key_len);

	for (i = 0; i < 64; i++)
	{
		i_pad[i] = (unsigned char)(k_pad[i] ^ 0x36);
		o_pad[i] = (unsigned char)(k_pad[i] ^ 0x5c);
	}

	faber_sha256_init(&ctx);
	faber_sha256_update(&ctx, i_pad, 64);
	if (data && data_len > 0)
		faber_sha256_update(&ctx, data, data_len);
	faber_sha256_final(&ctx, inner_hash);

	faber_sha256_init(&ctx);
	faber_sha256_update(&ctx, o_pad, 64);
	faber_sha256_update(&ctx, inner_hash, 32);
	faber_sha256_final(&ctx, out);
}

static void faber_hmac_sha256_hex(
	void const *key,
	size_t key_len,
	void const *data,
	size_t data_len,
	char out_hex[65])
{
	unsigned char dig[32];
	faber_hmac_sha256(key, key_len, data, data_len, dig);
	faber_bytes_to_hex(dig, 32, out_hex);
}

static int faber_consttime_eq_hex(char const *a, char const *b, size_t len)
{
	unsigned int diff = 0;
	size_t i;
	if (!a || !b)
		return 0;
	for (i = 0; i < len; i++)
	{
		unsigned char ca = (unsigned char)a[i];
		unsigned char cb = (unsigned char)b[i];
		if (ca >= 'A' && ca <= 'F') ca = (unsigned char)(ca - 'A' + 'a');
		if (cb >= 'A' && cb <= 'F') cb = (unsigned char)(cb - 'A' + 'a');
		diff |= (unsigned int)(ca ^ cb);
	}
	return diff == 0;
}

static void derive_wire_auth_secret(char const *stats_key, char out_hex[65])
{
	char preimage[96];
	unsigned char dig[32];
	snprintf(preimage, sizeof(preimage), "faber_auth_v1:%s", (stats_key && stats_key[0]) ? stats_key : "0");
	faber_sha256(preimage, strlen(preimage), dig);
	faber_bytes_to_hex(dig, 32, out_hex);
}

static void derive_ed25519_keypair(
	char const *stats_key,
	unsigned char out_seed[32],
	unsigned char out_pub[32],
	char out_prefixed[80])
{
	char preimage[96];
	unsigned char seed[32];
	unsigned char pub[32];
	unsigned char x25519_tmp[32];
	char pub_hex[65];

	snprintf(preimage, sizeof(preimage), "faber_ed25519_v1:%s", (stats_key && stats_key[0]) ? stats_key : "0");
	faber_sha256(preimage, strlen(preimage), seed);
	p2p_ed25519_public(seed, pub, x25519_tmp);
	csmemset(x25519_tmp, 0, sizeof(x25519_tmp));

	if (out_seed)
		memcpy(out_seed, seed, 32);
	if (out_pub)
		memcpy(out_pub, pub, 32);
	if (out_prefixed)
	{
		faber_bytes_to_hex(pub, 32, pub_hex);
		snprintf(out_prefixed, 80, "ed25519:%s", pub_hex);
	}
	csmemset(seed, 0, sizeof(seed));
}

/* ---------- helpers */

static unsigned long fnv1a_hash_step(unsigned long hash, const void *data, size_t len)
{
	const unsigned char *bytes = (const unsigned char *)data;
	size_t i;

	for (i = 0; i < len; i++)
	{
		hash ^= (unsigned long)bytes[i];
		hash *= 16777619UL;
	}
	return hash;
}

static void resolve_shared_identity_path(char *out_path, size_t out_sz)
{
	char const *env_id = getenv("HALO_FABER_IDENTITY_FILE");
	if (env_id && env_id[0])
	{
		snprintf(out_path, out_sz, "%s", env_id);
		return;
	}
	{
		struct posix_file_information info;
		if (posix_stat("../FaberLive_data", &info) == 0 ||
			posix_stat("../../FaberOnline.exe", &info) == 0 ||
			posix_stat("../../FaberSuite.exe", &info) == 0)
		{
			posix_make_directory("../FaberLive_data");
			snprintf(out_path, out_sz, "../FaberLive_data/device_identity.txt");
			return;
		}
		if (posix_stat("../../FaberLive_data", &info) == 0)
		{
			posix_make_directory("../../FaberLive_data");
			snprintf(out_path, out_sz, "../../FaberLive_data/device_identity.txt");
			return;
		}
		posix_make_directory("Faber_data");
	}
	snprintf(out_path, out_sz, "Faber_data/device_identity.txt");
}

static boolean derive_device_linked_identity(char *out_player_id, size_t id_size, char *out_stats_key, size_t key_size)
{
	char hw_hex[64];
	unsigned long h1 = 2166136261UL ^ 0xA5A5A5A5UL;
	unsigned long h2 = 2166136261UL ^ 0x9E3779B9UL;
	unsigned long h3 = 2166136261UL ^ 0x85EBCA6BUL;
	unsigned long h4 = 2166136261UL ^ 0xC2B2AE35UL;
	size_t len;
	FILE *fp;

	if (g_cached_dev_identity_checked)
	{
		if (g_cached_dev_identity_valid)
		{
			snprintf(out_player_id, id_size, "%s", g_cached_dev_id);
			snprintf(out_stats_key, key_size, "%s", g_cached_dev_key);
			return TRUE;
		}
		return FALSE;
	}
	g_cached_dev_identity_checked = TRUE;

	{
		char const *env_id = getenv("HALO_FABER_IDENTITY_FILE");
		if (env_id && env_id[0])
		{
			FILE *env_fp = platform_fopen_host(env_id, "r");
			if (env_fp)
			{
				char saved_id[24] = "";
				char saved_key[40] = "";
				if (fscanf(env_fp, "%16[^:\r\n]:%32[^\r\n]", saved_id, saved_key) == 2 &&
					strlen(saved_id) >= 8 && strlen(saved_key) >= 16)
				{
					fclose(env_fp);
					snprintf(out_player_id, id_size, "%s", saved_id);
					snprintf(out_stats_key, key_size, "%s", saved_key);
					snprintf(g_cached_dev_id, sizeof(g_cached_dev_id), "%s", saved_id);
					snprintf(g_cached_dev_key, sizeof(g_cached_dev_key), "%s", saved_key);
					g_cached_dev_identity_valid = TRUE;
					return TRUE;
				}
				fclose(env_fp);
			}
		}
	}

	hw_hex[0] = '\0';
	p2p_hardware_id(hw_hex, sizeof(hw_hex));
	len = strlen(hw_hex);
	if (len >= 16)
	{
		h1 = fnv1a_hash_step(h1, hw_hex, len);
		h2 = fnv1a_hash_step(h2, hw_hex, len / 2);
		h3 = fnv1a_hash_step(h3, hw_hex + (len / 2), len - (len / 2));
		h4 = fnv1a_hash_step(h4, &h1, sizeof(h1));
		h4 = fnv1a_hash_step(h4, &h2, sizeof(h2));

		snprintf(out_stats_key, key_size, "%08lX%08lX%08lX%08lX", h1, h2, h3, h4);
		snprintf(out_player_id, id_size, "%08lX%08lX", h1 ^ h3, h2 ^ h4);
		snprintf(g_cached_dev_id, sizeof(g_cached_dev_id), "%s", out_player_id);
		snprintf(g_cached_dev_key, sizeof(g_cached_dev_key), "%s", out_stats_key);
		g_cached_dev_identity_valid = TRUE;

		{
			char id_path[512];
			resolve_shared_identity_path(id_path, sizeof(id_path));
			fp = platform_fopen_host(id_path, "w");
		}
		if (fp)
		{
			fprintf(fp, "%s:%s\n", out_player_id, out_stats_key);
			fclose(fp);
		}
		return TRUE;
	}

	{
		char id_path[512];
		resolve_shared_identity_path(id_path, sizeof(id_path));
		fp = platform_fopen_host(id_path, "r");
	}
	if (fp)
	{
		char saved_id[24] = "";
		char saved_key[40] = "";
		if (fscanf(fp, "%16[^:\r\n]:%32[^\r\n]", saved_id, saved_key) == 2 &&
			strlen(saved_id) >= 8 && strlen(saved_key) >= 16)
		{
			fclose(fp);
			snprintf(out_player_id, id_size, "%s", saved_id);
			snprintf(out_stats_key, key_size, "%s", saved_key);
			snprintf(g_cached_dev_id, sizeof(g_cached_dev_id), "%s", saved_id);
			snprintf(g_cached_dev_key, sizeof(g_cached_dev_key), "%s", saved_key);
			g_cached_dev_identity_valid = TRUE;
			return TRUE;
		}
		fclose(fp);
	}
	return FALSE;
}

static void generate_profile_identity(long profile_index)
{
	char dir_path[260];
	unsigned long h1 = 2166136261UL;
	unsigned long h2 = 2166136261UL ^ 0x9E3779B9UL;
	unsigned long h3 = 2166136261UL ^ 0x85EBCA6BUL;
	unsigned long h4 = 2166136261UL ^ 0xC2B2AE35UL;
	FILE *fp;

	if (derive_device_linked_identity(g_player_id, sizeof(g_player_id), g_stats_key, sizeof(g_stats_key)))
		return;

	dir_path[0] = '\0';
	if (profile_index != NONE)
		player_profile_get_enclosing_directory_path(profile_index, dir_path);

	h1 = fnv1a_hash_step(h1, dir_path, strlen(dir_path));
	h1 = fnv1a_hash_step(h1, &profile_index, sizeof(profile_index));
	h2 = fnv1a_hash_step(h2, dir_path, strlen(dir_path));
	h3 = fnv1a_hash_step(h3, &h1, sizeof(h1));
	h3 = fnv1a_hash_step(h3, &h2, sizeof(h2));
	h4 = fnv1a_hash_step(h4, &h3, sizeof(h3));
	h4 = fnv1a_hash_step(h4, dir_path, strlen(dir_path));

	snprintf(g_stats_key, sizeof(g_stats_key), "%08lX%08lX%08lX%08lX", h1, h2, h3, h4);
	snprintf(g_player_id, sizeof(g_player_id), "%08lX%08lX", h1 ^ h3, h2 ^ h4);

	{
		char id_path[512];
		resolve_shared_identity_path(id_path, sizeof(id_path));
		fp = platform_fopen_host(id_path, "w");
	}
	if (fp)
	{
		fprintf(fp, "%s:%s\n", g_player_id, g_stats_key);
		fclose(fp);
	}
}

static void normalize_map_key(char const *map_name, char *out_key, size_t key_size)
{
	char const *base = map_name ? map_name : "unknown";
	size_t i = 0;

	if (!out_key || key_size == 0)
		return;

	for (i = 0; map_name && map_name[i] != '\0'; i++)
	{
		if (map_name[i] == '\\' || map_name[i] == '/')
			base = map_name + i + 1;
	}

	for (i = 0; base[i] != '\0' && base[i] != ';' && base[i] != ':' && i + 1 < key_size; i++)
	{
		char c = base[i];
		out_key[i] = (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
	}
	out_key[i] = '\0';
}

static long get_active_profile_index(long requested_profile_index)
{
	struct player_profile profile;
	short local_player;
	long prof;
	word count = 1;

	/* Fast path: avoid reading and SHA1-hashing blam.sav from disk on every stats query/kill
	   when the active profile is already loaded in memory */
	if (g_career_loaded && g_loaded_profile_index != NONE)
	{
		if (requested_profile_index == g_loaded_profile_index)
			return g_loaded_profile_index;
		if (requested_profile_index == NONE)
		{
			long ui_prof = player_ui_get_active_player_profile_index(0);
			if (ui_prof == g_loaded_profile_index || ui_prof == NONE)
				return g_loaded_profile_index;
		}
	}

	if (requested_profile_index != NONE)
	{
		return requested_profile_index;
	}

	for (local_player = 0; local_player < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS; local_player++)
	{
		prof = player_ui_get_active_player_profile_index(local_player);
		if (prof != NONE && player_profile_get(prof, &profile))
			return prof;
	}

	prof = player_ui_get_player1_last_used_profile_index();
	if (prof != NONE && player_profile_get(prof, &profile))
		return prof;

	prof = NONE;
	player_profiles_enumerate_available_to_local_player_index(NONE, &count, &prof, FALSE);
	if ((short)count > 0 && prof != NONE && player_profile_get(prof, &profile))
		return prof;

	return NONE;
}

static boolean get_profile_file_path(long profile_index, char const *filename, char *out_path, size_t path_size)
{
	char dir_path[260];

	if (!out_path || path_size == 0 || !filename)
		return FALSE;

	dir_path[0] = '\0';
	if (profile_index != NONE && player_profile_get_enclosing_directory_path(profile_index, dir_path) && dir_path[0])
	{
		snprintf(out_path, path_size, "%s%s", dir_path, filename);
		return TRUE;
	}

	snprintf(out_path, path_size, "u:\\saved_games\\%s", filename);
	return TRUE;
}

static boolean read_xbox_text_file(char const *path, char **out_buf)
{
	HANDLE file;
	DWORD size, read_bytes = 0;
	char *buf;

	if (!out_buf)
		return FALSE;
	*out_buf = NULL;
	file = CreateFileA(path, GENERIC_READ, 0, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
	if (file == INVALID_HANDLE_VALUE)
		return FALSE;
	size = GetFileSize(file, NULL);
	if (size == INVALID_FILE_SIZE || size == 0 || size > 512 * 1024)
	{
		CloseHandle(file);
		return FALSE;
	}
	buf = (char *)malloc((size_t)size + 1);
	if (!buf)
	{
		CloseHandle(file);
		return FALSE;
	}
	if (!ReadFile(file, buf, size, &read_bytes, NULL) || read_bytes == 0)
	{
		free(buf);
		CloseHandle(file);
		return FALSE;
	}
	buf[read_bytes] = '\0';
	CloseHandle(file);
	*out_buf = buf;
	return TRUE;
}

static boolean write_xbox_text_file(char const *path, char const *content, size_t length)
{
	HANDLE file;
	DWORD written = 0;
	boolean ok;

	if (!path || !content)
		return FALSE;
	file = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
	if (file == INVALID_HANDLE_VALUE)
		return FALSE;
	ok = WriteFile(file, content, (DWORD)length, &written, NULL) && written == (DWORD)length;
	CloseHandle(file);
	return ok;
}

/* ---------- Achievement Disabling & Competitive Integrity Checks ---------- */

static boolean g_terminal_command_used_in_session = FALSE;

static boolean session_is_tainted_for_competitive(void)
{
	struct game_variant_options const *ff_opts = firefight_active() ? game_variant_options_get() : NULL;
	boolean ff_inf_ammo = ff_opts && ff_opts->firefight_infinite_ammo != _firefight_ammo_normal;
	boolean ff_bottomless = ff_opts && ff_opts->firefight_infinite_ammo == _firefight_ammo_bottomless_clip;

	if (g_terminal_command_used_in_session || g_forge_session_enabled)
		return TRUE;
	if (cheat.deathless_player || cheat.medusa || cheat.omnipotent || cheat.jetpack)
		return TRUE;
	if (cheat.infinite_ammo && !ff_inf_ammo)
		return TRUE;
	if (cheat.bottomless_clip && !ff_bottomless)
		return TRUE;
	return FALSE;
}

static void print_hud_notice_to_all_local_players(char const *text)
{
	wchar_t msg[96];
	short c, lp;

	if (!text || !game_in_progress())
		return;
	for (c = 0; text[c] && c < (short)NUMBEROF(msg) - 1; c++)
		msg[c] = (wchar_t)(unsigned char)text[c];
	msg[c] = 0;
	for (lp = 0; lp < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS; lp++)
	{
		if (local_player_get_player_index(lp) != NONE)
			hud_print_message(lp, msg);
	}
}

static char const *const s_mastery_weapon_names[FIREFIGHT_MASTERY_WEAPON_COUNT] =
{
	"Magnum",
	"Assault Rifle",
	"Shotgun",
	"Sniper Rifle",
	"SPNKr Rocket",
	"Plasma Pistol",
	"Plasma Rifle",
	"Needler",
	"Flamethrower",
	"Fuel Rod Gun"
};

static long const s_mastery_kill_targets[4] = { 50L, 100L, 200L, 500L };

static boolean ff_str_contains_ci(char const *haystack, char const *needle)
{
	size_t nlen;
	size_t i;

	if (!haystack || !needle || !needle[0])
		return FALSE;
	nlen = strlen(needle);
	for (i = 0; haystack[i]; i++)
	{
		size_t j = 0;
		while (j < nlen && haystack[i + j])
		{
			char a = haystack[i + j];
			char b = needle[j];
			if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
			if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
			if (a != b)
				break;
			j++;
		}
		if (j == nlen)
			return TRUE;
	}
	return FALSE;
}

static void check_announce_level_cosmetic_unlocks(long before_lvl, long after_lvl)
{
	static long const s_unlock_lvls[] = { 5, 10, 15, 20, 25, 30, 35, 40, 45, 50, 60, 65, 75, 80, 85, 100, 150, 301 };
	size_t i;

	if (!game_in_progress() || after_lvl <= before_lvl)
		return;
	for (i = 0; i < NUMBEROF(s_unlock_lvls); i++)
	{
		if (before_lvl < s_unlock_lvls[i] && after_lvl >= s_unlock_lvls[i])
		{
			char msg[96];
			snprintf(msg, sizeof(msg), "COSMETIC UNLOCKED AT LEVEL %ld! CHECK EDIT PROFILE.", s_unlock_lvls[i]);
			print_hud_notice_to_all_local_players(msg);
			break;
		}
	}
}

void firefight_stats_notify_terminal_command_used(void)
{
	if (!g_terminal_command_used_in_session)
	{
		g_terminal_command_used_in_session = TRUE;
		print_hud_notice_to_all_local_players("Terminal command used - achievements disabled for this session.");
	}
}

void firefight_stats_reset_session_terminal_flag(void)
{
	g_terminal_command_used_in_session = FALSE;
}

boolean firefight_stats_achievements_disabled(void)
{
	struct skull_set active_cfg = skulls_set_from_text(config_string("game.skulls_active"));

	if (g_terminal_command_used_in_session)
		return TRUE;
	if (cheat.deathless_player || cheat.infinite_ammo || cheat.bottomless_clip ||
		cheat.medusa || cheat.omnipotent || cheat.jetpack)
	{
		return TRUE;
	}
	if (skull_active(_skull_bandanna) || skull_active(_skull_scarab) || skull_active(_skull_envy))
		return TRUE;
	if (config_boolean("game.skulls") &&
		(skull_set_has(&active_cfg, _skull_bandanna) ||
		 skull_set_has(&active_cfg, _skull_scarab) ||
		 skull_set_has(&active_cfg, _skull_envy)))
	{
		return TRUE;
	}
	return FALSE;
}

/* ---------- MCC Ranking System (11 Tours / Tiers x 30 Ranks = 330 Ranks) ---------- */

static char const *const s_mcc_tour_names[11] =
{
	"Tour 1 (Tier 11)",
	"Tour 2 (Tier 10)",
	"Tour 3 (Tier 9)",
	"Tour 4 (Tier 8)",
	"Tour 5 (Tier 7)",
	"Tour 6 (Tier 6)",
	"Tour 7 (Tier 5)",
	"Tour 8 (Tier 4)",
	"Tour 9 (Tier 3)",
	"Tour 10 (Tier 2)",
	"Tour 11 (Tier 1)"
};

static char const *const s_mcc_rank_names[30] =
{
	"Rookie",
	"Recruit",
	"Private",
	"Private Second Class",
	"Private First Class",
	"Lance Corporal",
	"Corporal",
	"Sergeant",
	"Sergeant Second Class",
	"Sergeant First Class",
	"Staff Sergeant",
	"Gunnery Sergeant",
	"First Sergeant",
	"Sergeant Major",
	"Command Sergeant Major",
	"Warrant Officer",
	"Warrant Officer Third Class",
	"Warrant Officer Second Class",
	"Warrant Officer First Class",
	"Chief Warrant Officer",
	"Second Lieutenant",
	"First Lieutenant",
	"Captain",
	"Major",
	"Lieutenant Colonel",
	"Colonel",
	"Brigadier General",
	"Major General",
	"Lieutenant General",
	"General"
};

/*
 * Exact XP required per rank across all 11 Tours (30 ranks each):
 *   Tour 1  (1-30):    3,000 - 160,000       | Total:   1,945,000
 *   Tour 2  (31-60):   20,000 - 220,000      | Total:   2,951,000
 *   Tour 3  (61-90):   40,000 - 400,000      | Total:   4,775,000
 *   Tour 4  (91-120):  66,000 - 700,000      | Total:   7,903,000
 *   Tour 5  (121-150): 110,000 - 1,300,000   | Total:  13,650,000
 *   Tour 6  (151-180): 180,000 - 2,100,000   | Total:  22,000,000
 *   Tour 7  (181-210): 290,000 - 3,400,000   | Total:  35,000,000
 *   Tour 8  (211-240): 460,000 - 5,500,000   | Total:  56,000,000
 *   Tour 9  (241-270): 740,000 - 8,800,000   | Total:  90,000,000
 *   Tour 10 (271-300): 1,180,000 - 14,000,000| Total: 145,000,000
 *   Tour 11 (301-330): 3,000,000 - 100,000,000| Total: 678,000,000
 */
static const long s_mcc_tour_rank_xp[11][30] =
{
	/* Tour 1 (Ranks 1-30): 3,000 - 160,000 | Total: 1,945,000 */
	{ 3000L, 4000L, 6000L, 8000L, 11000L, 14000L, 17000L, 21000L, 26000L, 30000L, 35000L, 40000L, 46000L, 52000L, 58000L, 64000L, 71000L, 78000L, 85000L, 92000L, 100000L, 106000L, 111000L, 117000L, 123000L, 129000L, 136000L, 144000L, 152000L, 160000L },
	/* Tour 2 (Ranks 31-60): 20,000 - 220,000 | Total: 2,951,000 */
	{ 20000L, 21000L, 23000L, 26000L, 29000L, 33000L, 37000L, 42000L, 47000L, 53000L, 59000L, 66000L, 73000L, 80000L, 88000L, 96000L, 104000L, 113000L, 122000L, 132000L, 141000L, 151000L, 160000L, 168000L, 176000L, 184000L, 193000L, 202000L, 211000L, 220000L },
	/* Tour 3 (Ranks 61-90): 40,000 - 400,000 | Total: 4,775,000 */
	{ 40000L, 41000L, 43000L, 46000L, 50000L, 55000L, 62000L, 69000L, 77000L, 86000L, 96000L, 107000L, 118000L, 131000L, 144000L, 158000L, 173000L, 189000L, 206000L, 223000L, 241000L, 260000L, 280000L, 300000L, 321000L, 339000L, 354000L, 369000L, 384000L, 400000L },
	/* Tour 4 (Ranks 91-120): 66,000 - 700,000 | Total: 7,903,000 */
	{ 66000L, 67000L, 70000L, 74000L, 80000L, 88000L, 98000L, 109000L, 122000L, 137000L, 153000L, 171000L, 191000L, 212000L, 235000L, 260000L, 287000L, 315000L, 345000L, 377000L, 410000L, 445000L, 482000L, 521000L, 561000L, 594000L, 620000L, 646000L, 673000L, 700000L },
	/* Tour 5 (Ranks 121-150): 110,000 - 1,300,000 | Total: 13,650,000 */
	{ 110000L, 111000L, 115000L, 122000L, 132000L, 146000L, 162000L, 181000L, 204000L, 230000L, 260000L, 293000L, 330000L, 370000L, 415000L, 463000L, 515000L, 571000L, 631000L, 695000L, 763000L, 836000L, 912000L, 993000L, 1044000L, 1094000L, 1144000L, 1195000L, 1247000L, 1300000L },
	/* Tour 6 (Ranks 151-180): 180,000 - 2,100,000 | Total: 22,000,000 */
	{ 180000L, 182000L, 188000L, 199000L, 216000L, 238000L, 264000L, 296000L, 333000L, 376000L, 424000L, 477000L, 537000L, 602000L, 674000L, 751000L, 835000L, 924000L, 1020000L, 1123000L, 1232000L, 1347000L, 1469000L, 1598000L, 1681000L, 1762000L, 1844000L, 1928000L, 2013000L, 2100000L },
	/* Tour 7 (Ranks 181-210): 290,000 - 3,400,000 | Total: 35,000,000 */
	{ 290000L, 293000L, 302000L, 319000L, 344000L, 377000L, 419000L, 468000L, 526000L, 593000L, 669000L, 753000L, 847000L, 951000L, 1064000L, 1187000L, 1320000L, 1463000L, 1617000L, 1781000L, 1956000L, 2142000L, 2339000L, 2547000L, 2708000L, 2844000L, 2980000L, 3119000L, 3259000L, 3400000L },
	/* Tour 8 (Ranks 211-240): 460,000 - 5,500,000 | Total: 56,000,000 */
	{ 460000L, 464000L, 479000L, 505000L, 545000L, 598000L, 664000L, 742000L, 834000L, 941000L, 1061000L, 1196000L, 1347000L, 1512000L, 1694000L, 1891000L, 2105000L, 2335000L, 2583000L, 2848000L, 3130000L, 3430000L, 3749000L, 4086000L, 4369000L, 4590000L, 4814000L, 5040000L, 5269000L, 5500000L },
	/* Tour 9 (Ranks 241-270): 740,000 - 8,800,000 | Total: 90,000,000 */
	{ 740000L, 747000L, 770000L, 813000L, 877000L, 962000L, 1068000L, 1194000L, 1343000L, 1514000L, 1708000L, 1925000L, 2167000L, 2433000L, 2725000L, 3042000L, 3386000L, 3756000L, 4154000L, 4579000L, 5033000L, 5515000L, 6027000L, 6568000L, 7004000L, 7356000L, 7712000L, 8071000L, 8434000L, 8800000L },
	/* Tour 10 (Ranks 271-300): 1,180,000 - 14,000,000 | Total: 145,000,000 */
	{ 1180000L, 1191000L, 1229000L, 1299000L, 1403000L, 1541000L, 1712000L, 1918000L, 2158000L, 2434000L, 2747000L, 3097000L, 3485000L, 3912000L, 4380000L, 4888000L, 5437000L, 6029000L, 6663000L, 7341000L, 8063000L, 8830000L, 9642000L, 10501000L, 11145000L, 11706000L, 12272000L, 12843000L, 13419000L, 14000000L },
	/* Tour 11 (Ranks 301-330): 3,000,000 - 100,000,000 | Total: 678,000,000 */
	{ 3000000L, 3022000L, 3119000L, 3317000L, 3632000L, 4078000L, 4669000L, 5416000L, 6333000L, 7430000L, 8719000L, 10212000L, 11919000L, 13851000L, 16018000L, 18430000L, 21099000L, 24034000L, 27245000L, 30742000L, 34535000L, 38634000L, 43049000L, 47789000L, 52864000L, 58285000L, 64060000L, 70200000L, 85399000L, 100000000L }
};

static long mcc_xp_required_for_step(short tour_idx, short rank_idx)
{
	short t = PIN(tour_idx, 0, 10);
	short r = PIN(rank_idx, 0, 29);
	return s_mcc_tour_rank_xp[t][r];
}

static void compute_mcc_rank_from_xp(long total_xp, struct firefight_mcc_rank_info *out_rank)
{
	long rem = MAX(0L, total_xp);
	short tour = 0;
	short r = 0;
	long step_xp = 3000L;

	for (tour = 0; tour < 11; tour++)
	{
		for (r = 0; r < 30; r++)
		{
			step_xp = mcc_xp_required_for_step(tour, r);
			if (tour == 10 && r == 29)
			{
				out_rank->tour_number = 11;
				out_rank->tour_name = s_mcc_tour_names[10];
				out_rank->rank_in_tour = 30;
				out_rank->rank_name = s_mcc_rank_names[29];
				out_rank->total_xp = MAX(0L, total_xp);
				out_rank->xp_in_rank = MIN(rem, step_xp);
				out_rank->xp_for_next_rank = step_xp;
				return;
			}
			if (rem < step_xp)
			{
				out_rank->tour_number = (short)(tour + 1);
				out_rank->tour_name = s_mcc_tour_names[tour];
				out_rank->rank_in_tour = (short)(r + 1);
				out_rank->rank_name = s_mcc_rank_names[r];
				out_rank->total_xp = MAX(0L, total_xp);
				out_rank->xp_in_rank = rem;
				out_rank->xp_for_next_rank = step_xp;
				return;
			}
			rem -= step_xp;
		}
	}
}

/* ---------- Halo 3 Ranked Mode Progression (42 Ranks, 0..100 Points: +2 Win, -2 Loss, 0 Draw) ---------- */

static char const *const s_h3_ranked_names[42] =
{
	"Recruit",
	"Apprentice", "Apprentice (Grade 2)",
	"Private", "Private (Grade 2)",
	"Corporal", "Corporal (Grade 2)",
	"Sergeant", "Sergeant (Grade 2)", "Sergeant (Grade 3)",
	"Gunnery Sergeant", "Gunnery Sergeant (Grade 2)", "Gunnery Sergeant (Grade 3)", "Master Sergeant",
	"Lieutenant", "Lieutenant (Grade 2)", "Lieutenant (Grade 3)", "First Lieutenant",
	"Captain", "Captain (Grade 2)", "Captain (Grade 3)", "Staff Captain",
	"Major", "Major (Grade 2)", "Major (Grade 3)", "Field Major",
	"Commander", "Commander (Grade 2)", "Commander (Grade 3)", "Strike Commander",
	"Colonel", "Colonel (Grade 2)", "Colonel (Grade 3)", "Force Colonel",
	"Brigadier", "Brigadier (Grade 2)", "Brigadier (Grade 3)", "Brigadier General",
	"General", "General (Grade 2)", "General (Grade 3)", "General (Grade 4)"
};

static short const s_h3_ranked_min_points[42] =
{
	 0,
	 2,  4,
	 6,  8,
	10, 12,
	14, 16, 18,
	20, 22, 24, 26,
	28, 30, 32, 34,
	36, 38, 40, 42,
	44, 46, 48, 50,
	52, 54, 56, 60,
	62, 64, 68, 72,
	76, 80, 84, 88,
	90, 94, 98, 100
};

static void compute_h3_ranked_from_points(
	long points,
	long wins,
	long losses,
	long draws,
	struct firefight_h3_ranked_info *out_ranked)
{
	long pts = PIN(points, 0L, 100L);
	short idx = 0;
	short i;

	for (i = 41; i >= 0; i--)
	{
		if (pts >= (long)s_h3_ranked_min_points[i])
		{
			idx = i;
			break;
		}
	}

	out_ranked->rank_index = idx;
	out_ranked->rank_name = s_h3_ranked_names[idx];
	out_ranked->points = pts;
	out_ranked->next_rank_points = (idx < 41) ? (long)s_h3_ranked_min_points[idx + 1] : 100L;
	out_ranked->wins = MAX(0L, wins);
	out_ranked->losses = MAX(0L, losses);
	out_ranked->draws = MAX(0L, draws);
}

/* ---------- MCC Daily & Weekly Challenges (Campaign, Firefight, Multiplayer) ---------- */

enum challenge_metric_type
{
	_chal_metric_kills = 0,
	_chal_metric_headshots,
	_chal_metric_melee,
	_chal_metric_grenades,
	_chal_metric_heavy_kills,
	_chal_metric_completions,
	_chal_metric_heroic_clear,
	_chal_metric_legendary_clear,
	_chal_metric_score,
	_chal_metric_waves,
	_chal_metric_medals,
	_chal_metric_close_combat, /* melee + grenades */
	_chal_metric_mp_wins,
	_chal_metric_assists,
	_chal_metric_custom_or_social
};

struct challenge_template_def
{
	char const *title;
	char const *description;
	short category;
	short period;
	short metric;
	long target;
	long xp_reward;
};

static struct challenge_template_def const s_challenge_pool[] =
{
	/* Campaign Daily (16 unique, 0..15) */
	{ "Pillar to Post", "Kill 50 enemies in Campaign missions", _ff_challenge_cat_campaign, _ff_challenge_period_daily, _chal_metric_kills, 50, 2500 },
	{ "Precision Instrument", "Kill 20 enemies with headshots in Campaign", _ff_challenge_cat_campaign, _ff_challenge_period_daily, _chal_metric_headshots, 20, 2500 },
	{ "Up Close & Personal", "Kill 15 enemies with melee attacks in Campaign", _ff_challenge_cat_campaign, _ff_challenge_period_daily, _chal_metric_melee, 15, 2500 },
	{ "Pineapple Express", "Kill 10 enemies with grenades in Campaign", _ff_challenge_cat_campaign, _ff_challenge_period_daily, _chal_metric_grenades, 10, 2500 },
	{ "Mission Accomplished", "Complete 1 Campaign mission", _ff_challenge_cat_campaign, _ff_challenge_period_daily, _chal_metric_completions, 1, 4000 },
	{ "Heroic Valor", "Complete a Campaign mission on Heroic or higher", _ff_challenge_cat_campaign, _ff_challenge_period_daily, _chal_metric_heroic_clear, 1, 5000 },
	{ "Combat Scorer", "Earn 15,000 points in Campaign scoring", _ff_challenge_cat_campaign, _ff_challenge_period_daily, _chal_metric_score, 15000, 3500 },
	{ "Big Game Hunter", "Kill 10 Elites or Hunters in Campaign", _ff_challenge_cat_campaign, _ff_challenge_period_daily, _chal_metric_heavy_kills, 10, 3000 },
	{ "Silent Sweep", "Get 25 close-quarters melee/grenade kills in Campaign", _ff_challenge_cat_campaign, _ff_challenge_period_daily, _chal_metric_close_combat, 25, 3000 },
	{ "Ring Recon", "Kill 90 Covenant or Flood foes in Campaign", _ff_challenge_cat_campaign, _ff_challenge_period_daily, _chal_metric_kills, 90, 3500 },
	{ "Surgical Strike", "Score 35 headshot kills in Campaign", _ff_challenge_cat_campaign, _ff_challenge_period_daily, _chal_metric_headshots, 35, 3500 },
	{ "Plasma Punch", "Score 25 melee kills in Campaign missions", _ff_challenge_cat_campaign, _ff_challenge_period_daily, _chal_metric_melee, 25, 3000 },
	{ "Bombardier", "Score 18 grenade kills in Campaign missions", _ff_challenge_cat_campaign, _ff_challenge_period_daily, _chal_metric_grenades, 18, 3000 },
	{ "Mythic Challenger", "Complete a Campaign mission on Legendary", _ff_challenge_cat_campaign, _ff_challenge_period_daily, _chal_metric_legendary_clear, 1, 6500 },
	{ "Score Surge", "Earn 30,000 points in Campaign scoring", _ff_challenge_cat_campaign, _ff_challenge_period_daily, _chal_metric_score, 30000, 4500 },
	{ "Zealot Slayer", "Eliminate 18 Elites, Hunters, or Heavy foes in Campaign", _ff_challenge_cat_campaign, _ff_challenge_period_daily, _chal_metric_heavy_kills, 18, 4000 },

	/* Campaign Weekly (16 unique, 16..31) */
	{ "Covenant Bane", "Kill 300 enemies across Campaign missions", _ff_challenge_cat_campaign, _ff_challenge_period_weekly, _chal_metric_kills, 300, 12000 },
	{ "Campaign Veteran", "Complete 3 Campaign missions", _ff_challenge_cat_campaign, _ff_challenge_period_weekly, _chal_metric_completions, 3, 15000 },
	{ "Legendary Conqueror", "Complete a Campaign mission on Legendary", _ff_challenge_cat_campaign, _ff_challenge_period_weekly, _chal_metric_legendary_clear, 1, 20000 },
	{ "Deadeye Sharpshooter", "Score 100 headshot kills in Campaign", _ff_challenge_cat_campaign, _ff_challenge_period_weekly, _chal_metric_headshots, 100, 12500 },
	{ "High Roller", "Earn 75,000 total Campaign score points", _ff_challenge_cat_campaign, _ff_challenge_period_weekly, _chal_metric_score, 75000, 15000 },
	{ "Close Quarters Master", "Get 50 melee or grenade kills in Campaign", _ff_challenge_cat_campaign, _ff_challenge_period_weekly, _chal_metric_close_combat, 50, 10000 },
	{ "Heroic Tour", "Complete 2 Heroic or higher Campaign missions", _ff_challenge_cat_campaign, _ff_challenge_period_weekly, _chal_metric_heroic_clear, 2, 16000 },
	{ "Demon's Fury", "Eliminate 600 enemies across Campaign missions", _ff_challenge_cat_campaign, _ff_challenge_period_weekly, _chal_metric_kills, 600, 18000 },
	{ "Skull Cracker", "Land 75 melee kills in Campaign", _ff_challenge_cat_campaign, _ff_challenge_period_weekly, _chal_metric_melee, 75, 13000 },
	{ "Demolition Expert", "Score 60 grenade kills in Campaign", _ff_challenge_cat_campaign, _ff_challenge_period_weekly, _chal_metric_grenades, 60, 13000 },
	{ "Titan Toppler", "Defeat 60 Elites or Hunters in Campaign", _ff_challenge_cat_campaign, _ff_challenge_period_weekly, _chal_metric_heavy_kills, 60, 15000 },
	{ "Cartographer's Run", "Complete 5 Campaign missions this week", _ff_challenge_cat_campaign, _ff_challenge_period_weekly, _chal_metric_completions, 5, 22000 },
	{ "Ring Score Legend", "Earn 150,000 points in Campaign scoring", _ff_challenge_cat_campaign, _ff_challenge_period_weekly, _chal_metric_score, 150000, 20000 },
	{ "Eagle Eye", "Score 175 headshot kills in Campaign", _ff_challenge_cat_campaign, _ff_challenge_period_weekly, _chal_metric_headshots, 175, 16500 },
	{ "Reclaimer Gauntlet", "Complete 2 Legendary Campaign missions", _ff_challenge_cat_campaign, _ff_challenge_period_weekly, _chal_metric_legendary_clear, 2, 25000 },
	{ "CQB Blitz", "Get 90 melee or grenade kills in Campaign", _ff_challenge_cat_campaign, _ff_challenge_period_weekly, _chal_metric_close_combat, 90, 14500 },

	/* Firefight Daily (16 unique, 32..47) */
	{ "Hold the Line", "Kill 75 enemies in Firefight", _ff_challenge_cat_firefight, _ff_challenge_period_daily, _chal_metric_kills, 75, 3000 },
	{ "Wave Breaker", "Clear 5 waves in Firefight", _ff_challenge_cat_firefight, _ff_challenge_period_daily, _chal_metric_waves, 5, 3500 },
	{ "Pop Goes the Grunt", "Score 25 headshot kills in Firefight", _ff_challenge_cat_firefight, _ff_challenge_period_daily, _chal_metric_headshots, 25, 3000 },
	{ "Heavy Ordnance", "Kill 10 Boss or Heavy enemies in Firefight", _ff_challenge_cat_firefight, _ff_challenge_period_daily, _chal_metric_heavy_kills, 10, 4000 },
	{ "Brawler", "Kill 15 enemies with melee in Firefight", _ff_challenge_cat_firefight, _ff_challenge_period_daily, _chal_metric_melee, 15, 2500 },
	{ "Set Survivor", "Complete 1 full Set in Firefight", _ff_challenge_cat_firefight, _ff_challenge_period_daily, _chal_metric_completions, 1, 6000 },
	{ "Score Attack", "Earn 20,000 points in Firefight", _ff_challenge_cat_firefight, _ff_challenge_period_daily, _chal_metric_score, 20000, 3500 },
	{ "Frag Out", "Kill 15 enemies with grenades in Firefight", _ff_challenge_cat_firefight, _ff_challenge_period_daily, _chal_metric_grenades, 15, 3000 },
	{ "Shock Trooper", "Get 30 melee/grenade kills in Firefight", _ff_challenge_cat_firefight, _ff_challenge_period_daily, _chal_metric_close_combat, 30, 3500 },
	{ "Drop Pod Veteran", "Clear 9 waves in Firefight", _ff_challenge_cat_firefight, _ff_challenge_period_daily, _chal_metric_waves, 9, 4500 },
	{ "HVT Sweeper", "Kill 16 Boss or Heavy enemies in Firefight", _ff_challenge_cat_firefight, _ff_challenge_period_daily, _chal_metric_heavy_kills, 16, 4800 },
	{ "Firefight Surge", "Kill 120 enemies in Firefight", _ff_challenge_cat_firefight, _ff_challenge_period_daily, _chal_metric_kills, 120, 4000 },
	{ "Marksman Rhythm", "Score 45 headshot kills in Firefight", _ff_challenge_cat_firefight, _ff_challenge_period_daily, _chal_metric_headshots, 45, 4200 },
	{ "Points Rain", "Earn 40,000 points in Firefight", _ff_challenge_cat_firefight, _ff_challenge_period_daily, _chal_metric_score, 40000, 4800 },
	{ "Sticky Defense", "Kill 22 enemies with grenades in Firefight", _ff_challenge_cat_firefight, _ff_challenge_period_daily, _chal_metric_grenades, 22, 3600 },
	{ "Iron Knuckles", "Kill 25 enemies with melee in Firefight", _ff_challenge_cat_firefight, _ff_challenge_period_daily, _chal_metric_melee, 25, 3600 },

	/* Firefight Weekly (16 unique, 48..63) */
	{ "ODST Endurance", "Complete 3 full Sets in Firefight", _ff_challenge_cat_firefight, _ff_challenge_period_weekly, _chal_metric_completions, 3, 18000 },
	{ "Exterminator", "Kill 500 enemies in Firefight", _ff_challenge_cat_firefight, _ff_challenge_period_weekly, _chal_metric_kills, 500, 15000 },
	{ "Wave Crusher", "Clear 30 waves in Firefight", _ff_challenge_cat_firefight, _ff_challenge_period_weekly, _chal_metric_waves, 30, 15000 },
	{ "Boss Slayer", "Kill 50 Boss or Heavy enemies in Firefight", _ff_challenge_cat_firefight, _ff_challenge_period_weekly, _chal_metric_heavy_kills, 50, 16000 },
	{ "Firefight Millionaire", "Score 150,000 points in Firefight", _ff_challenge_cat_firefight, _ff_challenge_period_weekly, _chal_metric_score, 150000, 18000 },
	{ "Skull Collector", "Score 125 headshot kills in Firefight", _ff_challenge_cat_firefight, _ff_challenge_period_weekly, _chal_metric_headshots, 125, 12500 },
	{ "Generator Guardian", "Complete 5 full Firefight Sets", _ff_challenge_cat_firefight, _ff_challenge_period_weekly, _chal_metric_completions, 5, 24000 },
	{ "Army of One", "Kill 900 enemies in Firefight", _ff_challenge_cat_firefight, _ff_challenge_period_weekly, _chal_metric_kills, 900, 21000 },
	{ "Endurance Runner", "Clear 50 waves in Firefight", _ff_challenge_cat_firefight, _ff_challenge_period_weekly, _chal_metric_waves, 50, 20000 },
	{ "Hand-to-Hand Helljumper", "Get 80 melee kills in Firefight", _ff_challenge_cat_firefight, _ff_challenge_period_weekly, _chal_metric_melee, 80, 14000 },
	{ "Ordnance Barrage", "Get 75 grenade kills in Firefight", _ff_challenge_cat_firefight, _ff_challenge_period_weekly, _chal_metric_grenades, 75, 14000 },
	{ "Warzone Blitz", "Get 120 melee or grenade kills in Firefight", _ff_challenge_cat_firefight, _ff_challenge_period_weekly, _chal_metric_close_combat, 120, 15000 },
	{ "High Command Target", "Kill 85 Boss or Heavy enemies in Firefight", _ff_challenge_cat_firefight, _ff_challenge_period_weekly, _chal_metric_heavy_kills, 85, 21000 },
	{ "Quarter Million", "Score 250,000 points in Firefight", _ff_challenge_cat_firefight, _ff_challenge_period_weekly, _chal_metric_score, 250000, 23000 },
	{ "Laser Focus", "Score 225 headshot kills in Firefight", _ff_challenge_cat_firefight, _ff_challenge_period_weekly, _chal_metric_headshots, 225, 17500 },
	{ "Centurion Defense", "Clear 20 waves in Firefight", _ff_challenge_cat_firefight, _ff_challenge_period_weekly, _chal_metric_waves, 20, 11500 },

	/* Multiplayer Daily (16 unique, 64..79) */
	{ "Spartan Skirmish", "Complete 1 Multiplayer match", _ff_challenge_cat_multiplayer, _ff_challenge_period_daily, _chal_metric_completions, 1, 3000 },
	{ "Slayer Specialist", "Get 15 kills in Multiplayer", _ff_challenge_cat_multiplayer, _ff_challenge_period_daily, _chal_metric_kills, 15, 3500 },
	{ "Headhunter", "Get 5 headshot kills in Multiplayer", _ff_challenge_cat_multiplayer, _ff_challenge_period_daily, _chal_metric_headshots, 5, 3000 },
	{ "Beatdown Artist", "Get 5 melee kills in Multiplayer", _ff_challenge_cat_multiplayer, _ff_challenge_period_daily, _chal_metric_melee, 5, 2500 },
	{ "Medal Collector", "Earn 10 medals across any mode", _ff_challenge_cat_multiplayer, _ff_challenge_period_daily, _chal_metric_medals, 10, 3000 },
	{ "Combat Assist", "Earn 1,500 points in Multiplayer", _ff_challenge_cat_multiplayer, _ff_challenge_period_daily, _chal_metric_score, 1500, 2500 },
	{ "Arena Victor", "Win 1 Multiplayer match", _ff_challenge_cat_multiplayer, _ff_challenge_period_daily, _chal_metric_mp_wins, 1, 4500 },
	{ "Team Wingman", "Record 5 assists in Multiplayer", _ff_challenge_cat_multiplayer, _ff_challenge_period_daily, _chal_metric_assists, 5, 3000 },
	{ "Blast Radius", "Get 4 grenade kills in Multiplayer", _ff_challenge_cat_multiplayer, _ff_challenge_period_daily, _chal_metric_grenades, 4, 3000 },
	{ "Close Range Clash", "Get 8 melee/grenade kills in Multiplayer", _ff_challenge_cat_multiplayer, _ff_challenge_period_daily, _chal_metric_close_combat, 8, 3500 },
	{ "Custom Party Night", "Play 1 Custom / Social MP match", _ff_challenge_cat_multiplayer, _ff_challenge_period_daily, _chal_metric_custom_or_social, 1, 3500 },
	{ "Hot Streak", "Get 30 kills in Multiplayer", _ff_challenge_cat_multiplayer, _ff_challenge_period_daily, _chal_metric_kills, 30, 5000 },
	{ "Pistol Whip", "Get 12 headshot kills in Multiplayer", _ff_challenge_cat_multiplayer, _ff_challenge_period_daily, _chal_metric_headshots, 12, 4500 },
	{ "Double Shift", "Complete 3 Multiplayer matches", _ff_challenge_cat_multiplayer, _ff_challenge_period_daily, _chal_metric_completions, 3, 5000 },
	{ "Silver Chest", "Earn 20 medals in Multiplayer/Arena", _ff_challenge_cat_multiplayer, _ff_challenge_period_daily, _chal_metric_medals, 20, 4500 },
	{ "Victory Lap", "Win 2 Multiplayer matches", _ff_challenge_cat_multiplayer, _ff_challenge_period_daily, _chal_metric_mp_wins, 2, 6000 },

	/* Multiplayer Weekly (16 unique, 80..95) */
	{ "Arena Gladiator", "Complete 5 Multiplayer matches", _ff_challenge_cat_multiplayer, _ff_challenge_period_weekly, _chal_metric_completions, 5, 14000 },
	{ "Centurion Slayer", "Get 75 kills in Multiplayer", _ff_challenge_cat_multiplayer, _ff_challenge_period_weekly, _chal_metric_kills, 75, 16000 },
	{ "Precision Spartan", "Get 25 headshot kills in Multiplayer", _ff_challenge_cat_multiplayer, _ff_challenge_period_weekly, _chal_metric_headshots, 25, 12500 },
	{ "Close Combatant", "Get 20 melee or grenade kills in Multiplayer", _ff_challenge_cat_multiplayer, _ff_challenge_period_weekly, _chal_metric_close_combat, 20, 12000 },
	{ "Decorated Veteran", "Earn 50 medals across any mode", _ff_challenge_cat_multiplayer, _ff_challenge_period_weekly, _chal_metric_medals, 50, 15000 },
	{ "Score Leader", "Earn 7,500 points in Multiplayer", _ff_challenge_cat_multiplayer, _ff_challenge_period_weekly, _chal_metric_score, 7500, 14000 },
	{ "Championship Run", "Win 5 Multiplayer matches", _ff_challenge_cat_multiplayer, _ff_challenge_period_weekly, _chal_metric_mp_wins, 5, 18000 },
	{ "Support Specialist", "Record 25 assists in Multiplayer", _ff_challenge_cat_multiplayer, _ff_challenge_period_weekly, _chal_metric_assists, 25, 13500 },
	{ "Action Sack Host", "Complete 4 Custom / Social MP matches", _ff_challenge_cat_multiplayer, _ff_challenge_period_weekly, _chal_metric_custom_or_social, 4, 14000 },
	{ "Marathon Spartan", "Complete 10 Multiplayer matches", _ff_challenge_cat_multiplayer, _ff_challenge_period_weekly, _chal_metric_completions, 10, 20000 },
	{ "Apex Predator", "Get 150 kills in Multiplayer", _ff_challenge_cat_multiplayer, _ff_challenge_period_weekly, _chal_metric_kills, 150, 22000 },
	{ "Assassin's Creed", "Get 25 melee kills in Multiplayer", _ff_challenge_cat_multiplayer, _ff_challenge_period_weekly, _chal_metric_melee, 25, 13000 },
	{ "Plasma Pitcher", "Get 20 grenade kills in Multiplayer", _ff_challenge_cat_multiplayer, _ff_challenge_period_weekly, _chal_metric_grenades, 20, 13000 },
	{ "Sharpshooter Elite", "Get 50 headshot kills in Multiplayer", _ff_challenge_cat_multiplayer, _ff_challenge_period_weekly, _chal_metric_headshots, 50, 18000 },
	{ "Showcase Legend", "Earn 100 medals across any mode", _ff_challenge_cat_multiplayer, _ff_challenge_period_weekly, _chal_metric_medals, 100, 21000 },
	{ "Dominion", "Win 8 Multiplayer matches", _ff_challenge_cat_multiplayer, _ff_challenge_period_weekly, _chal_metric_mp_wins, 8, 24000 }
};

#define CHALLENGE_POOL_COUNT ((short)NUMBEROF(s_challenge_pool))
#define CHALLENGES_PER_BUCKET 4

static long g_challenge_day_id = 0;
static long g_challenge_week_id = 0;
static long g_daily_progress[CHALLENGE_POOL_COUNT];
static unsigned long g_daily_completed[4] = { 0, 0, 0, 0 };
static long g_weekly_progress[CHALLENGE_POOL_COUNT];
static unsigned long g_weekly_completed[4] = { 0, 0, 0, 0 };

static long current_utc_day_id(void)
{
	time_t now = time(NULL);
	return (long)(now > 0 ? (now / 86400) : 20000);
}

static long current_utc_week_id(void)
{
	time_t now = time(NULL);
	return (long)(now > 0 ? ((now - 345600) / 604800) : 2850);
}

static void check_and_rotate_challenge_periods(void)
{
	long d = current_utc_day_id();
	long w = current_utc_week_id();

	if (g_challenge_day_id != d)
	{
		g_challenge_day_id = d;
		csmemset(g_daily_progress, 0, sizeof(g_daily_progress));
		csmemset(g_daily_completed, 0, sizeof(g_daily_completed));
	}
	if (g_challenge_week_id != w)
	{
		g_challenge_week_id = w;
		csmemset(g_weekly_progress, 0, sizeof(g_weekly_progress));
		csmemset(g_weekly_completed, 0, sizeof(g_weekly_completed));
	}
}

static short select_active_challenge_indices(short category, short period, short *out_indices, short max_out)
{
	short pool_indices[32];
	short pool_count = 0;
	short i, pick;
	long period_id, cycle;
	int slot;
	uint32_t seed;
	short start;

	check_and_rotate_challenge_periods();
	for (i = 0; i < CHALLENGE_POOL_COUNT && pool_count < 32; i++)
	{
		if (s_challenge_pool[i].category == category && s_challenge_pool[i].period == period)
			pool_indices[pool_count++] = i;
	}
	if (pool_count <= 0)
		return 0;

	/* Deterministic 4-period non-repeating deck rotation:
	 * Shuffles the 16-item bucket once per 4 days (or 4 weeks) and deals slices
	 * [0..3], [4..7], [8..11], [12..15] so consecutive periods never repeat. */
	period_id = (period == _ff_challenge_period_daily) ? g_challenge_day_id : g_challenge_week_id;
	cycle = (period_id >= 0) ? (period_id / 4L) : 0L;
	slot = (period_id >= 0) ? (int)(period_id % 4L) : 0;

	seed = ((uint32_t)cycle * 2654435761U) ^
		((uint32_t)(category + 1) * 0x9E3779B9U) ^
		((uint32_t)(period + 1) * 0x85EBCA6BU);
	for (i = pool_count - 1; i > 0; i--)
	{
		short j;
		short tmp;
		seed = (uint32_t)(seed * 1664525U + 1013904223U);
		j = (short)((seed >> 16) % (uint32_t)(i + 1));
		tmp = pool_indices[i];
		pool_indices[i] = pool_indices[j];
		pool_indices[j] = tmp;
	}

	pick = MIN(pool_count, MIN(max_out, (short)CHALLENGES_PER_BUCKET));
	start = (short)((slot * CHALLENGES_PER_BUCKET) % pool_count);
	for (i = 0; i < pick; i++)
		out_indices[i] = pool_indices[(start + i) % pool_count];
	return pick;
}

static boolean is_challenge_done_bit(short period, short pool_idx)
{
	unsigned long const *words;
	int w, b;
	if (pool_idx < 0 || pool_idx >= 128)
		return FALSE;
	words = (period == _ff_challenge_period_daily) ? g_daily_completed : g_weekly_completed;
	w = pool_idx / 32;
	b = pool_idx % 32;
	return (words[w] & (1UL << b)) != 0;
}

static void set_challenge_done_bit(short period, short pool_idx)
{
	unsigned long *words;
	int w, b;
	if (pool_idx < 0 || pool_idx >= 128)
		return;
	words = (period == _ff_challenge_period_daily) ? g_daily_completed : g_weekly_completed;
	w = pool_idx / 32;
	b = pool_idx % 32;
	words[w] |= (1UL << b);
}

static void advance_challenge_metric(short category, short metric, long delta)
{
	short period;

	if (delta <= 0)
		return;
	check_and_rotate_challenge_periods();

	for (period = 0; period < FIREFIGHT_CHALLENGE_PERIOD_COUNT; period++)
	{
		short active_idx[CHALLENGES_PER_BUCKET];
		short count = select_active_challenge_indices(category, period, active_idx, CHALLENGES_PER_BUCKET);
		short k;

		for (k = 0; k < count; k++)
		{
			short idx = active_idx[k];
			struct challenge_template_def const *def = &s_challenge_pool[idx];
			long *prog = (period == _ff_challenge_period_daily) ? &g_daily_progress[idx] : &g_weekly_progress[idx];

			if (def->metric != metric)
				continue;
			*prog += delta;
			if (*prog >= def->target && !is_challenge_done_bit(period, idx))
			{
				char msg[96];
				*prog = def->target;
				set_challenge_done_bit(period, idx);
				g_total_challenges_completed++;
				snprintf(msg, sizeof(msg), "CHALLENGE COMPLETE: %s (+%ld XP)", def->title, def->xp_reward);
				print_hud_notice_to_all_local_players(msg);
				firefight_stats_add_xp(def->xp_reward, def->title);
			}
		}
	}
}

static void save_profile_records(long profile_index);
static boolean sync_suite_cosmetics_file(void);
static void fill_sync_telemetry_session(long profile_index, char const *category, struct firefight_telemetry_session *out_session);
static void dispatch_telemetry_post_async(long profile_index, struct firefight_telemetry_session const *session);
static boolean s_initial_web_sync_done = FALSE;

static boolean is_ach_bit_set(short ach_id)
{
	if (ach_id < 0 || ach_id >= HALO_ACHIEVEMENT_COUNT)
		return FALSE;
	if (ach_id < 32)
		return (g_career_stats.achievements_lo & (1UL << ach_id)) != 0;
	return (g_career_stats.achievements_hi & (1UL << (ach_id - 32))) != 0;
}

static short compute_unlocked_achievement_score(short *out_unlocked_count)
{
	short score = 0;
	short count = 0;
	short i;

	for (i = 0; i < HALO_ACHIEVEMENT_COUNT; i++)
	{
		if (is_ach_bit_set(i))
		{
			score += s_achievement_defs[i].points;
			count++;
		}
	}
	if (out_unlocked_count)
		*out_unlocked_count = count;
	return score;
}

static boolean set_ach_bit_internal(short ach_id, boolean announce_hud)
{
	short lp;

	if (ach_id < 0 || ach_id >= HALO_ACHIEVEMENT_COUNT || is_ach_bit_set(ach_id))
		return FALSE;
	/* Block earning achievements during a session if terminal commands or infinite ammo/grenade/clip skulls were used */
	if (announce_hud && firefight_stats_achievements_disabled())
		return FALSE;
	if (ach_id < 32)
		g_career_stats.achievements_lo |= (1UL << ach_id);
	else
		g_career_stats.achievements_hi |= (1UL << (ach_id - 32));

	if (announce_hud && game_in_progress())
	{
		wchar_t msg[80];
		wchar_t const *t_str = s_achievement_defs[ach_id].title;
		char text[80];
		char narrow_title[48];
		short c;

		for (c = 0; t_str && t_str[c] && c < (short)sizeof(narrow_title) - 1; c++)
			narrow_title[c] = (char)t_str[c];
		narrow_title[c] = '\0';

		snprintf(
			text,
			sizeof(text),
			"ACHIEVEMENT UNLOCKED: %s (+%dG)",
			narrow_title,
			(int)s_achievement_defs[ach_id].points);
		for (c = 0; text[c] && c < (short)NUMBEROF(msg) - 1; c++)
			msg[c] = (wchar_t)(unsigned char)text[c];
		msg[c] = 0;
		for (lp = 0; lp < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS; lp++)
		{
			if (local_player_get_player_index(lp) != NONE)
				hud_print_message(lp, msg);
		}
		if (ach_id == _ach_ff_first_set || ach_id == _ach_camp_c10 ||
			ach_id == _ach_camp_complete || ach_id == _ach_camp_c20 ||
			ach_id == _ach_skull_elite_hunter || ach_id == _ach_lvl_legendary ||
			ach_id == _ach_camp_legendary)
		{
			print_hud_notice_to_all_local_players("NEW EMBLEM / NAMEPLATE UNLOCKED IN EDIT PROFILE!");
		}
	}
	return TRUE;
}

static short camp_map_index_from_key(char const *map_key)
{
	static char const *const s_camp_keys[10] =
	{
		"a10", "a30", "a50", "b30", "b40",
		"c10", "c20", "c40", "d20", "d40"
	};
	short i;

	if (!map_key || !map_key[0])
		return NONE;
	for (i = 0; i < 10; i++)
	{
		if (strcmp(map_key, s_camp_keys[i]) == 0)
			return i;
	}
	return NONE;
}

static long count_unlocked_skulls(void);

static boolean sync_retroactive_achievements(boolean announce_hud)
{
	static char const *const s_camp_levels[10] =
	{
		"levels\\a10\\a10", "levels\\a30\\a30", "levels\\a50\\a50",
		"levels\\b30\\b30", "levels\\b40\\b40", "levels\\c10\\c10",
		"levels\\c20\\c20", "levels\\c40\\c40", "levels\\d20\\d20",
		"levels\\d40\\d40"
	};
	static char const *const s_camp_short[10] =
	{
		"a10", "a30", "a50", "b30", "b40",
		"c10", "c20", "c40", "d20", "d40"
	};
	boolean changed = FALSE;
	short cleared_count = 0;
	short min_cleared_diff = 99;
	short i;

	if (g_career_stats.total_sets_completed >= 1)
	{
		if (set_ach_bit_internal(_ach_ff_first_set, announce_hud))
			changed = TRUE;
	}

	for (i = 0; i < 10; i++)
	{
		struct campaign_score_record crec;
		boolean has_c = campaign_score_level_record(s_camp_levels[i], NONE, &crec);
		boolean lvl_cleared = has_c;
		short lvl_diff = (has_c && crec.difficulty >= 0 && crec.difficulty <= 3) ? crec.difficulty : -1;
		short r;

		for (r = 0; r < g_map_record_count; r++)
		{
			if (!g_map_records[r].valid || strcmp(g_map_records[r].map_key, s_camp_short[i]) != 0)
				continue;
			if (g_map_records[r].record.best_set == 0 && g_map_records[r].record.best_score > 0)
			{
				lvl_cleared = TRUE;
				if (g_map_records[r].record.best_difficulty > lvl_diff &&
					g_map_records[r].record.best_difficulty <= 3)
				{
					lvl_diff = g_map_records[r].record.best_difficulty;
				}
			}
			if (g_map_records[r].record.best_set > 1 ||
				(g_map_records[r].record.best_set == 1 && g_map_records[r].record.best_round >= FIREFIGHT_ROUNDS_PER_SET))
			{
				if (set_ach_bit_internal((short)(_ach_ff_a10 + i), announce_hud))
					changed = TRUE;
				if (set_ach_bit_internal(_ach_ff_first_set, announce_hud))
					changed = TRUE;
			}
		}

		if (lvl_cleared)
		{
			if (set_ach_bit_internal((short)(_ach_camp_a10 + i), announce_hud))
				changed = TRUE;
			if (lvl_diff >= 1 && set_ach_bit_internal(_ach_lvl_normal, announce_hud))
				changed = TRUE;
			if (lvl_diff >= 2 && set_ach_bit_internal(_ach_lvl_heroic, announce_hud))
				changed = TRUE;
			if (lvl_diff >= 3 && set_ach_bit_internal(_ach_lvl_legendary, announce_hud))
				changed = TRUE;
			cleared_count++;
			if (lvl_diff < min_cleared_diff)
				min_cleared_diff = MAX((short)0, lvl_diff);
		}
	}

	if (cleared_count >= 10)
	{
		if (set_ach_bit_internal(_ach_camp_complete, announce_hud))
			changed = TRUE;
		if (min_cleared_diff >= 1 && set_ach_bit_internal(_ach_camp_normal, announce_hud))
			changed = TRUE;
		if (min_cleared_diff >= 2 && set_ach_bit_internal(_ach_camp_heroic, announce_hud))
			changed = TRUE;
		if (min_cleared_diff >= 3 && set_ach_bit_internal(_ach_camp_legendary, announce_hud))
			changed = TRUE;
	}

	if (count_unlocked_skulls() >= NUMBER_OF_SKULLS)
	{
		if (set_ach_bit_internal(_ach_skull_collector, announce_hud))
			changed = TRUE;
	}

	return changed;
}

static void maybe_reload_suite_cosmetics_live(long profile_index);

static volatile long s_lite_cosmetics_dirty = 0;

void firefight_stats_on_cosmetics_updated(void)
{
#if defined(__clang__) || defined(__GNUC__)
	__atomic_store_n(&s_lite_cosmetics_dirty, 1L, __ATOMIC_RELEASE);
#else
	s_lite_cosmetics_dirty = 1L;
#endif
}

static void sync_lite_profile_cosmetics(void)
{
	struct fl_profile_view fv;
	char vs_buf[160];

	if (fl_loader_is_hub_managed() || !fl_loader_is_ready())
		return;

	vs_buf[0] = '\0';
	if (fl_loader_get_extra_cosmetic("armor_line", vs_buf, sizeof(vs_buf)) && vs_buf[0])
	{
		char armor_line[192];
		if (strncmp(vs_buf, "ARMOR:", 6) == 0)
			snprintf(armor_line, sizeof(armor_line), "%s", vs_buf);
		else
			snprintf(armor_line, sizeof(armor_line), "ARMOR:%s", vs_buf);
		faber_armor_load_profile_line(armor_line);
	}

	if (!fl_loader_is_signed_in())
		return;
	if (!fl_loader_get_profile(&fv) || !fv.signed_in)
		return;

	g_profile_emblem.foreground = (short)PIN(fv.fg, 0, FIREFIGHT_EMBLEM_FOREGROUND_COUNT - 1);
	g_profile_emblem.background = (short)PIN(fv.bg, 0, FIREFIGHT_EMBLEM_BACKGROUND_COUNT - 1);
	g_profile_emblem.secondary_layer = (fv.secondary_layer != 0) ? TRUE : FALSE;
	g_profile_emblem.primary_color = (short)PIN(fv.primary_color, 0, FIREFIGHT_EMBLEM_COLOR_COUNT - 1);
	g_profile_emblem.secondary_color = (short)PIN(fv.secondary_color, 0, FIREFIGHT_EMBLEM_COLOR_COUNT - 1);
	g_profile_emblem.background_color = (short)PIN(fv.background_color, 0, FIREFIGHT_EMBLEM_COLOR_COUNT - 1);
	g_profile_emblem.nameplate = (short)PIN(fv.nameplate, 0, FIREFIGHT_NAMEPLATE_MAX_ID);
	if (fv.country_idx >= 0)
		g_country_code_idx = (short)PIN(fv.country_idx, 0, FIREFIGHT_NAMEPLATE_FLAG_COUNT - 1);
	vs_buf[0] = '\0';
	if (fl_loader_get_extra_cosmetic("visor_style", vs_buf, sizeof(vs_buf)) && vs_buf[0])
		faber_armor_set_visor_style_silent((short)atoi(vs_buf));
	else
		faber_armor_set_visor_style_silent(0);
	vs_buf[0] = '\0';
	if (fl_loader_get_extra_cosmetic("armor_fx", vs_buf, sizeof(vs_buf)) && vs_buf[0])
	{
		s_cos_armor_fx = (short)PIN(atoi(vs_buf), 0, FABER_ARMOR_FX_COUNT - 1);
		faber_armor_set_armor_fx_silent(s_cos_armor_fx);
	}
	else
	{
		s_cos_armor_fx = 0;
		faber_armor_set_armor_fx_silent(0);
	}
	vs_buf[0] = '\0';
	if (fl_loader_get_extra_cosmetic("visor_enabled", vs_buf, sizeof(vs_buf)) && vs_buf[0])
		s_cos_visor_enabled = (atoi(vs_buf) != 0) ? TRUE : FALSE;
	else
		s_cos_visor_enabled = TRUE;
	vs_buf[0] = '\0';
	if (fl_loader_get_extra_cosmetic("armor_fx_enabled", vs_buf, sizeof(vs_buf)) && vs_buf[0])
		s_cos_armor_fx_enabled = (atoi(vs_buf) != 0) ? TRUE : FALSE;
	else
		s_cos_armor_fx_enabled = TRUE;
	vs_buf[0] = '\0';
	if (fl_loader_get_extra_cosmetic("weapon_skin", vs_buf, sizeof(vs_buf)) && vs_buf[0])
		s_cos_weapon_skin = (short)PIN(atoi(vs_buf), 0, 15);
	else
		s_cos_weapon_skin = 0;
	vs_buf[0] = '\0';
	if (fl_loader_get_extra_cosmetic("armor_skin", vs_buf, sizeof(vs_buf)) && vs_buf[0])
		s_cos_armor_skin = (short)PIN(atoi(vs_buf), 0, 15);
	else
		s_cos_armor_skin = 0;
	vs_buf[0] = '\0';
	if (fl_loader_get_extra_cosmetic("weapon_skins_enabled", vs_buf, sizeof(vs_buf)) && vs_buf[0])
		s_cos_wskin_enabled = (atoi(vs_buf) != 0) ? TRUE : FALSE;
	else
		s_cos_wskin_enabled = TRUE;
	vs_buf[0] = '\0';
	if (fl_loader_get_extra_cosmetic("armor_skins_enabled", vs_buf, sizeof(vs_buf)) && vs_buf[0])
		s_cos_askin_enabled = (atoi(vs_buf) != 0) ? TRUE : FALSE;
	else
		s_cos_askin_enabled = TRUE;
	if (fv.clan_tag[0])
	{
		char clean[8];
		size_t n = 0;
		size_t i;
		for (i = 0; fv.clan_tag[i] && n < 6; i++)
		{
			unsigned char ch = (unsigned char)fv.clan_tag[i];
			if (ch >= 'a' && ch <= 'z')
				ch = (unsigned char)(ch - 'a' + 'A');
			if ((ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '_' || ch == '-')
				clean[n++] = (char)ch;
		}
		clean[n] = '\0';
		snprintf(g_clan_tag, sizeof(g_clan_tag), "%s", clean);
	}
}

static boolean s_initial_cosmetics_synced = FALSE;

static void load_profile_records(long profile_index)
{
	char path[300];
	char line[512];
	char dev_id[17];
	char dev_key[33];
	char *file_buf = NULL;
	boolean needs_identity_save = FALSE;

	profile_index = get_active_profile_index(profile_index);
	if (g_loaded_profile_index == profile_index && g_career_loaded)
	{
		long lite_dirty;
		check_and_rotate_challenge_periods();
#if defined(__clang__) || defined(__GNUC__)
		lite_dirty = __atomic_exchange_n(&s_lite_cosmetics_dirty, 0L, __ATOMIC_ACQ_REL);
#else
		lite_dirty = s_lite_cosmetics_dirty;
		s_lite_cosmetics_dirty = 0L;
#endif
		if (lite_dirty)
			sync_lite_profile_cosmetics();
		maybe_reload_suite_cosmetics_live(profile_index);
		return;
	}

	csmemset(&g_career_stats, 0, sizeof(g_career_stats));
	g_profile_emblem.foreground = 0;
	g_profile_emblem.background = 1;
	g_profile_emblem.secondary_layer = TRUE;
	g_profile_emblem.primary_color = 11;
	g_profile_emblem.secondary_color = 0;
	g_profile_emblem.background_color = 3;
	g_profile_emblem.nameplate = 0;
	boolean saw_ff_stats = FALSE;
	g_career_loaded = TRUE;
	g_map_record_count = 0;
	g_loaded_profile_index = profile_index;
	g_player_id[0] = '\0';
	g_stats_key[0] = '\0';
	g_challenge_day_id = current_utc_day_id();
	g_challenge_week_id = current_utc_week_id();
	csmemset(g_daily_progress, 0, sizeof(g_daily_progress));
	csmemset(g_weekly_progress, 0, sizeof(g_weekly_progress));
	csmemset(g_daily_completed, 0, sizeof(g_daily_completed));
	csmemset(g_weekly_completed, 0, sizeof(g_weekly_completed));
	reset_extended_profile_state();

	if (!get_profile_file_path(profile_index, FIREFIGHT_RECORDS_FILE, path, sizeof(path)))
	{
		g_career_loaded = FALSE;
		g_loaded_profile_index = NONE;
		firefight_stats_sync_cosmetics_now();
		return;
	}

	if (!read_xbox_text_file(path, &file_buf) || !file_buf)
	{
		/* Migrate any existing fallback records from u:\saved_games\firefight_records.txt or d:\firefight_records.txt */
		if (read_xbox_text_file("u:\\saved_games\\" FIREFIGHT_RECORDS_FILE, &file_buf) && file_buf)
			needs_identity_save = TRUE;
		else if (read_xbox_text_file(FIREFIGHT_RECORDS_FILE, &file_buf) && file_buf)
			needs_identity_save = TRUE;
	}

	if (file_buf)
	{
		char const *cursor = file_buf;
		boolean tampered_save = FALSE;
		boolean has_sig_line = FALSE;
		char sig_hex[80] = "";
		char file_id[24] = "";
		char file_key[40] = "";

		/* Pre-scan IDENTITY: and trailing SIG: before loading competitive stats */
		{
			char const *sig_pos = strstr(file_buf, "\nSIG:");
			char const *id_pos = strstr(file_buf, "IDENTITY:");
			size_t body_len = 0;
			if (id_pos && (id_pos == file_buf || id_pos[-1] == '\n'))
				sscanf(id_pos + 9, "%16[^:\r\n]:%32[^\r\n]", file_id, file_key);
			if (sig_pos)
			{
				has_sig_line = TRUE;
				body_len = (size_t)(sig_pos - file_buf) + 1; /* include trailing '\n' before SIG: */
				sscanf(sig_pos + 5, "%64s", sig_hex);
			}
			if (has_sig_line && strlen(sig_hex) == 64)
			{
				boolean sig_ok = FALSE;
				char dev_id_tmp[24] = "";
				char dev_key_tmp[40] = "";
				size_t msg_len = body_len + 14;
				char *msg_buf = (char *)malloc(msg_len + 1);
				if (msg_buf)
				{
					char expect_sig[65];
					memcpy(msg_buf, "faber_save_v1:", 14);
					memcpy(msg_buf + 14, file_buf, body_len);
					msg_buf[msg_len] = '\0';
					if (file_key[0])
					{
						faber_hmac_sha256_hex(file_key, strlen(file_key), msg_buf, msg_len, expect_sig);
						if (faber_consttime_eq_hex(expect_sig, sig_hex, 64))
							sig_ok = TRUE;
					}
					if (!sig_ok && derive_device_linked_identity(dev_id_tmp, sizeof(dev_id_tmp), dev_key_tmp, sizeof(dev_key_tmp)) && dev_key_tmp[0])
					{
						faber_hmac_sha256_hex(dev_key_tmp, strlen(dev_key_tmp), msg_buf, msg_len, expect_sig);
						if (faber_consttime_eq_hex(expect_sig, sig_hex, 64))
							sig_ok = TRUE;
					}
					free(msg_buf);
				}
				if (!sig_ok)
				{
					tampered_save = TRUE;
					needs_identity_save = TRUE;
					platform_log("firefight_stats: local records signature mismatch (tamper detected); resetting competitive counters");
				}
			}
			else if (!has_sig_line)
			{
				/* Pre-v2.18.0 unsigned save: migrate cleanly to HMAC-signed format on next save */
				needs_identity_save = TRUE;
			}
		}

		while (*cursor)
		{
			size_t line_len = 0;
			while (cursor[line_len] != '\0' && cursor[line_len] != '\n')
				line_len++;
			if (line_len >= sizeof(line))
				line_len = sizeof(line) - 1;
			memcpy(line, cursor, line_len);
			line[line_len] = '\0';
			cursor += line_len;
			if (*cursor == '\n')
				cursor++;

			if (strncmp(line, "IDENTITY:", 9) == 0)
			{
				sscanf(line + 9, "%16[^:\r\n]:%32[^\r\n]", g_player_id, g_stats_key);
			}
			else if (strncmp(line, "EMBLEM:", 7) == 0)
			{
				int fg = 0, bg = 1, sec = 1, c1 = 11, c2 = 0, c3 = 3, np = 0;
				if (sscanf(line + 7, "%d:%d:%d:%d:%d:%d:%d", &fg, &bg, &sec, &c1, &c2, &c3, &np) >= 6)
				{
					g_profile_emblem.foreground = (short)PIN(fg, 0, FIREFIGHT_EMBLEM_FOREGROUND_COUNT - 1);
					g_profile_emblem.background = (short)PIN(bg, 0, FIREFIGHT_EMBLEM_BACKGROUND_COUNT - 1);
					g_profile_emblem.secondary_layer = (sec != 0) ? TRUE : FALSE;
					g_profile_emblem.primary_color = (short)PIN(c1, 0, FIREFIGHT_EMBLEM_COLOR_COUNT - 1);
					g_profile_emblem.secondary_color = (short)PIN(c2, 0, FIREFIGHT_EMBLEM_COLOR_COUNT - 1);
					g_profile_emblem.background_color = (short)PIN(c3, 0, FIREFIGHT_EMBLEM_COLOR_COUNT - 1);
					g_profile_emblem.nameplate = (short)PIN(np, 0, FIREFIGHT_NAMEPLATE_MAX_ID);
				}
			}
			else if (strncmp(line, "COUNTRY:", 8) == 0)
			{
				int cidx = 0;
				if (sscanf(line + 8, "%d", &cidx) == 1)
					g_country_code_idx = (short)PIN(cidx, 0, FIREFIGHT_NAMEPLATE_FLAG_COUNT - 1);
			}
			else if (strncmp(line, "CLAN:", 5) == 0)
			{
				char raw_tag[16] = "";
				if (sscanf(line + 5, "%7[^\r\n]", raw_tag) == 1)
					firefight_stats_set_clan_tag(NONE, raw_tag);
			}
			else if (strncmp(line, "PINNED:", 7) == 0)
			{
				int p0 = 16, p1 = 17, p2 = 38, p3 = 39;
				if (sscanf(line + 7, "%d:%d:%d:%d", &p0, &p1, &p2, &p3) == 4)
				{
					g_pinned_achievements[0] = (p0 >= 0 && p0 < HALO_ACHIEVEMENT_COUNT) ? (short)p0 : NONE;
					g_pinned_achievements[1] = (p1 >= 0 && p1 < HALO_ACHIEVEMENT_COUNT) ? (short)p1 : NONE;
					g_pinned_achievements[2] = (p2 >= 0 && p2 < HALO_ACHIEVEMENT_COUNT) ? (short)p2 : NONE;
					g_pinned_achievements[3] = (p3 >= 0 && p3 < HALO_ACHIEVEMENT_COUNT) ? (short)p3 : NONE;
				}
			}
			else if (strncmp(line, "ARMOR:", 6) == 0)
			{
				faber_armor_load_profile_line(line);
			}
			else if (strncmp(line, "VISOR_STYLE:", 12) == 0)
			{
				faber_armor_set_visor_style_silent((short)atoi(line + 12));
			}
			else if (strncmp(line, "FX_ID:", 6) == 0)
			{
				s_cos_armor_fx = (short)PIN(atoi(line + 6), 0, FABER_ARMOR_FX_COUNT - 1);
				faber_armor_set_armor_fx_silent(s_cos_armor_fx);
			}
			else if (strncmp(line, "VISOR_ENABLED:", 14) == 0)
			{
				s_cos_visor_enabled = (atoi(line + 14) != 0) ? TRUE : FALSE;
			}
			else if (strncmp(line, "FX_ENABLED:", 11) == 0)
			{
				s_cos_armor_fx_enabled = (atoi(line + 11) != 0) ? TRUE : FALSE;
			}
			else if (strncmp(line, "WSKIN_ID:", 9) == 0)
			{
				s_cos_weapon_skin = (short)PIN(atoi(line + 9), 0, 15);
			}
			else if (strncmp(line, "ASKIN_ID:", 9) == 0)
			{
				s_cos_armor_skin = (short)PIN(atoi(line + 9), 0, 15);
			}
			else if (strncmp(line, "WSKIN_ENABLED:", 14) == 0)
			{
				s_cos_wskin_enabled = (atoi(line + 14) != 0) ? TRUE : FALSE;
			}
			else if (strncmp(line, "ASKIN_ENABLED:", 14) == 0)
			{
				s_cos_askin_enabled = (atoi(line + 14) != 0) ? TRUE : FALSE;
			}
			else if (tampered_save)
			{
				/* Reject all tampered progression/stat lines cleanly while preserving cosmetic prefs */
				continue;
			}
			else if (strncmp(line, "CAREER:", 7) == 0)
			{
				sscanf(
					line + 7,
					"%ld:%ld:%ld:%ld:%ld:%ld:%ld:%ld:%ld:%ld",
					&g_career_stats.total_matches,
					&g_career_stats.total_sets_completed,
					&g_career_stats.total_waves_cleared,
					&g_career_stats.total_kills,
					&g_career_stats.total_boss_kills,
					&g_career_stats.total_score,
					&g_career_stats.total_seconds,
					&g_career_stats.total_deaths,
					&g_career_stats.total_assists,
					&g_career_stats.best_kill_spree);
			}
			else if (strncmp(line, "MP_STATS:", 9) == 0)
			{
				sscanf(
					line + 9,
					"%ld:%ld:%ld:%ld:%ld:%ld:%ld:%ld:%ld:%ld",
					&g_career_stats.mp_matches,
					&g_career_stats.mp_kills,
					&g_career_stats.mp_deaths,
					&g_career_stats.mp_assists,
					&g_career_stats.mp_score,
					&g_career_stats.ranked_matches,
					&g_career_stats.ranked_kills,
					&g_career_stats.ranked_deaths,
					&g_career_stats.ranked_assists,
					&g_career_stats.ranked_csr);
			}
			else if (strncmp(line, "CAREER_XP:", 10) == 0)
			{
				sscanf(line + 10, "%ld", &g_career_stats.career_xp);
			}
			else if (strncmp(line, "H3_RANKED:", 10) == 0)
			{
				long r_pts = 0, r_w = 0, r_l = 0, r_d = 0;
				if (sscanf(line + 10, "%ld:%ld:%ld:%ld", &r_pts, &r_w, &r_l, &r_d) >= 1)
				{
					g_career_stats.ranked_points = PIN(r_pts, 0L, 100L);
					g_career_stats.ranked_wins = MAX(0L, r_w);
					g_career_stats.ranked_losses = MAX(0L, r_l);
					g_career_stats.ranked_draws = MAX(0L, r_d);
					g_career_stats.ranked_csr = g_career_stats.ranked_points;
				}
			}
			else if (strncmp(line, "WEAPON_KILLS:", 13) == 0)
			{
				char const *p = line + 13;
				short w;
				for (w = 0; w < FIREFIGHT_MASTERY_WEAPON_COUNT && *p; w++)
				{
					g_career_stats.weapon_kills[w] = MAX(0L, strtol(p, (char **)&p, 10));
					if (*p == ':')
						p++;
				}
			}
			else if (strncmp(line, "COMBAT_EXT:", 11) == 0)
			{
				long th = 0, ck = 0;
				if (sscanf(line + 11, "%ld:%ld", &th, &ck) >= 1)
				{
					g_career_stats.total_headshots = MAX(0L, th);
					g_career_stats.campaign_kills = MAX(0L, ck);
				}
			}
			else if (strncmp(line, "CHAL_TOTAL:", 11) == 0)
			{
				long ct = 0;
				if (sscanf(line + 11, "%ld", &ct) == 1)
					g_total_challenges_completed = MAX(0L, ct);
			}
			else if (strncmp(line, "DAILY_CHAL2:", 12) == 0)
			{
				long saved_day = 0;
				unsigned long w3 = 0, w2 = 0, w1 = 0, w0 = 0;
				int consumed = 0;
				if (sscanf(line + 12, "%ld:%lx:%lx:%lx:%lx:%n", &saved_day, &w3, &w2, &w1, &w0, &consumed) >= 5 &&
					saved_day == current_utc_day_id())
				{
					char const *p = line + 12 + consumed;
					short c_idx;
					g_challenge_day_id = saved_day;
					g_daily_completed[3] = w3; g_daily_completed[2] = w2;
					g_daily_completed[1] = w1; g_daily_completed[0] = w0;
					for (c_idx = 0; c_idx < CHALLENGE_POOL_COUNT && *p; c_idx++)
					{
						g_daily_progress[c_idx] = MAX(0L, strtol(p, (char **)&p, 10));
						if (*p == ':')
							p++;
					}
				}
			}
			else if (strncmp(line, "WEEKLY_CHAL2:", 13) == 0)
			{
				long saved_week = 0;
				unsigned long w3 = 0, w2 = 0, w1 = 0, w0 = 0;
				int consumed = 0;
				if (sscanf(line + 13, "%ld:%lx:%lx:%lx:%lx:%n", &saved_week, &w3, &w2, &w1, &w0, &consumed) >= 5 &&
					saved_week == current_utc_week_id())
				{
					char const *p = line + 13 + consumed;
					short c_idx;
					g_challenge_week_id = saved_week;
					g_weekly_completed[3] = w3; g_weekly_completed[2] = w2;
					g_weekly_completed[1] = w1; g_weekly_completed[0] = w0;
					for (c_idx = 0; c_idx < CHALLENGE_POOL_COUNT && *p; c_idx++)
					{
						g_weekly_progress[c_idx] = MAX(0L, strtol(p, (char **)&p, 10));
						if (*p == ':')
							p++;
					}
				}
			}
			else if (strncmp(line, "DAILY_CHAL:", 11) == 0)
			{
				long saved_day = 0;
				unsigned long hi = 0, lo = 0;
				int consumed = 0;
				if (sscanf(line + 11, "%ld:%lx:%lx:%n", &saved_day, &hi, &lo, &consumed) >= 3 &&
					saved_day == current_utc_day_id())
				{
					char const *p = line + 11 + consumed;
					short c_idx;
					g_challenge_day_id = saved_day;
					g_daily_completed[1] = hi;
					g_daily_completed[0] = lo;
					for (c_idx = 0; c_idx < 40 && c_idx < CHALLENGE_POOL_COUNT && *p; c_idx++)
					{
						g_daily_progress[c_idx] = MAX(0L, strtol(p, (char **)&p, 10));
						if (*p == ':')
							p++;
					}
				}
			}
			else if (strncmp(line, "WEEKLY_CHAL:", 12) == 0)
			{
				long saved_week = 0;
				unsigned long hi = 0, lo = 0;
				int consumed = 0;
				if (sscanf(line + 12, "%ld:%lx:%lx:%n", &saved_week, &hi, &lo, &consumed) >= 3 &&
					saved_week == current_utc_week_id())
				{
					char const *p = line + 12 + consumed;
					short c_idx;
					g_challenge_week_id = saved_week;
					g_weekly_completed[1] = hi;
					g_weekly_completed[0] = lo;
					for (c_idx = 0; c_idx < 40 && c_idx < CHALLENGE_POOL_COUNT && *p; c_idx++)
					{
						g_weekly_progress[c_idx] = MAX(0L, strtol(p, (char **)&p, 10));
						if (*p == ':')
							p++;
					}
				}
			}
			else if (strncmp(line, "GT_STATS:", 9) == 0)
			{
				int gidx = -1;
				long gm = 0, gw = 0, gk = 0, gd = 0, ga = 0, gs = 0, gmod = 0;
				if (sscanf(line + 9, "%d:%ld:%ld:%ld:%ld:%ld:%ld:%ld", &gidx, &gm, &gw, &gk, &gd, &ga, &gs, &gmod) >= 7 &&
					gidx >= 0 && gidx < FIREFIGHT_MP_GAMETYPE_COUNT)
				{
					g_gametype_stats[gidx].matches = MAX(0L, gm);
					g_gametype_stats[gidx].wins = MAX(0L, gw);
					g_gametype_stats[gidx].kills = MAX(0L, gk);
					g_gametype_stats[gidx].deaths = MAX(0L, gd);
					g_gametype_stats[gidx].assists = MAX(0L, ga);
					g_gametype_stats[gidx].score = MAX(0L, gs);
					g_gametype_stats[gidx].modified_matches = MAX(0L, gmod);
				}
			}
			else if (strncmp(line, "CUSTOM_STATS:", 13) == 0)
			{
				long cm = 0, cw = 0, ck = 0, cd = 0, ca = 0, cs = 0;
				if (sscanf(line + 13, "%ld:%ld:%ld:%ld:%ld:%ld", &cm, &cw, &ck, &cd, &ca, &cs) >= 6)
				{
					g_custom_social_stats.matches = MAX(0L, cm);
					g_custom_social_stats.wins = MAX(0L, cw);
					g_custom_social_stats.kills = MAX(0L, ck);
					g_custom_social_stats.deaths = MAX(0L, cd);
					g_custom_social_stats.assists = MAX(0L, ca);
					g_custom_social_stats.score = MAX(0L, cs);
					g_custom_social_stats.modified_matches = MAX(0L, cm);
				}
			}
			else if (strncmp(line, "CUSTOM_STATS2:", 14) == 0)
			{
				long csec = 0;
				if (sscanf(line + 14, "%ld", &csec) == 1)
					g_custom_social_stats.play_seconds = MAX(0L, csec);
			}
			else if (strncmp(line, "GT_STATS2:", 10) == 0)
			{
				int gidx = -1;
				long gsec = 0, go1 = 0, go2 = 0, gsp = 0;
				if (sscanf(line + 10, "%d:%ld:%ld:%ld:%ld", &gidx, &gsec, &go1, &go2, &gsp) >= 4 &&
					gidx >= 0 && gidx < FIREFIGHT_MP_GAMETYPE_COUNT)
				{
					g_gametype_stats[gidx].play_seconds = MAX(0L, gsec);
					g_gametype_stats[gidx].obj_primary = MAX(0L, go1);
					g_gametype_stats[gidx].obj_secondary = MAX(0L, go2);
					g_gametype_stats[gidx].sprees = MAX(0L, gsp);
				}
			}
			else if (strncmp(line, "FF_STATS:", 9) == 0)
			{
				long fm = 0, fk = 0, fd = 0, fa = 0, fs = 0, mps = 0, rks = 0, rep = 0;
				if (sscanf(line + 9, "%ld:%ld:%ld:%ld:%ld:%ld:%ld:%ld", &fm, &fk, &fd, &fa, &fs, &mps, &rks, &rep) >= 5)
				{
					g_career_stats.ff_matches = MAX(0L, fm);
					g_career_stats.ff_kills = MAX(0L, fk);
					g_career_stats.ff_deaths = MAX(0L, fd);
					g_career_stats.ff_assists = MAX(0L, fa);
					g_career_stats.ff_seconds = MAX(0L, fs);
					g_career_stats.mp_seconds = MAX(0L, mps);
					g_career_stats.ranked_seconds = MAX(0L, rks);
					g_career_stats.reset_epoch = MAX(0L, rep);
					saw_ff_stats = TRUE;
				}
			}
			else if (strncmp(line, "ACHIEVEMENTS:", 13) == 0)
			{
				sscanf(
					line + 13,
					"%lx:%lx",
					&g_career_stats.achievements_hi,
					&g_career_stats.achievements_lo);
			}
			else if (strncmp(line, "MEDALS:", 7) == 0)
			{
				char const *p = line + 7;
				short m;
				for (m = 0; m < 38 && *p; m++)
				{
					g_career_stats.medal_counts[m] = strtol(p, (char **)&p, 10);
					if (*p == ':')
						p++;
				}
			}
			else if (strncmp(line, "MP_MEDALS:", 10) == 0)
			{
				char const *p = line + 10;
				short m;
				for (m = 0; m < 38 && *p; m++)
				{
					g_career_stats.mp_medal_counts[m] = strtol(p, (char **)&p, 10);
					if (*p == ':')
						p++;
				}
			}
			else if (strncmp(line, "MAP:", 4) == 0 && g_map_record_count < MAX_TRACKED_MAPS)
			{
				struct firefight_stored_map_entry *entry = &g_map_records[g_map_record_count];
				int set_v = 0, rnd_v = 0, wave_v = 0, diff_v = 0, skulls_v = 0;

				csmemset(entry, 0, sizeof(*entry));
				if (sscanf(
					line + 4,
					"%31[^:]:%ld:%d:%d:%d:%ld:%d:%d:%ld",
					entry->map_key,
					&entry->record.best_score,
					&set_v,
					&rnd_v,
					&wave_v,
					&entry->record.best_seconds,
					&diff_v,
					&skulls_v,
					&entry->record.best_medals) >= 6)
				{
					entry->valid = TRUE;
					entry->record.best_set = (short)set_v;
					entry->record.best_round = (short)rnd_v;
					entry->record.best_wave = (short)wave_v;
					entry->record.best_difficulty = (short)diff_v;
					entry->record.best_skulls = (short)skulls_v;
					g_map_record_count++;
				}
			}
			else if (strncmp(line, "CM:", 3) == 0)
			{
				int idx = -1, bd = -1, sk = 0, laso = 0, coop = 0;
				long bs = 0, bt = 0;
				if (sscanf(line + 3, "%d:%d:%ld:%ld:%d:%d:%d", &idx, &bd, &bs, &bt, &sk, &laso, &coop) >= 4 &&
					idx >= 0 && idx < FIREFIGHT_CAMPAIGN_MISSION_COUNT)
				{
					g_camp_missions[idx].best_difficulty = (short)PIN(bd, -1, 3);
					g_camp_missions[idx].best_score = bs;
					g_camp_missions[idx].best_seconds = bt;
					g_camp_missions[idx].skulls_found = (short)PIN(sk, 0, 4);
					g_camp_missions[idx].laso_cleared = (laso != 0);
					g_camp_missions[idx].coop_cleared = (coop != 0);
				}
			}
			else if (strncmp(line, "MATCH:", 6) == 0 && g_recent_match_count < FIREFIGHT_RECENT_MATCH_MAX)
			{
				struct firefight_recent_match *rm = &g_recent_matches[g_recent_match_count];
				int won = 0, kl = 0, dt = 0, as = 0, modv = 0;
				long sc = 0, ts = 0;
				int consumed = 0;
				csmemset(rm, 0, sizeof(*rm));
				if (sscanf(line + 6, "%31[^:]:%31[^:]:%d:%d:%d:%d:%ld:%ld%n",
						rm->mode_name, rm->map_name, &won, &kl, &dt, &as, &sc, &ts, &consumed) >= 7)
				{
					rm->won = (won != 0);
					rm->kills = (short)kl;
					rm->deaths = (short)dt;
					rm->assists = (short)as;
					rm->score = sc;
					rm->timestamp_utc = ts;
					if (consumed > 0 && line[6 + consumed] == ':')
					{
						sscanf(line + 6 + consumed + 1, "%15[^:]:%d:%31[^:]:%95[^\r\n]",
							rm->gametype_key, &modv, rm->variant_name, rm->mod_tags);
						rm->modified = (modv != 0);
					}
					g_recent_match_count++;
				}
			}
			else if (strncmp(line, "EVENT_PROG:", 11) == 0)
			{
				faber_events_load_profile_line(line);
			}
		}
		free(file_buf);
	}

	if (!saw_ff_stats && (g_career_stats.total_matches > 0 || g_career_stats.total_kills > 0))
	{
		g_career_stats.ff_matches = MAX(0L, g_career_stats.total_matches - g_career_stats.mp_matches - g_career_stats.ranked_matches);
		g_career_stats.ff_kills = MAX(0L, g_career_stats.total_kills - g_career_stats.mp_kills - g_career_stats.ranked_kills);
		g_career_stats.ff_deaths = MAX(0L, g_career_stats.total_deaths - g_career_stats.mp_deaths - g_career_stats.ranked_deaths);
		g_career_stats.ff_assists = MAX(0L, g_career_stats.total_assists - g_career_stats.mp_assists - g_career_stats.ranked_assists);
		g_career_stats.ff_seconds = MAX(0L, g_career_stats.total_seconds - g_career_stats.mp_seconds - g_career_stats.ranked_seconds);
	}

	if (g_career_stats.career_xp <= 0 &&
		(g_career_stats.total_kills > 0 || g_career_stats.total_matches > 0 || g_career_stats.total_sets_completed > 0))
	{
		g_career_stats.career_xp =
			g_career_stats.total_kills * 50L +
			g_career_stats.total_sets_completed * 5000L +
			g_career_stats.total_matches * 1000L +
			g_career_stats.mp_kills * 100L;
		needs_identity_save = TRUE;
	}

	/* Enforce device-linked Player ID whenever hardware ID is available */
	if (derive_device_linked_identity(dev_id, sizeof(dev_id), dev_key, sizeof(dev_key)))
	{
		if (strcmp(g_player_id, dev_id) != 0 || strcmp(g_stats_key, dev_key) != 0)
		{
			snprintf(g_player_id, sizeof(g_player_id), "%s", dev_id);
			snprintf(g_stats_key, sizeof(g_stats_key), "%s", dev_key);
			needs_identity_save = TRUE;
		}
	}
	else if (!g_player_id[0] || !g_stats_key[0])
	{
		generate_profile_identity(profile_index);
		needs_identity_save = TRUE;
	}

	if (sync_retroactive_achievements(FALSE))
		needs_identity_save = TRUE;

	if (sync_suite_cosmetics_file())
		needs_identity_save = TRUE;

	sync_lite_profile_cosmetics();
	s_initial_cosmetics_synced = TRUE;

	if (needs_identity_save)
		save_profile_records(profile_index);

	if (!s_initial_web_sync_done && g_player_id[0] != '\0')
	{
		struct firefight_telemetry_session sync_session;
		s_initial_web_sync_done = TRUE;
		fill_sync_telemetry_session(profile_index, "auto_sync", &sync_session);
		dispatch_telemetry_post_async(profile_index, &sync_session);
	}
}

static void resolve_suite_cosmetics_path(char *out_path, size_t out_sz)
{
	char const *env_cos = getenv("HALO_FABER_COSMETICS_FILE");
	if (!out_path || !out_sz)
		return;
	out_path[0] = '\0';
	if (env_cos && env_cos[0])
	{
		snprintf(out_path, out_sz, "%s", env_cos);
		return;
	}
	if (fl_loader_is_hub_managed())
	{
		char const *local_app = getenv("LOCALAPPDATA");
		if (local_app && local_app[0])
		{
			snprintf(out_path, out_sz, "%s/FaberOnline/cosmetics.txt", local_app);
			return;
		}
	}
	{
		char const *local_app = getenv("LOCALAPPDATA");
		if (local_app && local_app[0])
		{
			char shared_cos[512];
			struct posix_file_information cinfo;
			snprintf(shared_cos, sizeof(shared_cos), "%s/FaberOnline/cosmetics.txt", local_app);
			if (posix_stat(shared_cos, &cinfo) == 0)
			{
				snprintf(out_path, out_sz, "%s", shared_cos);
				return;
			}
		}
	}
	{
		struct posix_file_information info;
		if (posix_stat("../FaberLive_data", &info) == 0 ||
			posix_stat("../../FaberOnline.exe", &info) == 0)
		{
			snprintf(out_path, out_sz, "../FaberLive_data/faberce_cosmetics.txt");
			return;
		}
	}
}

static unsigned long s_cosmetics_mtime_sec = 0;
static unsigned long s_cosmetics_mtime_nsec = 0;
static unsigned long s_cosmetics_size = 0;
static unsigned long s_cosmetics_last_poll_ms = 0;
static boolean s_cosmetics_stat_valid = FALSE;

static void record_cosmetics_file_stamp(char const *cpath)
{
	struct posix_file_information info;
	if (cpath && cpath[0] && posix_stat(cpath, &info) == 0)
	{
		s_cosmetics_mtime_sec = (unsigned long)info.modification_seconds;
		s_cosmetics_mtime_nsec = (unsigned long)info.modification_nanoseconds;
		s_cosmetics_size = (unsigned long)info.size_low;
		s_cosmetics_stat_valid = TRUE;
	}
}

static boolean write_suite_cosmetics_preserving_visor(char const *cpath)
{
	FILE *fp;
	struct faber_armor_loadout lo;
	int preserved_visor = -1;
	int preserved_fx = 0;
	int preserved_wskin = 0;
	int preserved_askin = 0;
	int preserved_visor_en = 1;
	int preserved_fx_en = 1;
	int preserved_wskin_en = 1;
	int preserved_askin_en = 1;
	char cline[256];
	char const *corner_str;
	int seed_corner = 0;

	if (!cpath || !cpath[0])
		return FALSE;

	faber_armor_get_loadout(NONE, &lo);
	preserved_visor = (int)PIN(lo.visor_style, 0, FABER_VISOR_STYLE_COUNT - 1);
	preserved_fx = (int)PIN(lo.armor_fx, 0, FABER_ARMOR_FX_COUNT - 1);
	preserved_wskin = (int)PIN(s_cos_weapon_skin, 0, 15);
	preserved_askin = (int)PIN(s_cos_armor_skin, 0, 15);
	preserved_visor_en = s_cos_visor_enabled ? 1 : 0;
	preserved_fx_en = s_cos_armor_fx_enabled ? 1 : 0;
	preserved_wskin_en = s_cos_wskin_enabled ? 1 : 0;
	preserved_askin_en = s_cos_askin_enabled ? 1 : 0;

	/* Preserve any existing VISOR_STYLE / FX_ID / WSKIN_ID / ASKIN_ID / opt-out lines on disk so in-game ARMOR edits never wipe them */
	fp = platform_fopen_host(cpath, "r");
	if (fp)
	{
		while (fgets(cline, sizeof(cline), fp))
		{
			int val = 0;
			if (strncmp(cline, "VISOR_STYLE:", 12) == 0 && sscanf(cline + 12, "%d", &val) == 1)
				preserved_visor = PIN(val, 0, FABER_VISOR_STYLE_COUNT - 1);
			else if (strncmp(cline, "FX_ID:", 6) == 0 && sscanf(cline + 6, "%d", &val) == 1)
				preserved_fx = PIN(val, 0, FABER_ARMOR_FX_COUNT - 1);
			else if (strncmp(cline, "VISOR_ENABLED:", 14) == 0 && sscanf(cline + 14, "%d", &val) == 1)
				preserved_visor_en = val ? 1 : 0;
			else if (strncmp(cline, "FX_ENABLED:", 11) == 0 && sscanf(cline + 11, "%d", &val) == 1)
				preserved_fx_en = val ? 1 : 0;
			else if (strncmp(cline, "WSKIN_ID:", 9) == 0 && sscanf(cline + 9, "%d", &val) == 1)
				preserved_wskin = PIN(val, 0, 15);
			else if (strncmp(cline, "ASKIN_ID:", 9) == 0 && sscanf(cline + 9, "%d", &val) == 1)
				preserved_askin = PIN(val, 0, 15);
			else if (strncmp(cline, "WSKIN_ENABLED:", 14) == 0 && sscanf(cline + 14, "%d", &val) == 1)
				preserved_wskin_en = val ? 1 : 0;
			else if (strncmp(cline, "ASKIN_ENABLED:", 14) == 0 && sscanf(cline + 14, "%d", &val) == 1)
				preserved_askin_en = val ? 1 : 0;
		}
		fclose(fp);
	}

	fp = platform_fopen_host(cpath, "w");
	if (!fp)
		return FALSE;

	fprintf(fp, "EMBLEM:%d:%d:%d:%d:%d:%d:%d\n",
		(int)g_profile_emblem.foreground,
		(int)g_profile_emblem.background,
		g_profile_emblem.secondary_layer ? 1 : 0,
		(int)g_profile_emblem.primary_color,
		(int)g_profile_emblem.secondary_color,
		(int)g_profile_emblem.background_color,
		(int)g_profile_emblem.nameplate);
	fprintf(fp, "ARMOR:%d:%d:%d:%d:%d:%d:%d:%d:%d:%d:%d:%d:%d:%d\n",
		(int)lo.species, (int)lo.elite_preset, (int)lo.spartan_preset,
		(int)lo.primary_color, (int)lo.secondary_color, (int)lo.visor_color,
		(int)lo.region_perms[0], (int)lo.region_perms[1],
		(int)lo.region_perms[2], (int)lo.region_perms[3],
		(int)lo.region_perms[4], (int)lo.region_perms[5],
		(int)lo.region_perms[6], (int)lo.region_perms[7]);
	fprintf(fp, "COUNTRY:%d\n", (int)PIN(g_country_code_idx, 0, FIREFIGHT_NAMEPLATE_FLAG_COUNT - 1));
	fprintf(fp, "CLAN:%s\n", g_clan_tag);
	corner_str = config_string("display.nameplate_corner");
	if (corner_str)
	{
		if (strcmp(corner_str, "top_left") == 0) seed_corner = 1;
		else if (strcmp(corner_str, "bottom_left") == 0) seed_corner = 2;
		else if (strcmp(corner_str, "bottom_right") == 0) seed_corner = 3;
	}
	fprintf(fp, "NAMEPLATE_DISPLAY:%d\n", config_boolean("display.nameplate_enabled") ? 1 : 0);
	fprintf(fp, "NAMEPLATE_CORNER:%d\n", seed_corner);
	fprintf(fp, "VISOR_STYLE:%d\n", preserved_visor);
	fprintf(fp, "FX_ID:%d\n", preserved_fx);
	fprintf(fp, "VISOR_ENABLED:%d\n", preserved_visor_en);
	fprintf(fp, "FX_ENABLED:%d\n", preserved_fx_en);
	fprintf(fp, "WSKIN_ID:%d\n", preserved_wskin);
	fprintf(fp, "ASKIN_ID:%d\n", preserved_askin);
	fprintf(fp, "WSKIN_ENABLED:%d\n", preserved_wskin_en);
	fprintf(fp, "ASKIN_ENABLED:%d\n", preserved_askin_en);
	fclose(fp);
	record_cosmetics_file_stamp(cpath);
	return TRUE;
}

static boolean sync_suite_cosmetics_file(void)
{
	char cpath[512];
	FILE *fp;
	char cline[256];
	int corner = 0, np_disp = 1;
	static char const *const k_corners[4] = { "top_right", "top_left", "bottom_left", "bottom_right" };

	resolve_suite_cosmetics_path(cpath, sizeof(cpath));
	if (!cpath[0])
		return FALSE;

	fp = platform_fopen_host(cpath, "r");
	if (!fp)
	{
		/* Never overwrite an existing faberce_cosmetics.txt on transient sharing/lock errors */
		{
			struct posix_file_information existing_info;
			if (posix_stat(cpath, &existing_info) == 0)
				return FALSE;
		}
		write_suite_cosmetics_preserving_visor(cpath);
		return FALSE;
	}

	while (fgets(cline, sizeof(cline), fp))
	{
		size_t ln = strlen(cline);
		while (ln > 0 && (cline[ln - 1] == '\r' || cline[ln - 1] == '\n')) cline[--ln] = '\0';
		if (strncmp(cline, "EMBLEM:", 7) == 0)
		{
			int fg = 0, bg = 1, sec = 1, c1 = 11, c2 = 0, c3 = 3, np = 0;
			if (sscanf(cline + 7, "%d:%d:%d:%d:%d:%d:%d", &fg, &bg, &sec, &c1, &c2, &c3, &np) >= 6)
			{
				g_profile_emblem.foreground = (short)PIN(fg, 0, FIREFIGHT_EMBLEM_FOREGROUND_COUNT - 1);
				g_profile_emblem.background = (short)PIN(bg, 0, FIREFIGHT_EMBLEM_BACKGROUND_COUNT - 1);
				g_profile_emblem.secondary_layer = (sec != 0) ? TRUE : FALSE;
				g_profile_emblem.primary_color = (short)PIN(c1, 0, FIREFIGHT_EMBLEM_COLOR_COUNT - 1);
				g_profile_emblem.secondary_color = (short)PIN(c2, 0, FIREFIGHT_EMBLEM_COLOR_COUNT - 1);
				g_profile_emblem.background_color = (short)PIN(c3, 0, FIREFIGHT_EMBLEM_COLOR_COUNT - 1);
				g_profile_emblem.nameplate = (short)PIN(np, 0, FIREFIGHT_NAMEPLATE_MAX_ID);
			}
		}
		else if (strncmp(cline, "ARMOR:", 6) == 0)
		{
			faber_armor_load_profile_line(cline);
		}
		else if (strncmp(cline, "VISOR_STYLE:", 12) == 0)
		{
			int vs = 0;
			if (sscanf(cline + 12, "%d", &vs) == 1)
				faber_armor_set_visor_style_silent((short)vs);
		}
		else if (strncmp(cline, "FX_ID:", 6) == 0)
		{
			int fx = 0;
			if (sscanf(cline + 6, "%d", &fx) == 1)
			{
				s_cos_armor_fx = (short)PIN(fx, 0, FABER_ARMOR_FX_COUNT - 1);
				faber_armor_set_armor_fx_silent(s_cos_armor_fx);
			}
		}
		else if (strncmp(cline, "VISOR_ENABLED:", 14) == 0)
		{
			s_cos_visor_enabled = atoi(cline + 14) ? TRUE : FALSE;
		}
		else if (strncmp(cline, "FX_ENABLED:", 11) == 0)
		{
			s_cos_armor_fx_enabled = atoi(cline + 11) ? TRUE : FALSE;
		}
		else if (strncmp(cline, "WSKIN_ID:", 9) == 0)
		{
			int ws = 0;
			if (sscanf(cline + 9, "%d", &ws) == 1)
				s_cos_weapon_skin = (short)PIN(ws, 0, 15);
		}
		else if (strncmp(cline, "ASKIN_ID:", 9) == 0)
		{
			int as = 0;
			if (sscanf(cline + 9, "%d", &as) == 1)
				s_cos_armor_skin = (short)PIN(as, 0, 15);
		}
		else if (strncmp(cline, "WSKIN_ENABLED:", 14) == 0)
		{
			s_cos_wskin_enabled = atoi(cline + 14) ? TRUE : FALSE;
		}
		else if (strncmp(cline, "ASKIN_ENABLED:", 14) == 0)
		{
			s_cos_askin_enabled = atoi(cline + 14) ? TRUE : FALSE;
		}
		else if (strncmp(cline, "COUNTRY:", 8) == 0)
		{
			int ci = 0;
			if (sscanf(cline + 8, "%d", &ci) == 1)
				g_country_code_idx = (short)PIN(ci, 0, FIREFIGHT_NAMEPLATE_FLAG_COUNT - 1);
		}
		else if (strncmp(cline, "CLAN:", 5) == 0)
		{
			char const *raw_tag = cline + 5;
			char clean[8];
			size_t n = 0;
			size_t i;
			for (i = 0; raw_tag[i] && n < 6; i++)
			{
				unsigned char ch = (unsigned char)raw_tag[i];
				if (ch >= 'a' && ch <= 'z')
					ch = (unsigned char)(ch - 'a' + 'A');
				if ((ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '_' || ch == '-')
					clean[n++] = (char)ch;
			}
			clean[n] = '\0';
			snprintf(g_clan_tag, sizeof(g_clan_tag), "%s", clean);
		}
		else if (strncmp(cline, "NAMEPLATE_DISPLAY:", 18) == 0)
		{
			np_disp = atoi(cline + 18) ? 1 : 0;
			config_write("display.nameplate_enabled", np_disp ? "true" : "false");
		}
		else if (strncmp(cline, "NAMEPLATE_CORNER:", 17) == 0)
		{
			corner = PIN(atoi(cline + 17), 0, 3);
			config_write("display.nameplate_corner", k_corners[corner]);
		}
	}
	fclose(fp);
	record_cosmetics_file_stamp(cpath);
	return TRUE;
}

void firefight_stats_sync_cosmetics_now(void)
{
	sync_suite_cosmetics_file();
	sync_lite_profile_cosmetics();
	s_initial_cosmetics_synced = TRUE;
}

void firefight_stats_poll_cosmetics_live(void)
{
	if (!s_initial_cosmetics_synced)
		firefight_stats_sync_cosmetics_now();
	maybe_reload_suite_cosmetics_live(NONE);
}

short firefight_stats_get_visor_style(void)
{
	return faber_armor_get_visor_style(NONE);
}

short firefight_stats_get_armor_fx(void)
{
	return (short)PIN(s_cos_armor_fx, 0, FABER_ARMOR_FX_COUNT - 1);
}

boolean firefight_stats_visors_enabled(void)
{
	return config_boolean("display.custom_visors") && s_cos_visor_enabled;
}

boolean firefight_stats_armor_fx_enabled(void)
{
	return config_boolean("display.armor_effects") && s_cos_armor_fx_enabled;
}

short firefight_stats_get_weapon_skin(void)
{
	return (short)PIN(s_cos_weapon_skin, 0, 15);
}

short firefight_stats_get_armor_skin(void)
{
	return (short)PIN(s_cos_armor_skin, 0, 15);
}

boolean firefight_stats_weapon_skins_enabled(void)
{
	return config_boolean("display.weapon_skins") && s_cos_wskin_enabled;
}

boolean firefight_stats_armor_skins_enabled(void)
{
	return config_boolean("display.armor_skins") && s_cos_askin_enabled;
}

static void maybe_reload_suite_cosmetics_live(long profile_index)
{
	char cpath[512];
	unsigned long now_ms;
	struct posix_file_information info;
	long lite_dirty;

#if defined(__clang__) || defined(__GNUC__)
	lite_dirty = __atomic_exchange_n(&s_lite_cosmetics_dirty, 0L, __ATOMIC_ACQ_REL);
#else
	lite_dirty = s_lite_cosmetics_dirty;
	s_lite_cosmetics_dirty = 0L;
#endif
	if (lite_dirty)
		sync_lite_profile_cosmetics();

	now_ms = system_milliseconds();
	if (s_cosmetics_last_poll_ms != 0 && (now_ms - s_cosmetics_last_poll_ms) < 500UL)
		return;
	s_cosmetics_last_poll_ms = now_ms ? now_ms : 1UL;

	resolve_suite_cosmetics_path(cpath, sizeof(cpath));
	if (!cpath[0])
		return;

	if (posix_stat(cpath, &info) != 0)
		return;
	if (!s_cosmetics_stat_valid ||
		s_cosmetics_mtime_sec != (unsigned long)info.modification_seconds ||
		s_cosmetics_mtime_nsec != (unsigned long)info.modification_nanoseconds ||
		s_cosmetics_size != (unsigned long)info.size_low)
	{
		if (sync_suite_cosmetics_file() && g_career_loaded)
		{
			long active_idx = get_active_profile_index(profile_index);
			save_profile_records(active_idx);
			if (g_player_id[0] != '\0')
			{
				struct firefight_telemetry_session sync_session;
				fill_sync_telemetry_session(active_idx, "auto_sync", &sync_session);
				dispatch_telemetry_post_async(active_idx, &sync_session);
			}
		}
	}
}

static void save_profile_records(long profile_index)
{
	char path[300];
	size_t cap = 65536;
	char *buf;
	size_t pos = 0;
	short i;

	profile_index = get_active_profile_index(profile_index);
	if (!g_player_id[0] || !g_stats_key[0])
		generate_profile_identity(profile_index);

	if (!get_profile_file_path(profile_index, FIREFIGHT_RECORDS_FILE, path, sizeof(path)))
		return;

	buf = (char *)malloc(cap);
	if (!buf)
		return;

	pos += (size_t)snprintf(buf + pos, cap - pos, "IDENTITY:%s:%s\n", g_player_id, g_stats_key);
	pos += (size_t)snprintf(
		buf + pos,
		cap - pos,
		"CAREER:%ld:%ld:%ld:%ld:%ld:%ld:%ld:%ld:%ld:%ld\n",
		g_career_stats.total_matches,
		g_career_stats.total_sets_completed,
		g_career_stats.total_waves_cleared,
		g_career_stats.total_kills,
		g_career_stats.total_boss_kills,
		g_career_stats.total_score,
		g_career_stats.total_seconds,
		g_career_stats.total_deaths,
		g_career_stats.total_assists,
		g_career_stats.best_kill_spree);
	pos += (size_t)snprintf(
		buf + pos,
		cap - pos,
		"MP_STATS:%ld:%ld:%ld:%ld:%ld:%ld:%ld:%ld:%ld:%ld\n",
		g_career_stats.mp_matches,
		g_career_stats.mp_kills,
		g_career_stats.mp_deaths,
		g_career_stats.mp_assists,
		g_career_stats.mp_score,
		g_career_stats.ranked_matches,
		g_career_stats.ranked_kills,
		g_career_stats.ranked_deaths,
		g_career_stats.ranked_assists,
		g_career_stats.ranked_csr);
	pos += (size_t)snprintf(
		buf + pos,
		cap - pos,
		"FF_STATS:%ld:%ld:%ld:%ld:%ld:%ld:%ld:%ld\n",
		g_career_stats.ff_matches,
		g_career_stats.ff_kills,
		g_career_stats.ff_deaths,
		g_career_stats.ff_assists,
		g_career_stats.ff_seconds,
		g_career_stats.mp_seconds,
		g_career_stats.ranked_seconds,
		g_career_stats.reset_epoch);
	pos += (size_t)snprintf(buf + pos, cap - pos, "CAREER_XP:%ld\n", g_career_stats.career_xp);
	pos += (size_t)snprintf(
		buf + pos,
		cap - pos,
		"H3_RANKED:%ld:%ld:%ld:%ld\n",
		PIN(g_career_stats.ranked_points, 0L, 100L),
		MAX(0L, g_career_stats.ranked_wins),
		MAX(0L, g_career_stats.ranked_losses),
		MAX(0L, g_career_stats.ranked_draws));
	pos += (size_t)snprintf(
		buf + pos,
		cap - pos,
		"EMBLEM:%d:%d:%d:%d:%d:%d:%d\n",
		(int)g_profile_emblem.foreground,
		(int)g_profile_emblem.background,
		g_profile_emblem.secondary_layer ? 1 : 0,
		(int)g_profile_emblem.primary_color,
		(int)g_profile_emblem.secondary_color,
		(int)g_profile_emblem.background_color,
		(int)g_profile_emblem.nameplate);

	pos += (size_t)snprintf(buf + pos, cap - pos, "WEAPON_KILLS:");
	for (i = 0; i < FIREFIGHT_MASTERY_WEAPON_COUNT && pos + 32 < cap; i++)
	{
		pos += (size_t)snprintf(
			buf + pos,
			cap - pos,
			"%ld%s",
			g_career_stats.weapon_kills[i],
			(i + 1 < FIREFIGHT_MASTERY_WEAPON_COUNT) ? ":" : "\n");
	}
	pos += (size_t)snprintf(
		buf + pos,
		cap - pos,
		"COMBAT_EXT:%ld:%ld\n",
		MAX(0L, g_career_stats.total_headshots),
		MAX(0L, g_career_stats.campaign_kills));
	pos += (size_t)snprintf(buf + pos, cap - pos, "CHAL_TOTAL:%ld\n", MAX(0L, g_total_challenges_completed));

	check_and_rotate_challenge_periods();
	pos += (size_t)snprintf(
		buf + pos,
		cap - pos,
		"DAILY_CHAL2:%ld:%08lX:%08lX:%08lX:%08lX:",
		g_challenge_day_id,
		g_daily_completed[3], g_daily_completed[2],
		g_daily_completed[1], g_daily_completed[0]);
	for (i = 0; i < CHALLENGE_POOL_COUNT && pos + 32 < cap; i++)
	{
		pos += (size_t)snprintf(
			buf + pos,
			cap - pos,
			"%ld%s",
			g_daily_progress[i],
			(i + 1 < CHALLENGE_POOL_COUNT) ? ":" : "\n");
	}

	pos += (size_t)snprintf(
		buf + pos,
		cap - pos,
		"WEEKLY_CHAL2:%ld:%08lX:%08lX:%08lX:%08lX:",
		g_challenge_week_id,
		g_weekly_completed[3], g_weekly_completed[2],
		g_weekly_completed[1], g_weekly_completed[0]);
	for (i = 0; i < CHALLENGE_POOL_COUNT && pos + 32 < cap; i++)
	{
		pos += (size_t)snprintf(
			buf + pos,
			cap - pos,
			"%ld%s",
			g_weekly_progress[i],
			(i + 1 < CHALLENGE_POOL_COUNT) ? ":" : "\n");
	}

	for (i = 0; i < FIREFIGHT_MP_GAMETYPE_COUNT && pos + 160 < cap; i++)
	{
		struct firefight_gametype_stats const *gs = &g_gametype_stats[i];
		if (gs->matches == 0 && gs->kills == 0 && gs->score == 0 && gs->obj_primary == 0)
			continue;
		pos += (size_t)snprintf(buf + pos, cap - pos,
			"GT_STATS:%d:%ld:%ld:%ld:%ld:%ld:%ld:%ld\n",
			(int)i, gs->matches, gs->wins, gs->kills, gs->deaths, gs->assists, gs->score, gs->modified_matches);
		pos += (size_t)snprintf(buf + pos, cap - pos,
			"GT_STATS2:%d:%ld:%ld:%ld:%ld\n",
			(int)i, gs->play_seconds, gs->obj_primary, gs->obj_secondary, gs->sprees);
	}
	pos += (size_t)snprintf(buf + pos, cap - pos,
		"CUSTOM_STATS:%ld:%ld:%ld:%ld:%ld:%ld\n"
		"CUSTOM_STATS2:%ld\n",
		g_custom_social_stats.matches, g_custom_social_stats.wins, g_custom_social_stats.kills,
		g_custom_social_stats.deaths, g_custom_social_stats.assists, g_custom_social_stats.score,
		g_custom_social_stats.play_seconds);

	pos += (size_t)snprintf(
		buf + pos,
		cap - pos,
		"ACHIEVEMENTS:%08lX:%08lX\n",
		g_career_stats.achievements_hi,
		g_career_stats.achievements_lo);

	pos += (size_t)snprintf(buf + pos, cap - pos, "MEDALS:");
	for (i = 0; i < 38 && pos + 32 < cap; i++)
	{
		pos += (size_t)snprintf(buf + pos, cap - pos, "%ld%s", g_career_stats.medal_counts[i], (i < 37) ? ":" : "\n");
	}

	pos += (size_t)snprintf(buf + pos, cap - pos, "MP_MEDALS:");
	for (i = 0; i < 38 && pos + 32 < cap; i++)
	{
		pos += (size_t)snprintf(buf + pos, cap - pos, "%ld%s", g_career_stats.mp_medal_counts[i], (i < 37) ? ":" : "\n");
	}

	for (i = 0; i < g_map_record_count && pos + 128 < cap; i++)
	{
		struct firefight_stored_map_entry const *e = &g_map_records[i];
		if (!e->valid || !e->map_key[0])
			continue;

		pos += (size_t)snprintf(
			buf + pos,
			cap - pos,
			"MAP:%s:%ld:%d:%d:%d:%ld:%d:%d:%ld\n",
			e->map_key,
			e->record.best_score,
			(int)e->record.best_set,
			(int)e->record.best_round,
			(int)e->record.best_wave,
			e->record.best_seconds,
			(int)e->record.best_difficulty,
			(int)e->record.best_skulls,
			e->record.best_medals);
	}

	pos += (size_t)snprintf(buf + pos, cap - pos, "COUNTRY:%d\n", (int)g_country_code_idx);
	if (g_clan_tag[0])
		pos += (size_t)snprintf(buf + pos, cap - pos, "CLAN:%s\n", g_clan_tag);
	pos += (size_t)snprintf(buf + pos, cap - pos, "PINNED:%d:%d:%d:%d\n",
		(int)g_pinned_achievements[0], (int)g_pinned_achievements[1],
		(int)g_pinned_achievements[2], (int)g_pinned_achievements[3]);
	for (i = 0; i < FIREFIGHT_CAMPAIGN_MISSION_COUNT && pos + 96 < cap; i++)
	{
		pos += (size_t)snprintf(buf + pos, cap - pos, "CM:%d:%d:%ld:%ld:%d:%d:%d\n",
			(int)i, (int)g_camp_missions[i].best_difficulty,
			g_camp_missions[i].best_score, g_camp_missions[i].best_seconds,
			(int)g_camp_missions[i].skulls_found,
			g_camp_missions[i].laso_cleared ? 1 : 0,
			g_camp_missions[i].coop_cleared ? 1 : 0);
	}
	for (i = 0; i < g_recent_match_count && pos + 256 < cap; i++)
	{
		struct firefight_recent_match const *rm = &g_recent_matches[i];
		pos += (size_t)snprintf(buf + pos, cap - pos, "MATCH:%s:%s:%d:%d:%d:%d:%ld:%ld:%s:%d:%s:%s\n",
			rm->mode_name[0] ? rm->mode_name : "Match",
			rm->map_name[0] ? rm->map_name : "map",
			rm->won ? 1 : 0, (int)rm->kills, (int)rm->deaths, (int)rm->assists,
			rm->score, rm->timestamp_utc,
			rm->gametype_key[0] ? rm->gametype_key : "-",
			rm->modified ? 1 : 0,
			rm->variant_name[0] ? rm->variant_name : "-",
			rm->mod_tags[0] ? rm->mod_tags : "-");
	}
	pos = faber_events_append_profile_lines(buf, pos, cap);
	pos = faber_armor_append_profile_line(buf, pos, cap);

	/* Compute and append HMAC-SHA256 integrity seal */
	if (pos + 80 < cap)
	{
		char *msg_buf = (char *)malloc(pos + 15);
		if (msg_buf)
		{
			char sig_hex[65];
			memcpy(msg_buf, "faber_save_v1:", 14);
			memcpy(msg_buf + 14, buf, pos);
			msg_buf[pos + 14] = '\0';
			faber_hmac_sha256_hex(g_stats_key, strlen(g_stats_key), msg_buf, pos + 14, sig_hex);
			pos += (size_t)snprintf(buf + pos, cap - pos, "SIG:%s\n", sig_hex);
			free(msg_buf);
		}
	}

	write_xbox_text_file(path, buf, pos);
	if (strcmp(path, "u:\\saved_games\\" FIREFIGHT_RECORDS_FILE) != 0)
		write_xbox_text_file("u:\\saved_games\\" FIREFIGHT_RECORDS_FILE, buf, pos);
	free(buf);
	g_profile_records_dirty = FALSE;
}

/* ---------- public code */

void firefight_stats_get_player_id(long profile_index, char *out_id, size_t id_size)
{
	if (!out_id || id_size == 0)
		return;

	load_profile_records(profile_index);
	snprintf(out_id, id_size, "%s", g_player_id[0] ? g_player_id : "0000000000000000");
}

short firefight_stats_get_map_record_count(long profile_index)
{
	load_profile_records(profile_index);
	return g_map_record_count;
}

boolean firefight_stats_get_indexed_map_record(
	short index,
	long profile_index,
	char *out_map_key,
	size_t key_size,
	struct firefight_map_record *out_record)
{
	load_profile_records(profile_index);
	if (index < 0 || index >= g_map_record_count || !g_map_records[index].valid)
		return FALSE;

	if (out_map_key && key_size > 0)
		snprintf(out_map_key, key_size, "%s", g_map_records[index].map_key);
	if (out_record)
		*out_record = g_map_records[index].record;
	return TRUE;
}

static char *serialize_telemetry_json_payload(
	long profile_index,
	struct firefight_telemetry_session const *session);
static void fill_sync_telemetry_session(long profile_index, char const *category, struct firefight_telemetry_session *out_session);

/* Writes the profile's stats, the same JSON the stats service is sent, to firefight_stats_export.json in
the profile's folder (the Service Record's EXPORT JSON, and stats.auto_export_json). */
boolean firefight_stats_export_json(
	long profile_index,
	char *out_path,
	size_t path_size)
{
	struct firefight_telemetry_session session;
	char path[300];
	char *payload;
	boolean written;

	if (out_path && path_size > 0)
		out_path[0] = '\0';
	profile_index = get_active_profile_index(profile_index);
	if (!get_profile_file_path(profile_index, FIREFIGHT_EXPORT_JSON_FILE, path, sizeof(path)))
		return FALSE;
	fill_sync_telemetry_session(profile_index, "export", &session);
	payload = serialize_telemetry_json_payload(profile_index, &session);
	if (!payload)
		return FALSE;
	written = write_xbox_text_file(path, payload, strlen(payload));
	free(payload);
	if (written && out_path && path_size > 0)
		snprintf(out_path, path_size, "%s", path);
	return written;
}

static int stats_url_trim_https(char const *raw, char *out, size_t out_sz)
{
	size_t len;

	if (!out || out_sz == 0)
		return 0;
	out[0] = '\0';
	if (!raw)
		return 0;
	while (*raw == ' ' || *raw == '\t' || *raw == '\r' || *raw == '\n')
		raw++;
	snprintf(out, out_sz, "%s", raw);
	len = strlen(out);
	while (len > 0 && (out[len - 1] == ' ' || out[len - 1] == '\t' || out[len - 1] == '\r' || out[len - 1] == '\n'))
		out[--len] = '\0';
	return (strncmp(out, "https://", 8) == 0 && out[8] != '\0') ? 1 : 0;
}

static const char *get_stats_telemetry_url(void)
{
	static char s_trimmed_url[256];
	const char *env_url = getenv("HALO_STATS_URL");
	const char *cfg_url;

	if (stats_url_trim_https(env_url, s_trimmed_url, sizeof(s_trimmed_url)))
		return s_trimmed_url;

	cfg_url = config_string("stats.api_url");
	if (stats_url_trim_https(cfg_url, s_trimmed_url, sizeof(s_trimmed_url)))
		return s_trimmed_url;

	return DEFAULT_HALO_STATS_API_URL;
}

static void get_active_player_name_utf8(long profile_index, char *out_name, size_t name_size)
{
	struct player_profile profile;
	size_t i;

	if (!out_name || name_size == 0)
		return;

	out_name[0] = '\0';
	profile_index = get_active_profile_index(profile_index);
	if (profile_index != NONE && player_profile_get(profile_index, &profile))
	{
		for (i = 0; i < MAXIMUM_PLAYER_PROFILE_NAME_LENGTH && profile.player_name[i] != 0 && i + 1 < name_size; i++)
		{
			wchar_t ch = profile.player_name[i];
			if (ch == L'"' || ch == L'\\')
				out_name[i] = '_';
			else if (ch >= 32 && ch < 127)
				out_name[i] = (char)ch;
			else
				out_name[i] = '_';
		}
		out_name[i] = '\0';
	}

	if (!out_name[0])
		snprintf(out_name, name_size, "%s", g_player_id[0] ? g_player_id : "Spartan");
}

static long count_unlocked_skulls(void)
{
	struct skull_set u_set = skulls_unlocked_set();
	long unlocked = 0;
	int i;

	for (i = 0; i < NUMBER_OF_SKULLS; i++)
	{
		if (skull_set_has(&u_set, i))
			unlocked++;
	}
	return unlocked;
}

static void json_escape_stats_str(char const *src, char *dst, size_t cap)
{
	size_t i = 0;
	if (!dst || cap == 0)
		return;
	if (!src)
	{
		dst[0] = '\0';
		return;
	}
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

static char *serialize_telemetry_json_payload(
	long profile_index,
	struct firefight_telemetry_session const *session)
{
	size_t capacity = 98304;
	char *buf = (char *)malloc(capacity);
	size_t pos = 0;
	long total_medals = 0;
	long mp_total_medals = 0;
	short ach_unlocked = 0;
	short ach_score = 0;
	short ach_max_score = 0;
	short ach_i;
	boolean has_active_code = FALSE;
	short i;

	if (!buf || !session)
	{
		free(buf);
		return NULL;
	}

	profile_index = get_active_profile_index(profile_index);
	load_profile_records(profile_index);
	if (g_profile_records_dirty)
		save_profile_records(profile_index);
	ach_score = compute_unlocked_achievement_score(&ach_unlocked);
	for (ach_i = 0; ach_i < HALO_ACHIEVEMENT_COUNT; ach_i++)
		ach_max_score += s_achievement_defs[ach_i].points;

	if (g_active_link_code[0] != '\0' &&
		(g_active_link_expiry_ms == 0 || system_milliseconds() < g_active_link_expiry_ms))
	{
		has_active_code = TRUE;
	}

	for (i = 0; i < 38; i++)
	{
		total_medals += g_career_stats.medal_counts[i];
		mp_total_medals += g_career_stats.mp_medal_counts[i];
	}

	{
		struct firefight_mcc_rank_info rk;
		struct firefight_h3_ranked_info h3_rk;
		struct player_profile prof_data;
		char ed_pubkey[80];
		int armor_col = 6;
		if (profile_index != NONE && player_profile_get(profile_index, &prof_data))
			armor_col = (int)PIN(prof_data.primary_color_index, 0, 17);
		derive_ed25519_keypair(g_stats_key, NULL, NULL, ed_pubkey);
		compute_mcc_rank_from_xp(g_career_stats.career_xp, &rk);
		compute_h3_ranked_from_points(
			g_career_stats.ranked_points,
			g_career_stats.ranked_wins,
			g_career_stats.ranked_losses,
			g_career_stats.ranked_draws,
			&h3_rk);

		pos += (size_t)snprintf(
			buf + pos,
			capacity - pos,
			"{\n"
			"  \"game\": \"FaberCE\",\n"
			"  \"schema_version\": 4,\n"
			"  \"client_version\": \"3.24.6\",\n"
			"  \"category\": \"%s\",\n"
			"  \"player_id\": \"%s\",\n"
			"  \"device_id\": \"%s\",\n"
			"  \"ed25519_pubkey\": \"%s\",\n"
			"  \"reset_epoch\": %ld,\n"
			"  \"link_code\": \"%s\",\n"
			"  \"player_name\": \"%s\",\n"
			"  \"map_name\": \"%s\",\n"
			"  \"difficulty\": %d,\n"
			"  \"score\": %ld,\n"
			"  \"kills\": %ld,\n"
			"  \"deaths\": %ld,\n"
			"  \"sets_completed\": %ld,\n"
			"  \"rounds_completed\": %ld,\n"
			"  \"waves_completed\": %ld,\n"
			"  \"generators_defended\": %ld,\n"
			"  \"duration_seconds\": %ld,\n"
			"  \"skulls_unlocked_count\": %ld,\n"
			"  \"achievement_score\": %d,\n"
			"  \"max_achievement_score\": %d,\n"
			"  \"achievements_unlocked\": %d,\n"
			"  \"achievements_total\": %d,\n"
			"  \"achievements_lo\": %lu,\n"
			"  \"achievements_hi\": %lu,\n"
			"  \"career_xp\": %ld,\n"
			"  \"mcc_tour\": %d,\n"
			"  \"mcc_tour_name\": \"%s\",\n"
			"  \"mcc_rank\": %d,\n"
			"  \"mcc_rank_name\": \"%s\",\n"
			"  \"ranked_points\": %ld,\n"
			"  \"ranked_rank_index\": %d,\n"
			"  \"ranked_rank_name\": \"%s\",\n"
			"  \"ranked_wins\": %ld,\n"
			"  \"ranked_losses\": %ld,\n"
			"  \"ranked_draws\": %ld,\n"
			"  \"armor_color\": %d,\n"
			"  \"emblem\": {\n"
			"    \"fg\": %d,\n"
			"    \"bg\": %d,\n"
			"    \"toggle\": %d,\n"
			"    \"c1\": %d,\n"
			"    \"c2\": %d,\n"
			"    \"c3\": %d,\n"
			"    \"nameplate\": %d\n"
			"  },\n"
			"  \"career\": {\n"
			"    \"total_matches\": %ld,\n"
			"    \"total_sets_completed\": %ld,\n"
			"    \"total_waves_cleared\": %ld,\n"
			"    \"total_kills\": %ld,\n"
			"    \"total_boss_kills\": %ld,\n"
			"    \"total_deaths\": %ld,\n"
			"    \"total_assists\": %ld,\n"
			"    \"best_kill_spree\": %ld,\n"
			"    \"total_score\": %ld,\n"
			"    \"total_seconds\": %ld,\n"
			"    \"total_medals\": %ld,\n"
			"    \"mp_total_medals\": %ld,\n"
			"    \"ff_matches\": %ld,\n"
			"    \"ff_kills\": %ld,\n"
			"    \"ff_deaths\": %ld,\n"
			"    \"ff_assists\": %ld,\n"
			"    \"ff_seconds\": %ld,\n"
			"    \"mp_matches\": %ld,\n"
			"    \"mp_kills\": %ld,\n"
			"    \"mp_deaths\": %ld,\n"
			"    \"mp_assists\": %ld,\n"
			"    \"mp_score\": %ld,\n"
			"    \"mp_seconds\": %ld,\n"
			"    \"ranked_matches\": %ld,\n"
			"    \"ranked_kills\": %ld,\n"
			"    \"ranked_deaths\": %ld,\n"
			"    \"ranked_assists\": %ld,\n"
			"    \"ranked_seconds\": %ld,\n"
			"    \"reset_epoch\": %ld,\n"
			"    \"ranked_csr\": %ld,\n"
			"    \"ranked_points\": %ld,\n"
			"    \"ranked_wins\": %ld,\n"
			"    \"ranked_losses\": %ld,\n"
			"    \"ranked_draws\": %ld,\n"
			"    \"career_xp\": %ld,\n"
			"    \"weapon_kills\": [%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld]\n"
			"  },\n"
			"  \"achievements\": {\n",
			session->category[0] ? session->category : "firefight",
			g_player_id[0] ? g_player_id : "0000000000000000",
			g_player_id[0] ? g_player_id : "0000000000000000",
			ed_pubkey,
			g_career_stats.reset_epoch,
			has_active_code ? g_active_link_code : "",
			session->player_name,
			session->map_name[0] ? session->map_name : "unknown",
			(int)session->difficulty,
			session->score,
			session->kills,
			session->deaths,
			session->sets_completed,
			session->rounds_completed,
			session->waves_completed,
			session->generators_defended,
			session->duration_seconds,
			session->skulls_unlocked_count,
			(int)ach_score,
			(int)ach_max_score,
			(int)ach_unlocked,
			(int)HALO_ACHIEVEMENT_COUNT,
			g_career_stats.achievements_lo,
			g_career_stats.achievements_hi,
			g_career_stats.career_xp,
			(int)rk.tour_number,
			rk.tour_name,
			(int)rk.rank_in_tour,
			rk.rank_name,
			h3_rk.points,
			(int)h3_rk.rank_index,
			h3_rk.rank_name,
			h3_rk.wins,
			h3_rk.losses,
			h3_rk.draws,
			armor_col,
			(int)g_profile_emblem.foreground,
			(int)g_profile_emblem.background,
			g_profile_emblem.secondary_layer ? 1 : 0,
			(int)g_profile_emblem.primary_color,
			(int)g_profile_emblem.secondary_color,
			(int)g_profile_emblem.background_color,
			(int)g_profile_emblem.nameplate,
			g_career_stats.total_matches,
			g_career_stats.total_sets_completed,
			g_career_stats.total_waves_cleared,
			g_career_stats.total_kills,
			g_career_stats.total_boss_kills,
			g_career_stats.total_deaths,
			g_career_stats.total_assists,
			g_career_stats.best_kill_spree,
			g_career_stats.total_score,
			g_career_stats.total_seconds,
			total_medals,
			mp_total_medals,
			g_career_stats.ff_matches,
			g_career_stats.ff_kills,
			g_career_stats.ff_deaths,
			g_career_stats.ff_assists,
			g_career_stats.ff_seconds,
			g_career_stats.mp_matches,
			g_career_stats.mp_kills,
			g_career_stats.mp_deaths,
			g_career_stats.mp_assists,
			g_career_stats.mp_score,
			g_career_stats.mp_seconds,
			g_career_stats.ranked_matches,
			g_career_stats.ranked_kills,
			g_career_stats.ranked_deaths,
			g_career_stats.ranked_assists,
			g_career_stats.ranked_seconds,
			g_career_stats.reset_epoch,
			h3_rk.points,
			h3_rk.points,
			h3_rk.wins,
			h3_rk.losses,
			h3_rk.draws,
			g_career_stats.career_xp,
			g_career_stats.weapon_kills[0],
			g_career_stats.weapon_kills[1],
			g_career_stats.weapon_kills[2],
			g_career_stats.weapon_kills[3],
			g_career_stats.weapon_kills[4],
			g_career_stats.weapon_kills[5],
			g_career_stats.weapon_kills[6],
			g_career_stats.weapon_kills[7],
			g_career_stats.weapon_kills[8],
			g_career_stats.weapon_kills[9]);
	}

	for (i = 0; i < HALO_ACHIEVEMENT_COUNT && pos + 128 < capacity; i++)
	{
		pos += (size_t)snprintf(
			buf + pos,
			capacity - pos,
			"    \"%s\": %d%s\n",
			s_achievement_defs[i].key,
			is_ach_bit_set(i) ? 1 : 0,
			(i + 1 < HALO_ACHIEVEMENT_COUNT) ? "," : "");
	}

	pos += (size_t)snprintf(buf + pos, capacity - pos, "  },\n  \"medals\": {\n");

	for (i = 0; i < NUMBER_OF_CAMPAIGN_MEDALS && pos + 128 < capacity; i++)
	{
		pos += (size_t)snprintf(
			buf + pos,
			capacity - pos,
			"    \"%s\": %ld%s\n",
			campaign_medal_descriptions[i].key,
			g_career_stats.medal_counts[i],
			(i + 1 < NUMBER_OF_CAMPAIGN_MEDALS) ? "," : "");
	}

	pos += (size_t)snprintf(buf + pos, capacity - pos, "  },\n  \"mp_medals\": {\n");

	for (i = 0; i < NUMBER_OF_CAMPAIGN_MEDALS && pos + 128 < capacity; i++)
	{
		pos += (size_t)snprintf(
			buf + pos,
			capacity - pos,
			"    \"%s\": %ld%s\n",
			campaign_medal_descriptions[i].key,
			g_career_stats.mp_medal_counts[i],
			(i + 1 < NUMBER_OF_CAMPAIGN_MEDALS) ? "," : "");
	}

	pos += (size_t)snprintf(buf + pos, capacity - pos, "  },\n  \"maps\": [\n");
	for (i = 0; i < g_map_record_count && pos + 512 < capacity; i++)
	{
		struct firefight_stored_map_entry const *e = &g_map_records[i];
		if (!e->valid || !e->map_key[0])
			continue;

		pos += (size_t)snprintf(
			buf + pos,
			capacity - pos,
			"    {\n"
			"      \"map\": \"%s\",\n"
			"      \"best_score\": %ld,\n"
			"      \"best_set\": %d,\n"
			"      \"best_round\": %d,\n"
			"      \"best_wave\": %d,\n"
			"      \"best_seconds\": %ld,\n"
			"      \"best_difficulty\": %d,\n"
			"      \"best_skulls\": %d,\n"
			"      \"best_medals\": %ld\n"
			"    }%s\n",
			e->map_key,
			e->record.best_score,
			(int)e->record.best_set,
			(int)e->record.best_round,
			(int)e->record.best_wave,
			e->record.best_seconds,
			(int)e->record.best_difficulty,
			(int)e->record.best_skulls,
			e->record.best_medals,
			(i + 1 < g_map_record_count) ? "," : "");
	}
	pos += (size_t)snprintf(buf + pos, capacity - pos, "  ],\n");
	{
		char fcode[16];
		char pin_json[64];
		size_t pj = 0;
		boolean first_pin = TRUE;
		short pk;
		firefight_stats_get_friend_code(profile_index, fcode, sizeof(fcode));
		pin_json[pj++] = '[';
		for (pk = 0; pk < 4 && pj + 12 < sizeof(pin_json); pk++)
		{
			if (g_pinned_achievements[pk] >= 0 && g_pinned_achievements[pk] < HALO_ACHIEVEMENT_COUNT)
			{
				pj += (size_t)snprintf(pin_json + pj, sizeof(pin_json) - pj, "%s%d",
					first_pin ? "" : ",", (int)g_pinned_achievements[pk]);
				first_pin = FALSE;
			}
		}
		pin_json[pj++] = ']';
		pin_json[pj] = '\0';
		pos += (size_t)snprintf(buf + pos, capacity - pos,
			"  \"country_code_idx\": %d,\n"
			"  \"friend_code\": \"%s\",\n"
			"  \"pinned_achievements\": %s,\n"
			"  \"weapon_kills\": [%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld],\n",
			(int)g_country_code_idx, fcode,
			pin_json,
			g_career_stats.weapon_kills[0], g_career_stats.weapon_kills[1],
			g_career_stats.weapon_kills[2], g_career_stats.weapon_kills[3],
			g_career_stats.weapon_kills[4], g_career_stats.weapon_kills[5],
			g_career_stats.weapon_kills[6], g_career_stats.weapon_kills[7],
			g_career_stats.weapon_kills[8], g_career_stats.weapon_kills[9]);
	}
	pos = faber_armor_append_json(NULL, buf, pos, capacity);
	pos = faber_events_append_telemetry_json(buf, pos, capacity);
	pos += (size_t)snprintf(buf + pos, capacity - pos, "  \"camp_missions\": [");
	for (i = 0; i < FIREFIGHT_CAMPAIGN_MISSION_COUNT && pos + 160 < capacity; i++)
	{
		struct firefight_campaign_mission_rec rec;
		firefight_stats_get_campaign_mission(profile_index, i, &rec);
		pos += (size_t)snprintf(buf + pos, capacity - pos,
			"%s{\"best_diff\":%d,\"best_score\":%ld,\"best_seconds\":%ld,\"skulls\":%d,\"laso\":%d,\"coop\":%d}",
			(i > 0) ? "," : "", (int)rec.best_difficulty, rec.best_score, rec.best_seconds,
			(int)rec.skulls_found, rec.laso_cleared ? 1 : 0, rec.coop_cleared ? 1 : 0);
	}
	pos += (size_t)snprintf(buf + pos, capacity - pos, "],\n  \"gametypes\": {\n");
	for (i = 0; i < FIREFIGHT_MP_GAMETYPE_COUNT && pos + 260 < capacity; i++)
	{
		struct firefight_gametype_stats const *gs = &g_gametype_stats[i];
		pos += (size_t)snprintf(
			buf + pos,
			capacity - pos,
			"    \"%s\": {\"matches\":%ld,\"wins\":%ld,\"play_seconds\":%ld,\"obj_primary\":%ld,\"obj_secondary\":%ld,\"sprees\":%ld,\"kills\":%ld,\"deaths\":%ld,\"assists\":%ld,\"score\":%ld,\"modified_matches\":%ld}%s\n",
			s_mp_gametype_keys[i],
			gs->matches, gs->wins, gs->play_seconds, gs->obj_primary, gs->obj_secondary, gs->sprees,
			gs->kills, gs->deaths, gs->assists, gs->score, gs->modified_matches,
			(i + 1 < FIREFIGHT_MP_GAMETYPE_COUNT) ? "," : "");
	}
	pos += (size_t)snprintf(
		buf + pos,
		capacity - pos,
		"  },\n"
		"  \"custom_social\": {\"matches\":%ld,\"wins\":%ld,\"play_seconds\":%ld,\"kills\":%ld,\"deaths\":%ld,\"assists\":%ld,\"score\":%ld},\n",
		g_custom_social_stats.matches, g_custom_social_stats.wins, g_custom_social_stats.play_seconds,
		g_custom_social_stats.kills, g_custom_social_stats.deaths, g_custom_social_stats.assists, g_custom_social_stats.score);

	/* Serialize today's 12 Daily and this week's 12 Weekly challenges */
	{
		short cat, k;
		boolean first_d = TRUE, first_w = TRUE;
		check_and_rotate_challenge_periods();
		pos += (size_t)snprintf(
			buf + pos,
			capacity - pos,
			"  \"challenges\": {\n"
			"    \"day_id\": %ld,\n"
			"    \"week_id\": %ld,\n"
			"    \"total_completed\": %ld,\n"
			"    \"daily\": [",
			g_challenge_day_id,
			g_challenge_week_id,
			g_total_challenges_completed);
		for (cat = 0; cat < FIREFIGHT_CHALLENGE_CATEGORY_COUNT; cat++)
		{
			short d_idx[CHALLENGES_PER_BUCKET];
			short dc = select_active_challenge_indices(cat, _ff_challenge_period_daily, d_idx, CHALLENGES_PER_BUCKET);
			for (k = 0; k < dc && pos + 320 < capacity; k++)
			{
				short cid = d_idx[k];
				struct challenge_template_def const *def = &s_challenge_pool[cid];
				long prog = MIN(g_daily_progress[cid], def->target);
				int done = (is_challenge_done_bit(_ff_challenge_period_daily, cid) || prog >= def->target) ? 1 : 0;
				char etitle[96], edesc[192];
				json_escape_stats_str(def->title, etitle, sizeof(etitle));
				json_escape_stats_str(def->description, edesc, sizeof(edesc));
				pos += (size_t)snprintf(
					buf + pos, capacity - pos,
					"%s{\"id\":%d,\"cat\":%d,\"title\":\"%s\",\"desc\":\"%s\",\"progress\":%ld,\"target\":%ld,\"xp\":%ld,\"done\":%d}",
					first_d ? "" : ",", (int)cid, (int)cat, etitle, edesc, prog, def->target, def->xp_reward, done);
				first_d = FALSE;
			}
		}
		pos += (size_t)snprintf(buf + pos, capacity - pos, "],\n    \"weekly\": [");
		for (cat = 0; cat < FIREFIGHT_CHALLENGE_CATEGORY_COUNT; cat++)
		{
			short w_idx[CHALLENGES_PER_BUCKET];
			short wc = select_active_challenge_indices(cat, _ff_challenge_period_weekly, w_idx, CHALLENGES_PER_BUCKET);
			for (k = 0; k < wc && pos + 320 < capacity; k++)
			{
				short cid = w_idx[k];
				struct challenge_template_def const *def = &s_challenge_pool[cid];
				long prog = MIN(g_weekly_progress[cid], def->target);
				int done = (is_challenge_done_bit(_ff_challenge_period_weekly, cid) || prog >= def->target) ? 1 : 0;
				char etitle[96], edesc[192];
				json_escape_stats_str(def->title, etitle, sizeof(etitle));
				json_escape_stats_str(def->description, edesc, sizeof(edesc));
				pos += (size_t)snprintf(
					buf + pos, capacity - pos,
					"%s{\"id\":%d,\"cat\":%d,\"title\":\"%s\",\"desc\":\"%s\",\"progress\":%ld,\"target\":%ld,\"xp\":%ld,\"done\":%d}",
					first_w ? "" : ",", (int)cid, (int)cat, etitle, edesc, prog, def->target, def->xp_reward, done);
				first_w = FALSE;
			}
		}
		pos += (size_t)snprintf(buf + pos, capacity - pos, "]\n  },\n");
	}

	if (session->has_attestation && session->att_match_id[0] && pos + 256 < capacity)
	{
		pos += (size_t)snprintf(
			buf + pos,
			capacity - pos,
			"  \"match_attestation\": {\"match_id\":\"%s\",\"map\":\"%s\",\"player_count\":%d,\"won\":%d,\"kills\":%ld,\"deaths\":%ld,\"score\":%ld,\"is_host\":%d},\n",
			session->att_match_id,
			session->map_name[0] ? session->map_name : "unknown",
			(int)session->att_player_count,
			(int)session->att_won,
			session->att_kills,
			session->att_deaths,
			session->att_score,
			session->att_is_host ? 1 : 0);
	}

	pos += (size_t)snprintf(buf + pos, capacity - pos, "  \"recent_matches\": [");
	for (i = 0; i < g_recent_match_count && pos + 320 < capacity; i++)
	{
		struct firefight_recent_match const *rm = &g_recent_matches[i];
		char evname[64], emod[192];
		json_escape_stats_str(rm->variant_name, evname, sizeof(evname));
		json_escape_stats_str(rm->mod_tags, emod, sizeof(emod));
		pos += (size_t)snprintf(buf + pos, capacity - pos,
			"%s{\"mode\":\"%s\",\"map\":\"%s\",\"won\":%d,\"kills\":%d,\"deaths\":%d,\"assists\":%d,\"score\":%ld,\"ts\":%ld,\"gametype\":\"%s\",\"modified\":%d,\"variant_name\":\"%s\",\"mod_tags\":\"%s\"}",
			(i > 0) ? "," : "", rm->mode_name, rm->map_name, rm->won ? 1 : 0,
			(int)rm->kills, (int)rm->deaths, (int)rm->assists, rm->score, rm->timestamp_utc,
			rm->gametype_key, rm->modified ? 1 : 0, evname, emod);
	}
	snprintf(buf + pos, capacity - pos, "]\n}\n");
	return buf;
}

static DWORD WINAPI stats_telemetry_thread_proc(LPVOID parameter)
{
	struct firefight_telemetry_post_job *job = (struct firefight_telemetry_post_job *)parameter;
	char response[512];
	char error[160];

	if (!job)
		return 0;

	if (job->url[0] && strncmp(job->url, "https://", 8) == 0 && job->url[8] != '\0' &&
		job->json_payload && job->json_payload[0])
	{
		response[0] = '\0';
		error[0] = '\0';
		update_request(
			"POST",
			job->url,
			job->headers[0] ? job->headers : "Content-Type: application/json; charset=utf-8\r\n",
			job->json_payload,
			response,
			sizeof(response),
			error,
			sizeof(error));
	}

	free(job->json_payload);
	free(job);
	return 0;
}

static void dispatch_telemetry_post_async(
	long profile_index,
	struct firefight_telemetry_session const *session)
{
	const char *api_url = get_stats_telemetry_url();
	struct firefight_telemetry_post_job *job;
	char *payload;
	HANDLE thread_handle;

	if (!session || !config_boolean("stats.web_sync"))
		return;

	/* Standalone offline-first: only transmit telemetry via FaberOnlineLite.dll when signed in. */
	if (!fl_loader_is_hub_managed())
	{
		if (!fl_loader_is_ready() || !fl_loader_is_signed_in())
			return;
		payload = serialize_telemetry_json_payload(profile_index, session);
		if (!payload)
			return;
		fl_loader_submit_stats(payload);
		free(payload);
		return;
	}

	if (!api_url || !api_url[0])
		return;

	payload = serialize_telemetry_json_payload(profile_index, session);
	if (!payload)
		return;

	job = (struct firefight_telemetry_post_job *)malloc(sizeof(*job));
	if (!job)
	{
		free(payload);
		return;
	}
	csmemset(job, 0, sizeof(*job));

	snprintf(job->url, sizeof(job->url), "%s", api_url);
	if (!firefight_stats_build_signed_headers("/api/stats", payload, job->headers, sizeof(job->headers)))
		snprintf(job->headers, sizeof(job->headers), "Content-Type: application/json; charset=utf-8\r\n");
	job->json_payload = payload;

	thread_handle = CreateThread(NULL, 0, stats_telemetry_thread_proc, job, 0, NULL);
	if (thread_handle)
	{
		CloseHandle(thread_handle);
	}
	else
	{
		free(job->json_payload);
		free(job);
	}
}

boolean firefight_stats_open_web_profile(
	long profile_index,
	char *out_status,
	size_t status_size)
{
	char url[512];
	char profile_name_raw[64];
	char profile_name_encoded[192];
	const char *web_base = config_string("stats.web_url");
	struct firefight_telemetry_session sync_session;
	size_t i, out_pos = 0;

	if (!web_base || !web_base[0])
		web_base = "https://halostats.cc";

	profile_index = get_active_profile_index(profile_index);
	load_profile_records(profile_index);
	get_active_player_name_utf8(profile_index, profile_name_raw, sizeof(profile_name_raw));

	csmemset(&sync_session, 0, sizeof(sync_session));
	snprintf(sync_session.category, sizeof(sync_session.category), "firefight");
	snprintf(sync_session.player_name, sizeof(sync_session.player_name), "%s", profile_name_raw);
	snprintf(sync_session.map_name, sizeof(sync_session.map_name), "%s",
		(g_map_record_count > 0 && g_map_records[0].valid) ? g_map_records[0].map_key : "bloodgulch");
	sync_session.difficulty = (g_map_record_count > 0 && g_map_records[0].valid) ?
		g_map_records[0].record.best_difficulty : 2;
	sync_session.score = g_career_stats.total_score;
	sync_session.kills = g_career_stats.total_kills;
	sync_session.deaths = g_career_stats.total_deaths;
	sync_session.sets_completed = g_career_stats.total_sets_completed;
	sync_session.rounds_completed = g_career_stats.total_sets_completed * FIREFIGHT_ROUNDS_PER_SET;
	sync_session.waves_completed = g_career_stats.total_waves_cleared;
	sync_session.generators_defended = 0;
	sync_session.duration_seconds = g_career_stats.total_seconds;
	sync_session.skulls_unlocked_count = count_unlocked_skulls();
	dispatch_telemetry_post_async(profile_index, &sync_session);

	for (i = 0; profile_name_raw[i] != '\0' && out_pos + 4 < sizeof(profile_name_encoded); i++)
	{
		unsigned char c = (unsigned char)profile_name_raw[i];
		if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
			c == '-' || c == '_' || c == '.' || c == '~')
		{
			profile_name_encoded[out_pos++] = (char)c;
		}
		else
		{
			snprintf(&profile_name_encoded[out_pos], 4, "%%%02X", (unsigned int)c);
			out_pos += 3;
		}
	}
	profile_name_encoded[out_pos] = '\0';

	if (web_base && web_base[0])
	{
		const char *sep = strchr(web_base, '?') ? "&" : "?";
		snprintf(
			url,
			sizeof(url),
			"%s%stab=firefight&player=%s",
			web_base,
			sep,
			profile_name_encoded[0] ? profile_name_encoded : g_player_id);
		faber_guide_open_url(url, _faber_guide_tab_profile);
		if (out_status && status_size > 0)
			snprintf(out_status, status_size, "OPENED HALOSTATS.CC (%s)", profile_name_raw);
		return TRUE;
	}

	if (out_status && status_size > 0)
		snprintf(out_status, status_size, "SYNCED TO HALOSTATS.CC");
	return TRUE;
}

boolean firefight_stats_copy_player_id(
	long profile_index,
	char *out_status,
	size_t status_size)
{
	profile_index = get_active_profile_index(profile_index);
	load_profile_records(profile_index);

	platform_clipboard_set(g_player_id);
	if (out_status && status_size > 0)
		snprintf(out_status, status_size, "COPIED ID: %s", g_player_id);
	return TRUE;
}

static boolean g_session_stats_recorded = FALSE;
static long s_session_score_reported_to_challenges = 0;

void firefight_stats_on_map_initialize(void)
{
	g_session_stats_recorded = FALSE;
	s_session_score_reported_to_challenges = 0;
	g_terminal_command_used_in_session = FALSE;
	csmemset(s_session_player_medals, 0, sizeof(s_session_player_medals));
	csmemset(s_session_player_medal_counts, 0, sizeof(s_session_player_medal_counts));
	load_profile_records(NONE);
	s_session_start_xp = g_career_stats.career_xp;
	s_session_combat_xp = 0;
	s_session_medal_xp = 0;
	s_session_bonus_xp = 0;
}

void firefight_stats_record_medal(long player_index, short medal_index)
{
	boolean is_multiplayer = (game_in_progress() && game_engine_running() && !firefight_active());
	struct player_datum const *player = (player_index != NONE) ? player_try_and_get(player_index) : NULL;
	short abs_idx = (player_index != NONE) ? (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index) : 0;

	if (medal_index < 0 || medal_index >= 38)
		return;

	if (abs_idx >= 0 && abs_idx < HALO_PORT_MAXIMUM_NETWORK_PLAYERS)
	{
		s_session_player_medals[abs_idx]++;
		if (s_session_player_medal_counts[abs_idx][medal_index] < 30000)
			s_session_player_medal_counts[abs_idx][medal_index]++;
	}

	if (player_index != NONE && (!player || player->local_player_index == NONE))
		return;

	load_profile_records(NONE);
	if (is_multiplayer)
		g_career_stats.mp_medal_counts[medal_index]++;
	else
		g_career_stats.medal_counts[medal_index]++;

	s_session_medal_xp += 100L;
	firefight_stats_add_xp(100, NULL);
	advance_challenge_metric(_ff_challenge_cat_multiplayer, _chal_metric_medals, 1);
	g_profile_records_dirty = TRUE;
}

long firefight_stats_get_session_medals(long player_index)
{
	short abs_idx = (player_index != NONE) ? (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index) : 0;
	if (abs_idx >= 0 && abs_idx < HALO_PORT_MAXIMUM_NETWORK_PLAYERS)
		return s_session_player_medals[abs_idx];
	return 0;
}

short firefight_stats_get_player_top_medals(
	long player_index,
	short *out_medal_ids,
	short *out_counts,
	short max_medals)
{
	short abs_idx = (player_index != NONE) ? (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index) : 0;
	boolean used[38];
	short found = 0;
	short slot, m;

	if (!out_medal_ids || !out_counts || max_medals <= 0)
		return 0;
	if (abs_idx < 0 || abs_idx >= HALO_PORT_MAXIMUM_NETWORK_PLAYERS)
		return 0;

	csmemset(used, 0, sizeof(used));
	for (slot = 0; slot < max_medals && slot < 38; slot++)
	{
		short best_m = NONE;
		short best_count = 0;
		for (m = 0; m < 38; m++)
		{
			if (!used[m] && s_session_player_medal_counts[abs_idx][m] > best_count)
			{
				best_count = s_session_player_medal_counts[abs_idx][m];
				best_m = m;
			}
		}
		if (best_m == NONE || best_count <= 0)
			break;
		used[best_m] = TRUE;
		out_medal_ids[found] = best_m;
		out_counts[found] = best_count;
		found++;
	}
	return found;
}

void firefight_stats_get_emblem(long profile_index, struct firefight_emblem_info *out_emblem)
{
	if (!out_emblem)
		return;
	load_profile_records(profile_index);
	*out_emblem = g_profile_emblem;
}

void firefight_stats_set_emblem(long profile_index, struct firefight_emblem_info const *emblem)
{
	struct firefight_telemetry_session sync_session;

	if (!emblem)
		return;
	load_profile_records(profile_index);
	g_profile_emblem.foreground = (short)PIN(emblem->foreground, 0, FIREFIGHT_EMBLEM_FOREGROUND_COUNT - 1);
	g_profile_emblem.background = (short)PIN(emblem->background, 0, FIREFIGHT_EMBLEM_BACKGROUND_COUNT - 1);
	g_profile_emblem.secondary_layer = emblem->secondary_layer ? TRUE : FALSE;
	g_profile_emblem.primary_color = (short)PIN(emblem->primary_color, 0, FIREFIGHT_EMBLEM_COLOR_COUNT - 1);
	g_profile_emblem.secondary_color = (short)PIN(emblem->secondary_color, 0, FIREFIGHT_EMBLEM_COLOR_COUNT - 1);
	g_profile_emblem.background_color = (short)PIN(emblem->background_color, 0, FIREFIGHT_EMBLEM_COLOR_COUNT - 1);
	g_profile_emblem.nameplate = (short)PIN(emblem->nameplate, 0, FIREFIGHT_NAMEPLATE_MAX_ID);
	save_profile_records(profile_index);
	fill_sync_telemetry_session(profile_index, "auto_sync", &sync_session);
	dispatch_telemetry_post_async(profile_index, &sync_session);
}

short firefight_stats_classify_mastery_weapon(char const *tag_name)
{
	if (!tag_name || !tag_name[0])
		return NONE;
	if (ff_str_contains_ci(tag_name, "grenade") ||
		ff_str_contains_ci(tag_name, "frag") ||
		ff_str_contains_ci(tag_name, "warthog") ||
		ff_str_contains_ci(tag_name, "scorpion") ||
		ff_str_contains_ci(tag_name, "banshee") ||
		ff_str_contains_ci(tag_name, "ghost") ||
		ff_str_contains_ci(tag_name, "vehicle") ||
		ff_str_contains_ci(tag_name, "falling") ||
		ff_str_contains_ci(tag_name, "melee"))
	{
		return NONE;
	}
	if (ff_str_contains_ci(tag_name, "plasma_pistol") || ff_str_contains_ci(tag_name, "plasma pistol"))
		return 5;
	if (ff_str_contains_ci(tag_name, "pistol") || ff_str_contains_ci(tag_name, "magnum"))
		return 0;
	if (ff_str_contains_ci(tag_name, "assault_rifle") || ff_str_contains_ci(tag_name, "assault rifle") || ff_str_contains_ci(tag_name, "ma5"))
		return 1;
	if (ff_str_contains_ci(tag_name, "shotgun") || ff_str_contains_ci(tag_name, "m90"))
		return 2;
	if (ff_str_contains_ci(tag_name, "sniper"))
		return 3;
	if (ff_str_contains_ci(tag_name, "rocket") || ff_str_contains_ci(tag_name, "spnkr"))
		return 4;
	if (ff_str_contains_ci(tag_name, "plasma_cannon") || ff_str_contains_ci(tag_name, "plasma cannon") ||
		ff_str_contains_ci(tag_name, "fuel_rod") || ff_str_contains_ci(tag_name, "fuel rod"))
	{
		return 9;
	}
	if (ff_str_contains_ci(tag_name, "plasma_rifle") || ff_str_contains_ci(tag_name, "plasma rifle"))
		return 6;
	if (ff_str_contains_ci(tag_name, "needler") || ff_str_contains_ci(tag_name, "needle"))
		return 7;
	if (ff_str_contains_ci(tag_name, "flamethrower") || ff_str_contains_ci(tag_name, "flame"))
		return 8;
	return NONE;
}

void firefight_stats_record_weapon_kill(
	long killing_player_index,
	long killer_object_index,
	long damage_definition_index)
{
	struct player_datum const *player;
	char const *dmg_name;
	short w = NONE;
	long count;
	short t;

	if (killing_player_index == NONE)
		return;
	player = player_try_and_get(killing_player_index);
	if (!player || player->local_player_index != 0)
		return;

	dmg_name = (damage_definition_index != NONE) ? tag_get_name(damage_definition_index) : NULL;
	if (dmg_name)
	{
		if (ff_str_contains_ci(dmg_name, "grenade") ||
			ff_str_contains_ci(dmg_name, "frag") ||
			ff_str_contains_ci(dmg_name, "vehicle") ||
			ff_str_contains_ci(dmg_name, "warthog") ||
			ff_str_contains_ci(dmg_name, "scorpion") ||
			ff_str_contains_ci(dmg_name, "banshee") ||
			ff_str_contains_ci(dmg_name, "ghost") ||
			ff_str_contains_ci(dmg_name, "falling") ||
			ff_str_contains_ci(dmg_name, "melee"))
		{
			return;
		}
		w = firefight_stats_classify_mastery_weapon(dmg_name);
	}

	if (w == NONE)
	{
		long unit_idx = (player->unit_index != NONE) ? player->unit_index : killer_object_index;
		struct unit_datum *unit = (unit_idx != NONE) ? unit_try_and_get(unit_idx) : NULL;
		if (unit && unit->unit.current_weapon_index >= 0 &&
			unit->unit.current_weapon_index < MAXIMUM_WEAPONS_PER_UNIT)
		{
			long weap_obj = unit->unit.weapon_object_indices[unit->unit.current_weapon_index];
			struct object_datum *wobj = (weap_obj != NONE) ? object_try_and_get(weap_obj) : NULL;
			if (wobj && wobj->definition_index != NONE)
				w = firefight_stats_classify_mastery_weapon(tag_get_name(wobj->definition_index));
		}
	}

	if (w < 0 || w >= FIREFIGHT_MASTERY_WEAPON_COUNT)
		return;

	load_profile_records(NONE);
	count = ++g_career_stats.weapon_kills[w];
	g_profile_records_dirty = TRUE;

	for (t = 0; t < 4; t++)
	{
		if (count == s_mastery_kill_targets[t])
		{
			static char const *const s_tier_names[4] = { "BRONZE", "SILVER", "GOLD", "PLATINUM" };
			char msg[96];
			snprintf(msg, sizeof(msg), "NAMEPLATE UNLOCKED: %s %s!",
				s_tier_names[t], s_mastery_weapon_names[w]);
			print_hud_notice_to_all_local_players(msg);
			save_profile_records(NONE);
			return;
		}
	}
	if ((count % 10L) == 0L || !game_in_progress())
		save_profile_records(NONE);
}

long firefight_stats_get_career_level(long profile_index)
{
	struct firefight_mcc_rank_info rk;
	firefight_stats_get_mcc_rank(profile_index, &rk);
	return (long)(MAX(1, (int)rk.tour_number) - 1) * 30L + (long)PIN((int)rk.rank_in_tour, 1, 30);
}

static short count_unlocked_skull_achievements(void)
{
	short cnt = 0;
	short i;
	for (i = 0; i < 10; i++)
	{
		if (is_ach_bit_set((short)(_ach_skull_iron + i)))
			cnt++;
	}
	return cnt;
}

static boolean all_achievements_unlocked(void)
{
	short i;
	for (i = 0; i < HALO_ACHIEVEMENT_COUNT; i++)
	{
		if (!is_ach_bit_set(i))
			return FALSE;
	}
	return TRUE;
}

static boolean all_ff_map_sets_unlocked(void)
{
	short i;
	for (i = 0; i < 10; i++)
	{
		if (!is_ach_bit_set((short)(_ach_ff_a10 + i)))
			return FALSE;
	}
	return TRUE;
}

boolean firefight_stats_emblem_fg_unlocked(
	long profile_index,
	short fg_id,
	char *out_req,
	size_t req_sz,
	long *out_cur,
	long *out_target)
{
	boolean ok = TRUE;
	long cur = 1, tgt = 1;
	char req[64] = "HALO 3 CLASSIC";

	(void)profile_index;

	if (fg_id < 0 || fg_id >= FIREFIGHT_EMBLEM_FOREGROUND_COUNT)
	{
		ok = FALSE;
		cur = 0;
		snprintf(req, sizeof(req), "UNKNOWN");
	}
	else if (fg_id < FIREFIGHT_EMBLEM_HALO4_START)
	{
		ok = TRUE;
		snprintf(req, sizeof(req), "HALO 3 CLASSIC");
	}
	else if (fg_id < FIREFIGHT_EMBLEM_S2_START)
	{
		ok = TRUE;
		snprintf(req, sizeof(req), "HALO 4 CLASSIC");
	}
	else
	{
		ok = TRUE;
		snprintf(req, sizeof(req), "SEASON 2");
	}

	if (out_req && req_sz > 0) snprintf(out_req, req_sz, "%s", req);
	if (out_cur) *out_cur = cur;
	if (out_target) *out_target = tgt;
	return ok;
}

boolean firefight_stats_emblem_bg_unlocked(
	long profile_index,
	short bg_id,
	char *out_req,
	size_t req_sz,
	long *out_cur,
	long *out_target)
{
	static long const s_bg_levels[6] = { 10, 20, 35, 50, 65, 85 };
	long lvl;
	boolean ok = TRUE;
	long cur = 1, tgt = 1;
	char req[64] = "STARTER";

	load_profile_records(profile_index);
	lvl = firefight_stats_get_career_level(profile_index);

	if (bg_id < 0 || bg_id >= FIREFIGHT_EMBLEM_BACKGROUND_COUNT)
	{
		ok = FALSE;
		snprintf(req, sizeof(req), "UNKNOWN");
	}
	else if (bg_id < 8)
	{
		ok = TRUE;
		snprintf(req, sizeof(req), "STARTER");
	}
	else if (bg_id < 14)
	{
		tgt = s_bg_levels[bg_id - 8];
		cur = MIN(lvl, tgt);
		ok = (lvl >= tgt);
		snprintf(req, sizeof(req), "CAREER LEVEL %ld", tgt);
	}
	else if (bg_id == 14)
	{
		ok = is_ach_bit_set(_ach_camp_complete);
		cur = ok ? 1 : 0; tgt = 1;
		snprintf(req, sizeof(req), "ACH: FINISH CAMPAIGN");
	}
	else
	{
		ok = (is_ach_bit_set(_ach_camp_legendary) || is_ach_bit_set(_ach_ff_first_set));
		cur = ok ? 1 : 0; tgt = 1;
		snprintf(req, sizeof(req), "ACH: LEGENDARY OR FF SET");
	}

	if (out_req && req_sz > 0) snprintf(out_req, req_sz, "%s", req);
	if (out_cur) *out_cur = cur;
	if (out_target) *out_target = tgt;
	return ok;
}

boolean firefight_stats_nameplate_is_animated(short np_id)
{
	if (np_id >= 10 && np_id <= 15)
		return TRUE;
	if (np_id >= 16 && np_id < FIREFIGHT_NAMEPLATE_EVENT_START)
		return (((np_id - 16) % 4) == 3); /* Platinum Weapon Mastery tier */
	if (np_id >= FIREFIGHT_NAMEPLATE_EVENT_START && np_id < FIREFIGHT_NAMEPLATE_FLAG_START)
		return TRUE; /* Limited-Time Seasonal Event animated banners */
	return FALSE;
}

boolean firefight_stats_nameplate_unlocked(
	long profile_index,
	short np_id,
	char *out_req,
	size_t req_sz,
	long *out_cur,
	long *out_target)
{
	long lvl;
	boolean ok = FALSE;
	long cur = 0, tgt = 1;
	char req[64] = "LOCKED";

	load_profile_records(profile_index);
	lvl = firefight_stats_get_career_level(profile_index);

	if (np_id == 0 || np_id == 1)
	{
		ok = TRUE; cur = 1; tgt = 1;
		snprintf(req, sizeof(req), "STARTER");
	}
	else if (np_id == 2 || np_id == 3 || np_id == 4 || np_id == 5 || np_id == 6 || np_id == 13)
	{
		static long const s_lvl_map[6] = { 10, 20, 35, 50, 75, 150 };
		int li = (np_id == 13) ? 5 : (np_id - 2);
		tgt = s_lvl_map[li];
		cur = MIN(lvl, tgt);
		ok = (lvl >= tgt);
		snprintf(req, sizeof(req), "CAREER LEVEL %ld", tgt);
	}
	else if (np_id == 7)
	{
		ok = is_ach_bit_set(_ach_ff_first_set);
		cur = ok ? 1 : 0; tgt = 1;
		snprintf(req, sizeof(req), "ACH: FF 1ST SET");
	}
	else if (np_id == 8)
	{
		ok = is_ach_bit_set(_ach_lvl_legendary);
		cur = ok ? 1 : 0; tgt = 1;
		snprintf(req, sizeof(req), "ACH: ANY LVL LEGENDARY");
	}
	else if (np_id == 9)
	{
		ok = is_ach_bit_set(_ach_camp_complete);
		cur = ok ? 1 : 0; tgt = 1;
		snprintf(req, sizeof(req), "ACH: FINISH CAMPAIGN");
	}
	else if (np_id == 10)
	{
		ok = is_ach_bit_set(_ach_camp_legendary);
		cur = ok ? 1 : 0; tgt = 1;
		snprintf(req, sizeof(req), "ACH: CAMPAIGN LEGENDARY");
	}
	else if (np_id == 11)
	{
		short cnt = 0, i;
		for (i = 0; i < 10; i++)
		{
			if (is_ach_bit_set((short)(_ach_ff_a10 + i)))
				cnt++;
		}
		ok = all_ff_map_sets_unlocked();
		cur = cnt; tgt = 10;
		snprintf(req, sizeof(req), "ACH: ALL 10 FF SETS");
	}
	else if (np_id == 12)
	{
		short cnt = count_unlocked_skull_achievements();
		if (is_ach_bit_set(_ach_skull_elite_hunter))
			cnt++;
		ok = (cnt >= 11);
		cur = cnt; tgt = 11;
		snprintf(req, sizeof(req), "ACH: ALL SKULLS + ELITE");
	}
	else if (np_id == 14)
	{
		short ach_cnt = 0;
		compute_unlocked_achievement_score(&ach_cnt);
		ok = all_achievements_unlocked();
		cur = ach_cnt; tgt = HALO_ACHIEVEMENT_COUNT;
		snprintf(req, sizeof(req), "ACH: ALL %d ACHIEVEMENTS", (int)HALO_ACHIEVEMENT_COUNT);
	}
	else if (np_id == 15)
	{
		short plat_cnt = 0, w;
		for (w = 0; w < FIREFIGHT_MASTERY_WEAPON_COUNT; w++)
		{
			if (g_career_stats.weapon_kills[w] >= 500L)
				plat_cnt++;
		}
		ok = (lvl >= 301L || plat_cnt >= FIREFIGHT_MASTERY_WEAPON_COUNT);
		cur = ok ? 10L : (long)plat_cnt;
		tgt = 10L;
		snprintf(req, sizeof(req), "TOUR 11 OR 10 PLATINUM");
	}
	else if (np_id >= 16 && np_id < FIREFIGHT_NAMEPLATE_EVENT_START)
	{
		short w = (short)((np_id - 16) / 4);
		short t = (short)((np_id - 16) % 4);
		long kills = g_career_stats.weapon_kills[w];
		tgt = s_mastery_kill_targets[t];
		cur = MIN(kills, tgt);
		ok = (kills >= tgt);
		snprintf(req, sizeof(req), "%s (%ld/%ld)", s_mastery_weapon_names[w], cur, tgt);
	}
	else if (np_id >= FIREFIGHT_NAMEPLATE_EVENT_START && np_id < FIREFIGHT_NAMEPLATE_FLAG_START)
	{
		ok = faber_events_is_nameplate_unlocked(np_id, req, sizeof(req), &cur, &tgt);
	}
	else if (np_id >= FIREFIGHT_NAMEPLATE_FLAG_START && np_id < FIREFIGHT_NAMEPLATE_COUNT)
	{
		ok = TRUE;
		cur = 1;
		tgt = 1;
		snprintf(req, sizeof(req), "FREE / ALWAYS UNLOCKED");
	}

	if (out_req && req_sz > 0) snprintf(out_req, req_sz, "%s", req);
	if (out_cur) *out_cur = cur;
	if (out_target) *out_target = tgt;
	return ok;
}

void firefight_stats_nameplate_unlock_details(
	short np_id,
	char *out_cat,
	size_t cat_sz,
	char *out_desc,
	size_t desc_sz)
{
	char const *cat = "CORE";
	char desc[224];

	desc[0] = '\0';
	if (np_id == 0)
	{
		cat = "CORE";
		snprintf(desc, sizeof(desc),
			"Starter nameplate unlocked for all Spartans. Features the UNSC Pillar of Autumn hull crest.");
	}
	else if (np_id == 1)
	{
		cat = "CORE";
		snprintf(desc, sizeof(desc),
			"Starter nameplate unlocked for all Spartans. Commemorates ODST ringfall onto Installation 04.");
	}
	else if (np_id >= 2 && np_id <= 6)
	{
		static long const s_lvl_core[5] = { 10, 20, 35, 50, 75 };
		cat = "CORE";
		snprintf(desc, sizeof(desc),
			"Reach Career Level %ld by earning XP in Campaign, Firefight, and Multiplayer matches.",
			s_lvl_core[np_id - 2]);
	}
	else if (np_id == 7)
	{
		cat = "CORE";
		snprintf(desc, sizeof(desc),
			"Complete 1 full Firefight Set on any map to unlock the FF: 1st Set achievement and this banner.");
	}
	else if (np_id == 8)
	{
		cat = "CORE";
		snprintf(desc, sizeof(desc),
			"Complete any Campaign mission on Legendary difficulty to earn the LVL: Legendary achievement.");
	}
	else if (np_id == 9)
	{
		cat = "CORE";
		snprintf(desc, sizeof(desc),
			"Complete all 10 Halo: Combat Evolved Campaign missions on any difficulty (Finish Campaign).");
	}
	else if (np_id == 10)
	{
		cat = "PRESTIGE";
		snprintf(desc, sizeof(desc),
			"Complete all 10 Halo: CE Campaign missions on Legendary difficulty. Features animated shield FX.");
	}
	else if (np_id == 11)
	{
		cat = "PRESTIGE";
		snprintf(desc, sizeof(desc),
			"Complete at least 1 Firefight Set on all 10 Halo: CE maps. Animated Firefight Legend banner.");
	}
	else if (np_id == 12)
	{
		cat = "PRESTIGE";
		snprintf(desc, sizeof(desc),
			"Find all 10 hidden Legendary map skulls and slay a Skull-Carrier Elite. Animated Skullmaster banner.");
	}
	else if (np_id == 13)
	{
		cat = "PRESTIGE";
		snprintf(desc, sizeof(desc),
			"Reach Career Level 150 (Master Class) across all modes to earn this animated gold-trimmed banner.");
	}
	else if (np_id == 14)
	{
		cat = "PRESTIGE";
		snprintf(desc, sizeof(desc),
			"Unlock all %d Faber Edition achievements to claim the animated Slipspace Prestige nameplate.",
			(int)HALO_ACHIEVEMENT_COUNT);
	}
	else if (np_id == 15)
	{
		cat = "PRESTIGE";
		snprintf(desc, sizeof(desc),
			"Reach Tour 11 (Career Level 301) or unlock Platinum Mastery (500 kills) with all 10 weapons. Animated.");
	}
	else if (np_id >= 16 && np_id < FIREFIGHT_NAMEPLATE_EVENT_START)
	{
		static char const *const s_tier_names[4] = { "Bronze", "Silver", "Gold", "Platinum" };
		short w = (short)((np_id - 16) / 4);
		short t = (short)((np_id - 16) % 4);
		cat = "WEAPONS";
		snprintf(desc, sizeof(desc),
			"Eliminate %ld enemies using the %s in Campaign, Firefight, or Multiplayer for %s Mastery%s.",
			s_mastery_kill_targets[t],
			s_mastery_weapon_names[w],
			s_tier_names[t],
			(t == 3) ? " (Animated)" : "");
	}
	else if (np_id >= FIREFIGHT_NAMEPLATE_EVENT_START && np_id < FIREFIGHT_NAMEPLATE_FLAG_START)
	{
		struct faber_live_event ev;
		cat = "EVENTS";
		if (faber_events_find_by_nameplate(np_id, &ev))
		{
			snprintf(desc, sizeof(desc), "%s [%s | %s -> %s]",
				ev.description,
				ev.currently_active ? "ACTIVE NOW" : "OFF-SEASON",
				ev.start_utc, ev.end_utc);
		}
		else
		{
			snprintf(desc, sizeof(desc), "Limited-time Seasonal Event Nameplate synced via HaloStats.cc.");
		}
	}
	else if (np_id >= FIREFIGHT_NAMEPLATE_FLAG_START && np_id < FIREFIGHT_NAMEPLATE_COUNT)
	{
		short cidx = (short)(np_id - FIREFIGHT_NAMEPLATE_FLAG_START);
		cat = "FLAGS";
		snprintf(desc, sizeof(desc),
			"Free %s Country Flag nameplate. Unlocked immediately for all players.",
			firefight_stats_country_name_str(cidx));
	}
	else
	{
		snprintf(desc, sizeof(desc), "Custom UNSC Service Nameplate.");
	}

	if (out_cat && cat_sz > 0) snprintf(out_cat, cat_sz, "%s", cat);
	if (out_desc && desc_sz > 0) snprintf(out_desc, desc_sz, "%s", desc);
}

boolean firefight_stats_get_next_weapon_mastery(
	long profile_index,
	char *out_label,
	size_t lbl_sz,
	long *out_cur,
	long *out_target)
{
	short best_w = 0;
	short best_t = 0;
	long best_rem = 1000000L;
	long best_cur = 0;
	long best_tgt = 50;
	short w, t;
	boolean found = FALSE;

	load_profile_records(profile_index);
	for (w = 0; w < FIREFIGHT_MASTERY_WEAPON_COUNT; w++)
	{
		long kills = g_career_stats.weapon_kills[w];
		for (t = 0; t < 4; t++)
		{
			long tgt = s_mastery_kill_targets[t];
			if (kills < tgt)
			{
				long rem = tgt - kills;
				if (!found || rem < best_rem)
				{
					found = TRUE;
					best_rem = rem;
					best_w = w;
					best_t = t;
					best_cur = kills;
					best_tgt = tgt;
				}
				break;
			}
		}
	}

	if (found)
	{
		static char const *const s_tier_names[4] = { "BRONZE", "SILVER", "GOLD", "PLATINUM" };
		if (out_label && lbl_sz > 0)
			snprintf(out_label, lbl_sz, "%s %s", s_tier_names[best_t], s_mastery_weapon_names[best_w]);
		if (out_cur) *out_cur = best_cur;
		if (out_target) *out_target = best_tgt;
		return TRUE;
	}

	if (out_label && lbl_sz > 0)
		snprintf(out_label, lbl_sz, "ALL 40 WEAPON CARDS MASTERED");
	if (out_cur) *out_cur = 500;
	if (out_target) *out_target = 500;
	return FALSE;
}

static void append_mod_tag(char *out_tags, size_t tags_sz, char const *tag)
{
	size_t cur_len;
	size_t tag_len;
	if (!out_tags || tags_sz == 0 || !tag || !tag[0])
		return;
	cur_len = strlen(out_tags);
	tag_len = strlen(tag);
	if (cur_len == 0)
	{
		snprintf(out_tags, tags_sz, "%s", tag);
	}
	else if (cur_len + 1 + tag_len < tags_sz)
	{
		snprintf(out_tags + cur_len, tags_sz - cur_len, ",%s", tag);
	}
}

static short classify_mp_gametype_and_mods(
	char *out_variant_name,
	size_t name_sz,
	boolean *out_modified,
	char *out_mod_tags,
	size_t tags_sz)
{
	struct game_variant_options const *opts = game_variant_options_get();
	short mode = game_modes_variant_mode(&global_variant, opts);
	short gt_idx = _ff_mp_gt_slayer;
	boolean modified = FALSE;
	char name_buf[48];
	char clean_name[48];
	size_t npos = 0;
	short i;

	if (out_variant_name && name_sz > 0)
		out_variant_name[0] = '\0';
	if (out_mod_tags && tags_sz > 0)
		out_mod_tags[0] = '\0';

	if (mode == _game_mode_swat)
		gt_idx = _ff_mp_gt_swat;
	else if (mode == _game_mode_infection)
		gt_idx = _ff_mp_gt_infection;
	else if (mode == _game_mode_gun_game)
		gt_idx = _ff_mp_gt_gun_game;
	else
	{
		switch (global_variant.game_engine_index)
		{
		case game_engine_ctf:
			gt_idx = _ff_mp_gt_ctf;
			break;
		case game_engine_oddball:
			gt_idx = _ff_mp_gt_oddball;
			break;
		case game_engine_king:
			gt_idx = _ff_mp_gt_koth;
			break;
		case game_engine_race:
			gt_idx = _ff_mp_gt_race;
			break;
		case game_engine_slayer:
		default:
			gt_idx = _ff_mp_gt_slayer;
			break;
		}
	}

	csmemset(name_buf, 0, sizeof(name_buf));
	for (i = 0; i < 12 && global_variant.human_readable_game_description[i] != 0 && npos + 1 < sizeof(name_buf); i++)
	{
		wchar_t wc = global_variant.human_readable_game_description[i];
		if (wc >= 32 && wc <= 126)
			name_buf[npos++] = (char)wc;
		else
			name_buf[npos++] = ' ';
	}
	name_buf[npos] = '\0';
	sanitize_colon_field(name_buf, clean_name, sizeof(clean_name));
	if (out_variant_name && name_sz > 0)
		snprintf(out_variant_name, name_sz, "%s", clean_name[0] ? clean_name : s_mp_gametype_keys[gt_idx]);

	if (TEST_FLAG(global_variant.universal_variant.flags, _game_variant_infinite_grenades_bit))
	{
		modified = TRUE;
		append_mod_tag(out_mod_tags, tags_sz, "Inf Nades");
	}
	if (TEST_FLAG(global_variant.universal_variant.flags, _game_variant_no_shields_bit) && mode != _game_mode_swat)
	{
		modified = TRUE;
		append_mod_tag(out_mod_tags, tags_sz, "No Shields");
	}
	if (TEST_FLAG(global_variant.universal_variant.flags, _game_variant_always_invisible_bit))
	{
		modified = TRUE;
		append_mod_tag(out_mod_tags, tags_sz, "Active Camo");
	}
	if (global_variant.universal_variant.health < 0.99f || global_variant.universal_variant.health > 1.01f)
	{
		char hp_tag[24];
		modified = TRUE;
		snprintf(hp_tag, sizeof(hp_tag), "%d%% HP", (int)(global_variant.universal_variant.health * 100.0f + 0.5f));
		append_mod_tag(out_mod_tags, tags_sz, hp_tag);
	}
	if (global_variant.universal_variant.lives > 0)
	{
		modified = TRUE;
		append_mod_tag(out_mod_tags, tags_sz, "Limited Lives");
	}
	if (opts)
	{
		if (opts->loadout == _loadout_custom)
		{
			modified = TRUE;
			append_mod_tag(out_mod_tags, tags_sz, "Custom Loadout");
		}
		if (opts->no_map_weapons)
		{
			modified = TRUE;
			append_mod_tag(out_mod_tags, tags_sz, "No Map Weapons");
		}
		if (opts->hardcore)
		{
			modified = TRUE;
			append_mod_tag(out_mod_tags, tags_sz, "Hardcore");
		}
		if (opts->friendly_fire == _friendly_fire_off && global_variant.universal_variant.teams)
		{
			modified = TRUE;
			append_mod_tag(out_mod_tags, tags_sz, "FF Off");
		}
		if (opts->radar_players == _radar_players_none && !opts->hardcore && mode != _game_mode_swat)
		{
			modified = TRUE;
			append_mod_tag(out_mod_tags, tags_sz, "No Radar");
		}
	}
	if (g_forge_session_enabled)
	{
		modified = TRUE;
		append_mod_tag(out_mod_tags, tags_sz, "Forge Session");
	}

	if (out_modified)
		*out_modified = modified;
	return gt_idx;
}

static uint32_t fnv1a_step_u32(uint32_t h, uint32_t v)
{
	h ^= (v & 0xFFu);
	h *= 16777619u;
	h ^= ((v >> 8) & 0xFFu);
	h *= 16777619u;
	return h;
}

static void build_ranked_match_id(
	char const *map_key,
	short gt_idx,
	long total_players,
	char *out_id,
	size_t id_sz)
{
	uint32_t meta_h = 0x811C9DC5u;
	uint32_t roster_sum = 0;
	struct data_iterator iterator;
	struct player_datum *p;
	long bucket = (long)(time(NULL) / 300);
	size_t i;

	if (!out_id || id_sz == 0)
		return;
	for (i = 0; map_key && map_key[i]; i++)
	{
		meta_h ^= (uint8_t)map_key[i];
		meta_h *= 16777619u;
	}
	meta_h = fnv1a_step_u32(meta_h, (uint32_t)(gt_idx + 1));
	meta_h = fnv1a_step_u32(meta_h, (uint32_t)total_players);
	meta_h ^= (uint32_t)bucket;
	meta_h *= 16777619u;

	if (player_data)
	{
		data_iterator_new(&iterator, player_data);
		while ((p = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
		{
			uint32_t ph = 0x811C9DC5u;
			short c;
			for (c = 0; c < 12 && p->name[c] != 0; c++)
				ph = fnv1a_step_u32(ph, (uint32_t)p->name[c]);
			roster_sum += ph;
		}
	}
	snprintf(out_id, id_sz, "rnk_%08lx_%08lx", (unsigned long)meta_h, (unsigned long)roster_sum);
}

void firefight_stats_record_campaign_mission_end(
	char const *map_name,
	long score,
	long kills,
	long deaths,
	long seconds,
	short difficulty,
	short skulls,
	long medals)
{
	char const *raw_map = (map_name && map_name[0]) ? map_name :
		((global_scenario_index != NONE) ? tag_get_name(global_scenario_index) : "campaign");
	char key[32];
	struct firefight_stored_map_entry *target_entry = NULL;
	struct firefight_telemetry_session session;
	short i;

	if (firefight_active() || g_session_stats_recorded)
		return;
	g_session_stats_recorded = TRUE;

	load_profile_records(NONE);
	if (session_is_tainted_for_competitive())
		return;
	normalize_map_key(raw_map, key, sizeof(key));

	g_career_stats.total_matches++;
	g_career_stats.total_kills += MAX(0L, kills);
	g_career_stats.total_deaths += MAX(0L, deaths);
	g_career_stats.total_score += MAX(0L, score);
	g_career_stats.total_seconds += MAX(0L, seconds);

	/* Award MCC Career XP for completing a Campaign mission + score bonus */
	firefight_stats_add_xp(
		2500L + (long)MAX(0, difficulty) * 1500L + MAX(0L, score / 10L),
		"Campaign Mission Complete");
	advance_challenge_metric(_ff_challenge_cat_campaign, _chal_metric_completions, 1);
	if (difficulty >= 2)
		advance_challenge_metric(_ff_challenge_cat_campaign, _chal_metric_heroic_clear, 1);
	if (difficulty >= 3)
		advance_challenge_metric(_ff_challenge_cat_campaign, _chal_metric_legendary_clear, 1);
	if (score > 0)
		advance_challenge_metric(_ff_challenge_cat_campaign, _chal_metric_score, score);

	for (i = 0; i < g_map_record_count; i++)
	{
		if (strcmp(g_map_records[i].map_key, key) == 0)
		{
			target_entry = &g_map_records[i];
			break;
		}
	}

	if (!target_entry && g_map_record_count < MAX_TRACKED_MAPS)
	{
		target_entry = &g_map_records[g_map_record_count++];
		csmemset(target_entry, 0, sizeof(*target_entry));
		strncpy(target_entry->map_key, key, sizeof(target_entry->map_key) - 1);
	}

	if (target_entry)
	{
		struct firefight_map_record *rec = &target_entry->record;
		if (!target_entry->valid || score > rec->best_score)
		{
			rec->best_score = score;
			rec->best_difficulty = difficulty;
			rec->best_skulls = skulls;
		}
		else if (difficulty > rec->best_difficulty && difficulty <= 3)
		{
			rec->best_difficulty = difficulty;
		}
		if (!target_entry->valid || (seconds > 0 && (rec->best_seconds <= 0 || seconds < rec->best_seconds)))
		{
			rec->best_seconds = seconds;
		}
		if (!target_entry->valid || medals > rec->best_round)
		{
			rec->best_round = (short)MIN(32767L, MAX(0L, medals));
		}
		target_entry->valid = TRUE;
	}

	{
		short camp_idx = camp_map_index_from_key(key);
		if (camp_idx != NONE)
		{
			struct firefight_campaign_mission_rec *cm = &g_camp_missions[camp_idx];
			if (difficulty > cm->best_difficulty)
				cm->best_difficulty = difficulty;
			if (score > cm->best_score)
				cm->best_score = score;
			if (seconds > 0 && (cm->best_seconds <= 0 || seconds < cm->best_seconds))
				cm->best_seconds = seconds;
			set_ach_bit_internal((short)(_ach_camp_a10 + camp_idx), TRUE);
			if (difficulty >= 1)
				set_ach_bit_internal(_ach_lvl_normal, TRUE);
			if (difficulty >= 2)
				set_ach_bit_internal(_ach_lvl_heroic, TRUE);
			if (difficulty >= 3)
				set_ach_bit_internal(_ach_lvl_legendary, TRUE);
		}
		record_recent_match_entry(key, "Campaign", TRUE, (short)MIN(32000L, kills), (short)MIN(32000L, deaths), 0, score);
		faber_events_notify_progress("matches", 1);
		sync_retroactive_achievements(TRUE);
	}

	save_profile_records(NONE);

	csmemset(&session, 0, sizeof(session));
	snprintf(session.category, sizeof(session.category), "campaign");
	get_active_player_name_utf8(NONE, session.player_name, sizeof(session.player_name));
	snprintf(session.map_name, sizeof(session.map_name), "%s", key);
	session.difficulty = difficulty;
	session.score = MAX(0L, score);
	session.kills = MAX(0L, kills);
	session.deaths = MAX(0L, deaths);
	session.sets_completed = 0;
	session.rounds_completed = 1;
	session.waves_completed = 0;
	session.generators_defended = 0;
	session.duration_seconds = MAX(0L, seconds);
	session.skulls_unlocked_count = count_unlocked_skulls();
	dispatch_telemetry_post_async(NONE, &session);
}

void firefight_stats_record_match_end(char const *map_name)
{
	char const *raw_map = (map_name && map_name[0]) ? map_name :
		((global_scenario_index != NONE) ? tag_get_name(global_scenario_index) : "map");
	char key[32];
	long session_score = MAX(ff_state.team_score, campaign_score_team_points());
	long session_seconds = MAX(0L, ff_state.session_elapsed_ticks / TICKS_PER_SECOND);
	short active_skulls = 0;
	long total_kills = 0;
	long total_boss_kills = 0;
	long total_deaths = 0;
	long total_assists = 0;
	long best_spree = 0;
	long local_medals = 0;
	long waves_cleared = 0;
	long sets_this_match = 0;
	long rounds_this_match = 0;
	struct firefight_stored_map_entry *target_entry = NULL;
	struct firefight_telemetry_session session;
	short i;
	short lp;

	if (g_session_stats_recorded)
		return;
	g_session_stats_recorded = TRUE;

	load_profile_records(NONE);
	if (session_is_tainted_for_competitive())
		return;

	for (i = 0; i < NUMBER_OF_SKULLS; i++)
	{
		if (skull_active(i))
			active_skulls++;
	}

	for (lp = 0; lp < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS; lp++)
	{
		long p_idx = local_player_get_player_index(lp);
		if (p_idx != NONE)
		{
			short abs_idx = (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(p_idx);
			if (abs_idx >= 0 && abs_idx < HALO_PORT_MAXIMUM_NETWORK_PLAYERS)
			{
				total_kills += ff_state.player_stats[abs_idx].kills;
				total_boss_kills += ff_state.player_stats[abs_idx].boss_kills;
				total_deaths += ff_state.player_stats[abs_idx].deaths;
				total_assists += ff_state.player_stats[abs_idx].assists;
				local_medals += s_session_player_medals[abs_idx];
				if (ff_state.player_stats[abs_idx].best_spree > best_spree)
					best_spree = ff_state.player_stats[abs_idx].best_spree;
			}
		}
	}

	if (total_kills == 0)
	{
		short lp;
		long camp_deaths = 0;
		for (lp = 0; lp < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS; lp++)
		{
			long p_idx = local_player_get_player_index(lp);
			if (p_idx != NONE)
			{
				total_kills += MAX(0L, campaign_score_player_kills(p_idx));
				camp_deaths += MAX(0L, campaign_score_player_deaths(p_idx));
			}
		}
		if (total_deaths == 0)
			total_deaths = camp_deaths;
	}

	waves_cleared = MAX(0, (ff_state.current_set - 1) * (FIREFIGHT_ROUNDS_PER_SET * FIREFIGHT_WAVES_PER_ROUND) +
		(ff_state.current_round - 1) * FIREFIGHT_WAVES_PER_ROUND +
		MAX(0, ff_state.current_wave - 1)) + (ff_state.match_won ? 1 : 0);
	sets_this_match = MAX(0, ff_state.current_set - 1) + (ff_state.match_won ? 1 : 0);
	rounds_this_match = MAX(0, (ff_state.current_set - 1) * FIREFIGHT_ROUNDS_PER_SET +
		MAX(0, ff_state.current_round - 1)) + (ff_state.match_won ? 1 : 0);

	{
		static long const s_kill_milestones[] = { 100, 250, 500, 1000, 2500 };
		static long const s_set_milestones[] = { 1, 3, 5, 10, 15, 20 };
		long prev_kills = g_career_stats.total_kills;
		long prev_sets = g_career_stats.total_sets_completed;
		short m;

		g_career_stats.total_matches++;
		g_career_stats.total_kills += total_kills;
		g_career_stats.total_boss_kills += total_boss_kills;
		g_career_stats.total_deaths += total_deaths;
		g_career_stats.total_assists += total_assists;
		if (best_spree > g_career_stats.best_kill_spree)
			g_career_stats.best_kill_spree = best_spree;
		g_career_stats.total_sets_completed += sets_this_match;
		g_career_stats.total_waves_cleared += waves_cleared;
		g_career_stats.total_score += session_score;
		g_career_stats.total_seconds += session_seconds;
		g_career_stats.ff_matches++;
		g_career_stats.ff_kills += total_kills;
		g_career_stats.ff_deaths += total_deaths;
		g_career_stats.ff_assists += total_assists;
		g_career_stats.ff_seconds += session_seconds;

		firefight_stats_add_xp(
			500L + sets_this_match * 4000L + waves_cleared * 250L + total_kills * 25L + MAX(0L, session_score / 15L),
			"Firefight Match Complete");
		if (sets_this_match > 0)
			advance_challenge_metric(_ff_challenge_cat_firefight, _chal_metric_completions, sets_this_match);
		if (waves_cleared > 0)
			advance_challenge_metric(_ff_challenge_cat_firefight, _chal_metric_waves, waves_cleared);
		if (session_score > 0)
		{
			long remaining_score = MAX(0L, session_score - s_session_score_reported_to_challenges);
			if (remaining_score > 0)
				advance_challenge_metric(_ff_challenge_cat_firefight, _chal_metric_score, remaining_score);
		}

		for (m = 0; m < (short)NUMBEROF(s_set_milestones); m++)
		{
			if (prev_sets < s_set_milestones[m] && g_career_stats.total_sets_completed >= s_set_milestones[m])
			{
				char reason[48];
				snprintf(reason, sizeof(reason), "Firefight Set %ld milestone", s_set_milestones[m]);
				skulls_unlock_next_by_milestone(reason);
			}
		}
		for (m = 0; m < (short)NUMBEROF(s_kill_milestones); m++)
		{
			if (prev_kills < s_kill_milestones[m] && g_career_stats.total_kills >= s_kill_milestones[m])
			{
				char reason[48];
				snprintf(reason, sizeof(reason), "%ld Firefight kills", s_kill_milestones[m]);
				skulls_unlock_next_by_milestone(reason);
			}
		}
	}

	normalize_map_key(raw_map, key, sizeof(key));
	for (i = 0; i < g_map_record_count; i++)
	{
		if (strcmp(g_map_records[i].map_key, key) == 0)
		{
			target_entry = &g_map_records[i];
			break;
		}
	}

	if (!target_entry && g_map_record_count < MAX_TRACKED_MAPS)
	{
		target_entry = &g_map_records[g_map_record_count++];
		csmemset(target_entry, 0, sizeof(*target_entry));
		strncpy(target_entry->map_key, key, sizeof(target_entry->map_key) - 1);
	}

	if (target_entry)
	{
		struct firefight_map_record *rec = &target_entry->record;
		if (!target_entry->valid || session_score > rec->best_score)
		{
			rec->best_score = session_score;
			rec->best_difficulty = global_variant.game_engine_variant.firefight.difficulty;
			rec->best_skulls = active_skulls;
		}
		if (!target_entry->valid ||
			ff_state.current_set > rec->best_set ||
			(ff_state.current_set == rec->best_set && ff_state.current_round > rec->best_round) ||
			(ff_state.current_set == rec->best_set && ff_state.current_round == rec->best_round && ff_state.current_wave > rec->best_wave))
		{
			rec->best_set = ff_state.current_set;
			rec->best_round = ff_state.current_round;
			rec->best_wave = ff_state.current_wave;
		}
		if (!target_entry->valid || session_seconds > rec->best_seconds)
		{
			rec->best_seconds = session_seconds;
		}
		if (!target_entry->valid || local_medals > rec->best_medals)
		{
			rec->best_medals = local_medals;
		}
		target_entry->valid = TRUE;
	}

	if (sets_this_match >= 1)
	{
		short camp_idx = camp_map_index_from_key(key);
		set_ach_bit_internal(_ach_ff_first_set, TRUE);
		if (camp_idx != NONE)
			set_ach_bit_internal((short)(_ach_ff_a10 + camp_idx), TRUE);
		faber_events_notify_progress("ff_sets", sets_this_match);
	}
	if (waves_cleared > 0)
	{
		byte wf = global_variant.game_engine_variant.firefight.wave_faction;
		if (wf == _firefight_faction_flood ||
			wf == _firefight_faction_covenant_flood ||
			wf == _firefight_faction_flood_sentinels ||
			wf == _firefight_faction_mixed ||
			ff_state.active_bonus_style == _ff_bonus_style_flood_frenzy)
		{
			faber_events_notify_progress("flood_waves", waves_cleared);
		}
	}
	faber_events_notify_progress("matches", 1);
	{
		long local_p0 = local_player_get_player_index(0);
		boolean did_win = (local_p0 != NONE) ? (game_engine_did_player_win(local_p0) != 0) : (ff_state.match_won != FALSE);
		record_recent_match_entry(key, "Firefight", did_win,
			(short)MIN(32000L, total_kills), (short)MIN(32000L, total_deaths),
			(short)MIN(32000L, total_assists), session_score);
	}

	save_profile_records(NONE);

	csmemset(&session, 0, sizeof(session));
	snprintf(session.category, sizeof(session.category), "firefight");
	get_active_player_name_utf8(NONE, session.player_name, sizeof(session.player_name));
	snprintf(session.map_name, sizeof(session.map_name), "%s", key);
	session.difficulty = (short)global_variant.game_engine_variant.firefight.difficulty;
	session.score = MAX(0L, session_score);
	session.kills = MAX(0L, total_kills);
	session.deaths = MAX(0L, total_deaths);
	session.sets_completed = MAX(0L, sets_this_match);
	session.rounds_completed = MAX(0L, rounds_this_match);
	session.waves_completed = MAX(0L, waves_cleared);
	session.generators_defended = MAX(0L, (long)ff_state.generators_alive);
	session.duration_seconds = MAX(0L, session_seconds);
	session.skulls_unlocked_count = count_unlocked_skulls();
	dispatch_telemetry_post_async(NONE, &session);
}

void firefight_stats_record_multiplayer_match_end(char const *map_name)
{
	char const *raw_map = (map_name && map_name[0]) ? map_name :
		((global_scenario_index != NONE) ? tag_get_name(global_scenario_index) : "multiplayer");
	char key[32];
	long session_seconds = MAX(0L, game_time_get() / TICKS_PER_SECOND);
	long local_kills = 0;
	long local_deaths = 0;
	long local_assists = 0;
	long local_score = 0;
	long obj_primary = 0;
	long obj_secondary = 0;
	long best_spree = 0;
	short local_player_idx;
	boolean is_ranked = config_boolean("network.ranked") != 0 ||
		multiplayer_gamemode_is_ranked() ||
		game_modes_variant_is_ranked(&global_variant, game_variant_options_get());
	struct firefight_telemetry_session session;
	short gt_idx = _ff_mp_gt_slayer;
	char variant_name[48];
	boolean is_modified = FALSE;
	boolean is_quarantined_custom = FALSE;
	char mod_tags[128];
	short outcome = NONE;
	long active_player_count = 0;
	long primary_player_index;

	if (firefight_active() || g_session_stats_recorded)
		return;
	g_session_stats_recorded = TRUE;

	load_profile_records(NONE);
	if (session_is_tainted_for_competitive())
		return;
	normalize_map_key(raw_map, key, sizeof(key));
	gt_idx = classify_mp_gametype_and_mods(variant_name, sizeof(variant_name), &is_modified, mod_tags, sizeof(mod_tags));
	is_quarantined_custom = (!is_ranked && (is_modified || gt_idx == _ff_mp_gt_infection || gt_idx == _ff_mp_gt_gun_game || g_forge_session_enabled != 0));

	if (player_data)
	{
		struct data_iterator iterator;
		struct player_datum *p;
		data_iterator_new(&iterator, player_data);
		while ((p = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
		{
			if (!p->quit_out_of_game)
				active_player_count++;
		}
	}

	for (local_player_idx = 0; local_player_idx < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS; local_player_idx++)
	{
		long player_index = local_player_get_player_index(local_player_idx);
		struct player_datum *player = (player_index != NONE) ? player_try_and_get(player_index) : NULL;
		if (!player)
			continue;

		local_kills += MAX(0, (int)player->statistics.kills[0]);
		local_deaths += MAX(0, (int)player->statistics.deaths);
		local_assists += MAX(0, (int)player->statistics.assists[0]);
		if (player->statistics.kills_in_a_row > best_spree)
			best_spree = player->statistics.kills_in_a_row;
		if (gt_idx == _ff_mp_gt_ctf)
		{
			obj_primary += MAX(0, (int)player->statistics.multiplayer_statistics.ctf_statistics.flag_scores);
			obj_secondary += MAX(0, (int)player->statistics.multiplayer_statistics.ctf_statistics.flag_returns);
		}
		else if (gt_idx == _ff_mp_gt_oddball)
		{
			obj_primary += MAX(0L, (long)player->statistics.multiplayer_statistics.oddball_statistics.time_with_the_ball / TICKS_PER_SECOND);
			obj_secondary += MAX(0, (int)player->statistics.multiplayer_statistics.oddball_statistics.ball_carrier_kills);
		}
		else if (gt_idx == _ff_mp_gt_koth)
		{
			obj_primary += MAX(0L, (long)player->statistics.multiplayer_statistics.king_statistics.time_on_hill / TICKS_PER_SECOND);
		}
		else if (gt_idx == _ff_mp_gt_race)
		{
			obj_primary += MAX(0, (int)player->statistics.multiplayer_statistics.race_statistics.laps);
		}
		local_score += MAX(0L, local_kills * 100L + obj_primary * 25L);
	}

	primary_player_index = local_player_get_player_index(0);
	if (primary_player_index != NONE)
	{
		if (!global_variant.universal_variant.teams && active_player_count >= 2)
		{
			struct game_engine_place place = game_engine_get_place(primary_player_index, _get_score_individual);
			long win_places = MAX(1L, active_player_count / 2L);

			if (TEST_FLAG(place.flags, _place_all_tied))
				outcome = NONE;
			else if (place.place < win_places)
				outcome = TRUE;
			else
				outcome = FALSE;
		}
		else
		{
			outcome = game_engine_did_player_win((short)primary_player_index);
		}
	}

	g_career_stats.total_matches++;
	g_career_stats.total_kills += local_kills;
	g_career_stats.total_deaths += local_deaths;
	g_career_stats.total_assists += local_assists;
	if (best_spree > g_career_stats.best_kill_spree)
		g_career_stats.best_kill_spree = best_spree;
	g_career_stats.total_score += local_score;
	g_career_stats.total_seconds += session_seconds;

	if (is_quarantined_custom)
	{
		g_custom_social_stats.matches++;
		if (outcome == TRUE)
			g_custom_social_stats.wins++;
		g_custom_social_stats.play_seconds += session_seconds;
		g_custom_social_stats.kills += local_kills;
		g_custom_social_stats.deaths += local_deaths;
		g_custom_social_stats.assists += local_assists;
		g_custom_social_stats.score += local_score;
		g_custom_social_stats.modified_matches++;
	}
	else if (gt_idx >= 0 && gt_idx < FIREFIGHT_MP_GAMETYPE_COUNT)
	{
		g_gametype_stats[gt_idx].matches++;
		if (outcome == TRUE)
			g_gametype_stats[gt_idx].wins++;
		g_gametype_stats[gt_idx].play_seconds += session_seconds;
		g_gametype_stats[gt_idx].obj_primary += obj_primary;
		g_gametype_stats[gt_idx].obj_secondary += obj_secondary;
		if (best_spree >= 5)
			g_gametype_stats[gt_idx].sprees++;
		g_gametype_stats[gt_idx].kills += local_kills;
		g_gametype_stats[gt_idx].deaths += local_deaths;
		g_gametype_stats[gt_idx].assists += local_assists;
		g_gametype_stats[gt_idx].score += local_score;
		if (is_modified)
			g_gametype_stats[gt_idx].modified_matches++;
	}

	firefight_stats_add_xp(
		1500L + local_kills * 100L + local_assists * 50L,
		"Multiplayer Match Complete");
	advance_challenge_metric(_ff_challenge_cat_multiplayer, _chal_metric_completions, 1);
	if (outcome == TRUE)
		advance_challenge_metric(_ff_challenge_cat_multiplayer, _chal_metric_mp_wins, 1);
	if (local_kills > 0)
		advance_challenge_metric(_ff_challenge_cat_multiplayer, _chal_metric_kills, local_kills);
	if (local_assists > 0)
		advance_challenge_metric(_ff_challenge_cat_multiplayer, _chal_metric_assists, local_assists);
	if (local_score > 0)
		advance_challenge_metric(_ff_challenge_cat_multiplayer, _chal_metric_score, local_score);
	if (!is_ranked)
		advance_challenge_metric(_ff_challenge_cat_multiplayer, _chal_metric_custom_or_social, 1);

	if (is_ranked)
	{
		g_career_stats.ranked_matches++;
		g_career_stats.ranked_kills += local_kills;
		g_career_stats.ranked_deaths += local_deaths;
		g_career_stats.ranked_assists += local_assists;
		g_career_stats.ranked_seconds += session_seconds;

		if (outcome == TRUE)
		{
			g_career_stats.ranked_wins++;
			g_career_stats.ranked_points = PIN(g_career_stats.ranked_points + 2L, 0L, 100L);
		}
		else if (outcome == FALSE)
		{
			g_career_stats.ranked_losses++;
			g_career_stats.ranked_points = PIN(g_career_stats.ranked_points - 2L, 0L, 100L);
		}
		else
		{
			g_career_stats.ranked_draws++;
		}
		g_career_stats.ranked_csr = g_career_stats.ranked_points;
	}
	else if (!is_quarantined_custom)
	{
		g_career_stats.mp_matches++;
		g_career_stats.mp_kills += local_kills;
		g_career_stats.mp_deaths += local_deaths;
		g_career_stats.mp_assists += local_assists;
		g_career_stats.mp_score += local_score;
		g_career_stats.mp_seconds += session_seconds;
	}

	faber_events_notify_progress("matches", 1);
	record_recent_match_entry_ext(
		key,
		is_ranked ? "Ranked MP" : (is_modified ? "Custom" : "Social MP"),
		s_mp_gametype_keys[gt_idx],
		variant_name,
		is_modified,
		mod_tags,
		is_ranked ? (outcome == TRUE) : (outcome != FALSE),
		(short)MIN(32000L, local_kills), (short)MIN(32000L, local_deaths),
		(short)MIN(32000L, local_assists), local_score);

	save_profile_records(NONE);

	csmemset(&session, 0, sizeof(session));
	snprintf(
		session.category,
		sizeof(session.category),
		"%s",
		is_ranked ? "ranked" : "multiplayer");
	get_active_player_name_utf8(NONE, session.player_name, sizeof(session.player_name));
	snprintf(session.map_name, sizeof(session.map_name), "%s", key);
	session.difficulty = 1;
	session.score = local_score;
	session.kills = local_kills;
	session.deaths = local_deaths;
	session.sets_completed = 0;
	session.rounds_completed = 1;
	session.waves_completed = 0;
	session.generators_defended = 0;
	session.duration_seconds = session_seconds;
	session.skulls_unlocked_count = count_unlocked_skulls();
	if (is_ranked && active_player_count >= 2)
	{
		session.has_attestation = TRUE;
		build_ranked_match_id(key, gt_idx, active_player_count, session.att_match_id, sizeof(session.att_match_id));
		session.att_player_count = (short)MIN(16L, active_player_count);
		session.att_won = (outcome == TRUE) ? 1 : ((outcome == FALSE) ? 0 : 2);
		session.att_kills = local_kills;
		session.att_deaths = local_deaths;
		session.att_score = local_score;
		session.att_is_host = (global_network_game_server_get() != NULL);
	}
	dispatch_telemetry_post_async(NONE, &session);
}

void firefight_stats_on_map_dispose(void)
{
	struct scenario *scen;
	char const *map_name;

	if (g_session_stats_recorded || global_scenario_index == NONE)
	{
		if (g_profile_records_dirty)
			save_profile_records(NONE);
		return;
	}

	scen = global_scenario_try_and_get();
	if (!scen || scen->type == _scenario_type_main_menu)
	{
		if (g_profile_records_dirty)
			save_profile_records(NONE);
		return;
	}

	map_name = tag_get_name(global_scenario_index);
	if (firefight_active())
	{
		firefight_stats_record_match_end(map_name);
	}
	else if (game_engine_running() || scen->type == _scenario_type_multiplayer)
	{
		firefight_stats_record_multiplayer_match_end(map_name);
	}
	else if (scen->type == _scenario_type_solo)
	{
		/* Player ended/left a Campaign session before mission completion cutscene:
		   record session kills, deaths, score, time, and XP locally and sync to website */
		char key[32];
		long session_seconds = MAX(0L, game_time_get() / TICKS_PER_SECOND);
		long session_score = MAX(0L, campaign_score_team_points());
		long session_kills = 0;
		long session_deaths = 0;
		short lp;
		struct firefight_telemetry_session session;

		g_session_stats_recorded = TRUE;
		load_profile_records(NONE);
		if (session_is_tainted_for_competitive())
			return;
		normalize_map_key(map_name, key, sizeof(key));

		for (lp = 0; lp < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS; lp++)
		{
			long p_idx = local_player_get_player_index(lp);
			if (p_idx != NONE)
			{
				session_kills += MAX(0L, campaign_score_player_kills(p_idx));
				session_deaths += MAX(0L, campaign_score_player_deaths(p_idx));
			}
		}

		g_career_stats.total_matches++;
		g_career_stats.total_kills += session_kills;
		g_career_stats.total_deaths += session_deaths;
		g_career_stats.total_score += session_score;
		g_career_stats.total_seconds += session_seconds;

		firefight_stats_add_xp(
			250L + session_kills * 25L + MAX(0L, session_score / 10L),
			"Campaign Session Ended");
		if (session_score > 0)
			advance_challenge_metric(_ff_challenge_cat_campaign, _chal_metric_score, session_score);

		save_profile_records(NONE);

		csmemset(&session, 0, sizeof(session));
		snprintf(session.category, sizeof(session.category), "campaign");
		get_active_player_name_utf8(NONE, session.player_name, sizeof(session.player_name));
		snprintf(session.map_name, sizeof(session.map_name), "%s", key);
		session.difficulty = game_difficulty_level_get();
		session.score = session_score;
		session.kills = session_kills;
		session.deaths = session_deaths;
		session.sets_completed = 0;
		session.rounds_completed = 0;
		session.waves_completed = 0;
		session.generators_defended = 0;
		session.duration_seconds = session_seconds;
		session.skulls_unlocked_count = count_unlocked_skulls();
		dispatch_telemetry_post_async(NONE, &session);
	}
}

boolean firefight_stats_get_map_record(
	char const *map_name,
	long profile_index,
	struct firefight_map_record *out_record)
{
	char key[32];
	short i;

	if (!out_record)
		return FALSE;

	csmemset(out_record, 0, sizeof(*out_record));
	load_profile_records(profile_index);
	normalize_map_key(map_name, key, sizeof(key));

	for (i = 0; i < g_map_record_count; i++)
	{
		if (strcmp(g_map_records[i].map_key, key) == 0 && g_map_records[i].valid)
		{
			*out_record = g_map_records[i].record;
			return TRUE;
		}
	}

	return FALSE;
}

static void fill_sync_telemetry_session(long profile_index, char const *category, struct firefight_telemetry_session *out_session);

boolean firefight_stats_get_career(
	long profile_index,
	struct firefight_career_stats *out_career)
{
	static unsigned long last_auto_sync_ms = 0;
	unsigned long now_ms = system_milliseconds();

	if (!out_career)
		return FALSE;

	load_profile_records(profile_index);
	if (g_profile_records_dirty && !game_in_progress())
		save_profile_records(profile_index);
	*out_career = g_career_stats;

	if (last_auto_sync_ms == 0 || (now_ms - last_auto_sync_ms) > 30000UL)
	{
		struct firefight_telemetry_session sync_session;
		last_auto_sync_ms = now_ms ? now_ms : 1UL;
		fill_sync_telemetry_session(profile_index, "auto_sync", &sync_session);
		dispatch_telemetry_post_async(profile_index, &sync_session);
	}
	return g_career_loaded;
}

void firefight_stats_unlock_achievement(short ach_id)
{
	load_profile_records(NONE);
	if (set_ach_bit_internal(ach_id, TRUE))
	{
		struct firefight_telemetry_session sync_session;
		save_profile_records(NONE);
		if (config_boolean("stats.auto_export_json"))
			firefight_stats_export_json(NONE, NULL, 0);
		fill_sync_telemetry_session(NONE, "auto_sync", &sync_session);
		dispatch_telemetry_post_async(NONE, &sync_session);
	}
}

boolean firefight_stats_is_achievement_unlocked(long profile_index, short ach_id)
{
	load_profile_records(profile_index);
	return is_ach_bit_set(ach_id);
}

void firefight_stats_get_achievement_count(long profile_index, short *out_unlocked, short *out_total)
{
	short unlocked = 0;

	load_profile_records(profile_index);
	compute_unlocked_achievement_score(&unlocked);
	if (out_unlocked)
		*out_unlocked = unlocked;
	if (out_total)
		*out_total = HALO_ACHIEVEMENT_COUNT;
}

short firefight_stats_get_achievement_points(short ach_id)
{
	if (ach_id < 0 || ach_id >= HALO_ACHIEVEMENT_COUNT)
		return 0;
	return s_achievement_defs[ach_id].points;
}

void firefight_stats_get_achievement_score(long profile_index, short *out_score, short *out_max_score)
{
	short score;
	short max_score = 0;
	short i;

	load_profile_records(profile_index);
	score = compute_unlocked_achievement_score(NULL);
	for (i = 0; i < HALO_ACHIEVEMENT_COUNT; i++)
		max_score += s_achievement_defs[i].points;
	if (out_score)
		*out_score = score;
	if (out_max_score)
		*out_max_score = max_score;
}

boolean firefight_stats_get_achievement_info(
	short ach_id,
	char const **out_key,
	wchar_t const **out_title,
	wchar_t const **out_desc)
{
	if (ach_id < 0 || ach_id >= HALO_ACHIEVEMENT_COUNT)
		return FALSE;
	if (out_key)
		*out_key = s_achievement_defs[ach_id].key;
	if (out_title)
		*out_title = s_achievement_defs[ach_id].title;
	if (out_desc)
		*out_desc = s_achievement_defs[ach_id].desc;
	return TRUE;
}

void firefight_stats_notify_skull_claimed(int skull_enum_id, boolean from_elite_carrier)
{
	static int const s_map_skulls[10] =
	{
		_skull_iron, _skull_mythic, _skull_boom, _skull_bandanna, _skull_fog,
		_skull_famine, _skull_black_eye, _skull_eye_patch, _skull_recession, _skull_malfunction
	};
	boolean changed = FALSE;
	short i;

	if (firefight_active() || !global_scenario || global_scenario->type != _scenario_type_solo)
		return;

	load_profile_records(NONE);
	if (from_elite_carrier)
	{
		if (set_ach_bit_internal(_ach_skull_elite_hunter, TRUE))
			changed = TRUE;
	}
	if (skull_enum_id >= 0 && game_difficulty_level_get() == _game_difficulty_level_impossible)
	{
		for (i = 0; i < 10; i++)
		{
			if (s_map_skulls[i] == skull_enum_id)
			{
				if (set_ach_bit_internal((short)(_ach_skull_iron + i), TRUE))
					changed = TRUE;
			}
		}
	}
	if (changed)
	{
		struct firefight_telemetry_session sync_session;
		save_profile_records(NONE);
		if (config_boolean("stats.auto_export_json"))
			firefight_stats_export_json(NONE, NULL, 0);
		fill_sync_telemetry_session(NONE, "auto_sync", &sync_session);
		dispatch_telemetry_post_async(NONE, &sync_session);
	}
}

/* ---------- 6-Digit Device Link Code & Loopback Bridge (127.0.0.1:29917) */

#define GENESIS_LINK_LOOPBACK_PORT 29917

struct genesis_ipv4_sockaddr
{
	short sin_family;
	unsigned short sin_port;
	unsigned long sin_addr;
	char sin_zero[8];
};

static void fill_sync_telemetry_session(long profile_index, char const *category, struct firefight_telemetry_session *out_session)
{
	char profile_name_raw[64];

	csmemset(out_session, 0, sizeof(*out_session));
	profile_index = get_active_profile_index(profile_index);
	load_profile_records(profile_index);
	get_active_player_name_utf8(profile_index, profile_name_raw, sizeof(profile_name_raw));

	snprintf(out_session->category, sizeof(out_session->category), "%s", category ? category : "firefight");
	snprintf(out_session->player_name, sizeof(out_session->player_name), "%s", profile_name_raw);
	snprintf(out_session->map_name, sizeof(out_session->map_name), "%s",
		(g_map_record_count > 0 && g_map_records[0].valid) ? g_map_records[0].map_key : "bloodgulch");
	out_session->difficulty = (g_map_record_count > 0 && g_map_records[0].valid) ?
		g_map_records[0].record.best_difficulty : 2;
	out_session->score = g_career_stats.total_score;
	out_session->kills = g_career_stats.total_kills;
	out_session->deaths = g_career_stats.total_deaths;
	out_session->sets_completed = g_career_stats.total_sets_completed;
	out_session->rounds_completed = g_career_stats.total_sets_completed * FIREFIGHT_ROUNDS_PER_SET;
	out_session->waves_completed = g_career_stats.total_waves_cleared;
	out_session->generators_defended = 0;
	out_session->duration_seconds = g_career_stats.total_seconds;
	out_session->skulls_unlocked_count = count_unlocked_skulls();
}

boolean firefight_stats_generate_link_code(
	long profile_index,
	char *out_code,
	size_t code_size,
	char *out_status,
	size_t status_size)
{
	unsigned long seed;
	unsigned long now_ms;
	unsigned long unix_sec;
	unsigned long code_val;
	struct firefight_telemetry_session sync_session;

	profile_index = get_active_profile_index(profile_index);
	load_profile_records(profile_index);

	if (!fl_loader_is_hub_managed() && fl_loader_is_ready())
	{
		char lite_code[32] = "";
		char lite_err[128] = "";
		if (fl_loader_generate_device_code(lite_code, sizeof(lite_code), lite_err, sizeof(lite_err)) && lite_code[0])
		{
			snprintf(g_active_link_code, sizeof(g_active_link_code), "%s", lite_code);
			g_active_link_expiry_ms = system_milliseconds() + (15UL * 60UL * 1000UL);
			platform_clipboard_set(g_active_link_code);
			if (out_code && code_size > 0)
				snprintf(out_code, code_size, "%s", g_active_link_code);
			if (out_status && status_size > 0)
				snprintf(out_status, status_size, "LINK CODE: %s (COPIED)", g_active_link_code);
			return TRUE;
		}
	}

	now_ms = system_milliseconds();
	unix_sec = (unsigned long)time(NULL);
	seed = fnv1a_hash_step(2166136261UL, g_player_id, strlen(g_player_id));
	seed = fnv1a_hash_step(seed, g_stats_key, strlen(g_stats_key));
	seed ^= now_ms ^ (unix_sec * 2654435761UL);
	seed = fnv1a_hash_step(seed, &now_ms, sizeof(now_ms));

	code_val = 100000UL + (seed % 900000UL);
	snprintf(g_active_link_code, sizeof(g_active_link_code), "%06lu", code_val);
	g_active_link_expiry_ms = now_ms + (15UL * 60UL * 1000UL);

	fill_sync_telemetry_session(profile_index, "link_code", &sync_session);
	dispatch_telemetry_post_async(profile_index, &sync_session);

	platform_clipboard_set(g_active_link_code);

	if (out_code && code_size > 0)
		snprintf(out_code, code_size, "%s", g_active_link_code);
	if (out_status && status_size > 0)
		snprintf(out_status, status_size, "LINK CODE: %s (COPIED)", g_active_link_code);
	return TRUE;
}

boolean firefight_stats_poll_pending_link_popup(
	char *out_code,
	size_t code_size,
	char *out_device_id,
	size_t id_size)
{
	if (!g_pending_link_popup)
		return FALSE;

	g_pending_link_popup = FALSE;
	load_profile_records(NONE);
	if (!g_active_link_code[0] ||
		(g_active_link_expiry_ms != 0 && system_milliseconds() >= g_active_link_expiry_ms))
	{
		firefight_stats_generate_link_code(NONE, NULL, 0, NULL, 0);
	}
	if (out_code && code_size > 0)
		snprintf(out_code, code_size, "%s", g_active_link_code);
	if (out_device_id && id_size > 0)
		snprintf(out_device_id, id_size, "%s", g_player_id[0] ? g_player_id : "0000000000000000");
	return TRUE;
}

static void send_http_json_response(int client_sock, int status_code, char const *status_text, char const *json_body)
{
	char header[512];
	int body_len = json_body ? (int)strlen(json_body) : 0;
	int hdr_len = snprintf(
		header,
		sizeof(header),
		"HTTP/1.1 %d %s\r\n"
		"Access-Control-Allow-Origin: *\r\n"
		"Access-Control-Allow-Methods: GET, POST, OPTIONS\r\n"
		"Access-Control-Allow-Headers: Content-Type, Authorization\r\n"
		"Access-Control-Allow-Private-Network: true\r\n"
		"Content-Type: application/json; charset=utf-8\r\n"
		"Content-Length: %d\r\n"
		"Connection: close\r\n\r\n",
		status_code,
		status_text,
		body_len);
	if (hdr_len > 0)
		posix_socket_send(client_sock, header, hdr_len, 0);
	if (body_len > 0)
		posix_socket_send(client_sock, json_body, body_len, 0);
}

static DWORD WINAPI device_link_loopback_thread_proc(LPVOID parameter)
{
	int srv_sock;
	int reuse = 1;
	struct genesis_ipv4_sockaddr addr;

	(void)parameter;
	srv_sock = posix_socket(2 /* AF_INET */, 1 /* SOCK_STREAM */, 6 /* IPPROTO_TCP */);
	if (srv_sock < 0)
		return 0;

	posix_socket_setsockopt(srv_sock, 0xFFFF /* SOL_SOCKET */, 0x0004 /* SO_REUSEADDR */, &reuse, sizeof(reuse));
	csmemset(&addr, 0, sizeof(addr));
	addr.sin_family = 2; /* AF_INET */
	addr.sin_port = (unsigned short)((GENESIS_LINK_LOOPBACK_PORT >> 8) | ((GENESIS_LINK_LOOPBACK_PORT & 0xFF) << 8));
	addr.sin_addr = 0x0100007FUL; /* 127.0.0.1 in network byte order on little-endian */

	if (posix_socket_bind(srv_sock, &addr, sizeof(addr)) != 0 ||
		posix_socket_listen(srv_sock, 4) != 0)
	{
		posix_socket_close(srv_sock);
		return 0;
	}

	while (!s_loopback_stop)
	{
		struct genesis_ipv4_sockaddr cli_addr;
		int cli_len = sizeof(cli_addr);
		int cli_sock = posix_socket_accept(srv_sock, &cli_addr, &cli_len);
		char req[1024];
		int n;

		if (cli_sock < 0)
		{
			Sleep(100);
			continue;
		}

		n = posix_socket_recv(cli_sock, req, sizeof(req) - 1, 0);
		if (n > 0)
		{
			req[n] = '\0';
			if (strncmp(req, "OPTIONS ", 8) == 0)
			{
				send_http_json_response(cli_sock, 204, "No Content", "");
			}
			else if (strstr(req, "/trigger-code") != NULL)
			{
				char body[256];
				firefight_stats_generate_link_code(NONE, NULL, 0, NULL, 0);
				g_pending_link_popup = TRUE;
				snprintf(
					body,
					sizeof(body),
					"{\"ok\":true,\"device_id\":\"%s\"}",
					g_player_id[0] ? g_player_id : "0000000000000000");
				send_http_json_response(cli_sock, 200, "OK", body);
			}
			else if (strstr(req, "/verify-code") != NULL)
			{
				char const *code_param = strstr(req, "code=");
				char submitted_code[16] = "";
				size_t k = 0;

				if (code_param)
				{
					code_param += 5;
					while (code_param[k] >= '0' && code_param[k] <= '9' && k < 6)
					{
						submitted_code[k] = code_param[k];
						k++;
					}
					submitted_code[k] = '\0';
				}

				if (submitted_code[0] != '\0' &&
					g_active_link_code[0] != '\0' &&
					strcmp(submitted_code, g_active_link_code) == 0 &&
					(g_active_link_expiry_ms == 0 || system_milliseconds() < g_active_link_expiry_ms))
				{
					struct firefight_telemetry_session sync_session;
					char *payload;
					fill_sync_telemetry_session(NONE, "verified_link", &sync_session);
					payload = serialize_telemetry_json_payload(NONE, &sync_session);
					if (payload)
					{
						send_http_json_response(cli_sock, 200, "OK", payload);
						free(payload);
					}
					else
					{
						send_http_json_response(cli_sock, 500, "Error", "{\"ok\":false,\"error\":\"Serialization failed\"}");
					}
				}
				else
				{
					send_http_json_response(
						cli_sock,
						400,
						"Bad Request",
						"{\"ok\":false,\"error\":\"Invalid or expired 6-digit link code. Click Open Game & Get Code to generate a fresh code.\"}");
				}
			}
			else
			{
				struct firefight_telemetry_session sync_session;
				char *payload;
				load_profile_records(NONE);
				fill_sync_telemetry_session(NONE, "firefight", &sync_session);
				payload = serialize_telemetry_json_payload(NONE, &sync_session);
				if (payload)
				{
					send_http_json_response(cli_sock, 200, "OK", payload);
					free(payload);
				}
				else
				{
					char body[256];
					snprintf(
						body,
						sizeof(body),
						"{\"ok\":true,\"game\":\"OpenCE : Faber\",\"device_id\":\"%s\"}",
						g_player_id[0] ? g_player_id : "0000000000000000");
					send_http_json_response(cli_sock, 200, "OK", body);
				}
			}
		}
		posix_socket_close(cli_sock);
	}
	posix_socket_close(srv_sock);
	return 0;
}

static boolean notify_existing_instance_trigger_code(void)
{
	int sock;
	struct genesis_ipv4_sockaddr addr;
	char const *req = "GET /trigger-code HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: close\r\n\r\n";
	char resp[256];
	int n;

	sock = posix_socket(2 /* AF_INET */, 1 /* SOCK_STREAM */, 6 /* IPPROTO_TCP */);
	if (sock < 0)
		return FALSE;

	csmemset(&addr, 0, sizeof(addr));
	addr.sin_family = 2;
	addr.sin_port = (unsigned short)((GENESIS_LINK_LOOPBACK_PORT >> 8) | ((GENESIS_LINK_LOOPBACK_PORT & 0xFF) << 8));
	addr.sin_addr = 0x0100007FUL;

	if (posix_socket_connect(sock, &addr, sizeof(addr)) != 0)
	{
		posix_socket_close(sock);
		return FALSE;
	}

	posix_socket_send(sock, req, (int)strlen(req), 0);
	n = posix_socket_recv(sock, resp, sizeof(resp) - 1, 0);
	posix_socket_close(sock);
	return n > 0;
}

boolean firefight_stats_startup_check(void)
{
	char arg[256];
	int idx;
	boolean requested_link = FALSE;

	posix_register_url_scheme("opence-genesis", "OpenCE : Faber Account Link");
	posix_register_url_scheme("opence-faber", "OpenCE : Faber Account Link");

	for (idx = 1; posix_command_line_argument(idx, arg, sizeof(arg)); idx++)
	{
		if (strncmp(arg, "opence-genesis://", 17) == 0 ||
			strncmp(arg, "opence-faber://", 15) == 0 ||
			strcmp(arg, "--link-account") == 0 ||
			strncmp(arg, "halo://link", 11) == 0)
		{
			requested_link = TRUE;
			break;
		}
	}

	if (requested_link)
	{
		if (notify_existing_instance_trigger_code())
			return TRUE; /* Handed off to running instance; exit this launcher process */
		g_pending_link_popup = TRUE;
	}

	if (!g_loopback_server_started)
	{
		HANDLE th = CreateThread(NULL, 0, device_link_loopback_thread_proc, NULL, 0, NULL);
		if (th)
		{
			CloseHandle(th);
			g_loopback_server_started = TRUE;
		}
	}
	return FALSE;
}

void firefight_stats_add_xp(long xp_amount, char const *reason)
{
	struct firefight_mcc_rank_info before_rk, after_rk;

	if (xp_amount <= 0)
		return;
	load_profile_records(NONE);
	if (s_session_start_xp < 0)
		s_session_start_xp = g_career_stats.career_xp;
	if (reason && reason[0])
		s_session_bonus_xp += xp_amount;
	compute_mcc_rank_from_xp(g_career_stats.career_xp, &before_rk);
	g_career_stats.career_xp += xp_amount;
	compute_mcc_rank_from_xp(g_career_stats.career_xp, &after_rk);

	{
		long before_lvl = (long)(MAX(1, (int)before_rk.tour_number) - 1) * 30L + (long)PIN((int)before_rk.rank_in_tour, 1, 30);
		long after_lvl = (long)(MAX(1, (int)after_rk.tour_number) - 1) * 30L + (long)PIN((int)after_rk.rank_in_tour, 1, 30);
		check_announce_level_cosmetic_unlocks(before_lvl, after_lvl);
	}

	if (after_rk.tour_number > before_rk.tour_number)
	{
		char msg[96];
		snprintf(
			msg,
			sizeof(msg),
			"TOUR PROMOTION! %s - %s!",
			after_rk.tour_name,
			after_rk.rank_name);
		print_hud_notice_to_all_local_players(msg);
	}
	else if (after_rk.rank_in_tour > before_rk.rank_in_tour)
	{
		char msg[96];
		snprintf(
			msg,
			sizeof(msg),
			"RANK UP: %s (Rank %d - %s)",
			after_rk.rank_name,
			(int)after_rk.rank_in_tour,
			after_rk.tour_name);
		print_hud_notice_to_all_local_players(msg);
	}
	g_profile_records_dirty = TRUE;
	if (!game_in_progress())
		save_profile_records(NONE);
}

void firefight_stats_get_mcc_rank(long profile_index, struct firefight_mcc_rank_info *out_rank)
{
	if (!out_rank)
		return;
	load_profile_records(profile_index);
	compute_mcc_rank_from_xp(g_career_stats.career_xp, out_rank);
}

void firefight_stats_get_h3_ranked(long profile_index, struct firefight_h3_ranked_info *out_ranked)
{
	if (!out_ranked)
		return;
	load_profile_records(profile_index);
	compute_h3_ranked_from_points(
		g_career_stats.ranked_points,
		g_career_stats.ranked_wins,
		g_career_stats.ranked_losses,
		g_career_stats.ranked_draws,
		out_ranked);
}

void firefight_stats_get_postgame_xp_summary(
	struct firefight_postgame_xp_summary *out_summary)
{
	long start_xp;
	long end_xp;

	if (!out_summary)
		return;
	csmemset(out_summary, 0, sizeof(*out_summary));

	/* Ensure match-completion XP and stats are recorded as soon as PGCR renders */
	if (!g_session_stats_recorded && game_in_progress())
	{
		if (firefight_active())
			firefight_stats_record_match_end(NULL);
		else if (game_engine_running())
			firefight_stats_record_multiplayer_match_end(NULL);
	}

	load_profile_records(NONE);
	end_xp = MAX(0L, g_career_stats.career_xp);
	start_xp = (s_session_start_xp >= 0 && s_session_start_xp <= end_xp) ? s_session_start_xp : end_xp;

	out_summary->combat_xp = MAX(0L, s_session_combat_xp);
	out_summary->medal_xp = MAX(0L, s_session_medal_xp);
	out_summary->match_bonus_xp = MAX(0L, s_session_bonus_xp);
	out_summary->total_gained_xp = MAX(0L, end_xp - start_xp);
	if (out_summary->total_gained_xp > (out_summary->combat_xp + out_summary->medal_xp + out_summary->match_bonus_xp))
	{
		out_summary->match_bonus_xp = out_summary->total_gained_xp - (out_summary->combat_xp + out_summary->medal_xp);
	}
	out_summary->start_xp = start_xp;
	out_summary->current_xp = end_xp;
	compute_mcc_rank_from_xp(start_xp, &out_summary->before_rank);
	compute_mcc_rank_from_xp(end_xp, &out_summary->after_rank);
	out_summary->promoted = (boolean)(
		out_summary->after_rank.tour_number > out_summary->before_rank.tour_number ||
		out_summary->after_rank.rank_in_tour > out_summary->before_rank.rank_in_tour);
}

void firefight_stats_notify_enemy_kill(
	short category,
	boolean headshot,
	boolean melee,
	boolean grenade,
	boolean boss_or_heavy,
	long points)
{
	long kill_xp = 50L;

	load_profile_records(NONE);
	if (session_is_tainted_for_competitive())
		return;
	if (headshot)
		g_career_stats.total_headshots++;
	if (category == _ff_challenge_cat_campaign)
		g_career_stats.campaign_kills++;
	if (headshot)
		kill_xp += 25L;
	if (melee || grenade)
		kill_xp += 25L;
	if (boss_or_heavy)
		kill_xp += 100L;
	s_session_combat_xp += kill_xp;
	firefight_stats_add_xp(kill_xp, NULL);

	advance_challenge_metric(category, _chal_metric_kills, 1);
	faber_events_notify_progress("kills", 1);
	if (headshot)
	{
		advance_challenge_metric(category, _chal_metric_headshots, 1);
		faber_events_notify_progress("headshots", 1);
	}
	if (melee)
	{
		advance_challenge_metric(category, _chal_metric_melee, 1);
		advance_challenge_metric(category, _chal_metric_close_combat, 1);
	}
	if (grenade)
	{
		advance_challenge_metric(category, _chal_metric_grenades, 1);
		advance_challenge_metric(category, _chal_metric_close_combat, 1);
	}
	if (boss_or_heavy)
		advance_challenge_metric(category, _chal_metric_heavy_kills, 1);
	if (points > 0)
	{
		if (category == _ff_challenge_cat_firefight)
			s_session_score_reported_to_challenges += points;
		advance_challenge_metric(category, _chal_metric_score, points);
	}
	g_profile_records_dirty = TRUE;
}

void firefight_stats_notify_campaign_kill(boolean headshot)
{
	load_profile_records(NONE);
	if (session_is_tainted_for_competitive())
		return;
	g_career_stats.campaign_kills++;
	if (headshot)
		g_career_stats.total_headshots++;
	g_profile_records_dirty = TRUE;
}

void firefight_stats_get_skull_milestone_progress(
	long profile_index,
	long *out_campaign_kills,
	long *out_total_headshots,
	long *out_legendary_missions,
	long *out_ff_sets)
{
	static char const *const s_camp_levels[10] =
	{
		"levels\\a10\\a10", "levels\\a30\\a30", "levels\\a50\\a50",
		"levels\\b30\\b30", "levels\\b40\\b40", "levels\\c10\\c10",
		"levels\\c20\\c20", "levels\\c40\\c40", "levels\\d20\\d20",
		"levels\\d40\\d40"
	};
	long leg_missions = 0;
	short i;

	load_profile_records(profile_index);
	for (i = 0; i < 10; i++)
	{
		struct campaign_score_record crec;
		if (campaign_score_level_record(s_camp_levels[i], profile_index, &crec) &&
			crec.difficulty >= _game_difficulty_level_impossible)
		{
			leg_missions++;
		}
	}
	if (out_campaign_kills)
		*out_campaign_kills = MAX(g_career_stats.campaign_kills, g_career_stats.total_kills);
	if (out_total_headshots)
		*out_total_headshots = MAX(0L, g_career_stats.total_headshots);
	if (out_legendary_missions)
		*out_legendary_missions = leg_missions;
	if (out_ff_sets)
		*out_ff_sets = MAX(0L, g_career_stats.total_sets_completed);
}

short firefight_stats_get_challenges(
	long profile_index,
	short category,
	short period,
	struct firefight_challenge_view *out_list,
	short max_count)
{
	short active_idx[CHALLENGES_PER_BUCKET];
	short count;
	short i;

	if (!out_list || max_count <= 0)
		return 0;
	load_profile_records(profile_index);
	count = select_active_challenge_indices(category, period, active_idx, MIN(max_count, (short)CHALLENGES_PER_BUCKET));
	for (i = 0; i < count; i++)
	{
		short idx = active_idx[i];
		struct challenge_template_def const *def = &s_challenge_pool[idx];
		long prog = (period == _ff_challenge_period_daily) ? g_daily_progress[idx] : g_weekly_progress[idx];
		boolean done = is_challenge_done_bit(period, idx) || prog >= def->target;

		snprintf(out_list[i].title, sizeof(out_list[i].title), "%s", def->title);
		snprintf(out_list[i].description, sizeof(out_list[i].description), "%s", def->description);
		out_list[i].progress = MIN(prog, def->target);
		out_list[i].target = def->target;
		out_list[i].xp_reward = def->xp_reward;
		out_list[i].completed = done;
	}
	return count;
}

void firefight_stats_get_challenge_summary(
	long profile_index,
	short *out_daily_done,
	short *out_daily_total,
	short *out_weekly_done,
	short *out_weekly_total)
{
	short cat, k;
	short d_done = 0, d_total = 0;
	short w_done = 0, w_total = 0;

	load_profile_records(profile_index);
	for (cat = 0; cat < FIREFIGHT_CHALLENGE_CATEGORY_COUNT; cat++)
	{
		short d_idx[CHALLENGES_PER_BUCKET];
		short w_idx[CHALLENGES_PER_BUCKET];
		short dc = select_active_challenge_indices(cat, _ff_challenge_period_daily, d_idx, CHALLENGES_PER_BUCKET);
		short wc = select_active_challenge_indices(cat, _ff_challenge_period_weekly, w_idx, CHALLENGES_PER_BUCKET);

		d_total += dc;
		for (k = 0; k < dc; k++)
		{
			if (is_challenge_done_bit(_ff_challenge_period_daily, d_idx[k]) ||
				g_daily_progress[d_idx[k]] >= s_challenge_pool[d_idx[k]].target)
			{
				d_done++;
			}
		}

		w_total += wc;
		for (k = 0; k < wc; k++)
		{
			if (is_challenge_done_bit(_ff_challenge_period_weekly, w_idx[k]) ||
				g_weekly_progress[w_idx[k]] >= s_challenge_pool[w_idx[k]].target)
			{
				w_done++;
			}
		}
	}

	if (out_daily_done)
		*out_daily_done = d_done;
	if (out_daily_total)
		*out_daily_total = d_total;
	if (out_weekly_done)
		*out_weekly_done = w_done;
	if (out_weekly_total)
		*out_weekly_total = w_total;
}

/* ---------- Extended Service Record, Pinned Achievements, Country & Identity Helpers */

boolean firefight_stats_get_campaign_mission(long profile_index, short mission_index, struct firefight_campaign_mission_rec *out_rec)
{
	static char const *const s_camp_levels[10] =
	{
		"levels\\a10\\a10", "levels\\a30\\a30", "levels\\a50\\a50",
		"levels\\b30\\b30", "levels\\b40\\b40", "levels\\c10\\c10",
		"levels\\c20\\c20", "levels\\c40\\c40", "levels\\d20\\d20",
		"levels\\d40\\d40"
	};
	struct campaign_score_record crec;

	if (!out_rec || mission_index < 0 || mission_index >= FIREFIGHT_CAMPAIGN_MISSION_COUNT)
		return FALSE;

	load_profile_records(profile_index);
	*out_rec = g_camp_missions[mission_index];
	if (campaign_score_level_record(s_camp_levels[mission_index], profile_index, &crec))
	{
		if (crec.difficulty > out_rec->best_difficulty && crec.difficulty <= 3)
			out_rec->best_difficulty = crec.difficulty;
		if (crec.score > out_rec->best_score)
			out_rec->best_score = crec.score;
	}
	return TRUE;
}

short firefight_stats_get_recent_matches(long profile_index, struct firefight_recent_match *out_list, short max_count)
{
	short n, i;
	if (!out_list || max_count <= 0)
		return 0;
	load_profile_records(profile_index);
	n = MIN(g_recent_match_count, max_count);
	for (i = 0; i < n; i++)
		out_list[i] = g_recent_matches[i];
	return n;
}

void firefight_stats_get_pinned_achievements(long profile_index, short out_ids[4])
{
	short i;
	load_profile_records(profile_index);
	if (!out_ids)
		return;
	for (i = 0; i < 4; i++)
		out_ids[i] = g_pinned_achievements[i];
}

void firefight_stats_toggle_pinned_achievement(long profile_index, short ach_id)
{
	struct firefight_telemetry_session sync_session;
	short empty_idx = NONE;
	short i;
	if (ach_id < 0 || ach_id >= HALO_ACHIEVEMENT_COUNT)
		return;
	load_profile_records(profile_index);
	for (i = 0; i < 4; i++)
	{
		if (g_pinned_achievements[i] == ach_id)
		{
			short j;
			for (j = i; j < 3; j++)
				g_pinned_achievements[j] = g_pinned_achievements[j + 1];
			g_pinned_achievements[3] = NONE;
			save_profile_records(profile_index);
			fill_sync_telemetry_session(profile_index, "auto_sync", &sync_session);
			dispatch_telemetry_post_async(profile_index, &sync_session);
			return;
		}
		if (empty_idx == NONE && (g_pinned_achievements[i] < 0 || g_pinned_achievements[i] >= HALO_ACHIEVEMENT_COUNT))
			empty_idx = i;
	}
	if (empty_idx != NONE)
	{
		if (empty_idx > 0)
			memmove(&g_pinned_achievements[1], &g_pinned_achievements[0], sizeof(short) * (size_t)empty_idx);
	}
	else
	{
		memmove(&g_pinned_achievements[1], &g_pinned_achievements[0], sizeof(short) * 3);
	}
	g_pinned_achievements[0] = ach_id;
	save_profile_records(profile_index);
	fill_sync_telemetry_session(profile_index, "auto_sync", &sync_session);
	dispatch_telemetry_post_async(profile_index, &sync_session);
}

short firefight_stats_get_country_code_idx(long profile_index)
{
	load_profile_records(profile_index);
	return (short)PIN(g_country_code_idx, 0, FIREFIGHT_NAMEPLATE_FLAG_COUNT - 1);
}

void firefight_stats_set_country_code_idx(long profile_index, short country_idx)
{
	struct firefight_telemetry_session sync_session;
	load_profile_records(profile_index);
	g_country_code_idx = (short)PIN(country_idx, 0, FIREFIGHT_NAMEPLATE_FLAG_COUNT - 1);
	save_profile_records(profile_index);
	fill_sync_telemetry_session(profile_index, "auto_sync", &sync_session);
	dispatch_telemetry_post_async(profile_index, &sync_session);
}

char const *firefight_stats_country_code_str(short country_idx)
{
	return s_country_codes[PIN(country_idx, 0, FIREFIGHT_NAMEPLATE_FLAG_COUNT - 1)];
}

char const *firefight_stats_country_name_str(short country_idx)
{
	return s_country_names[PIN(country_idx, 0, FIREFIGHT_NAMEPLATE_FLAG_COUNT - 1)];
}

void firefight_stats_get_clan_tag(long profile_index, char *out_tag, size_t tag_sz)
{
	if (!out_tag || tag_sz == 0)
		return;
	load_profile_records(profile_index);
	snprintf(out_tag, tag_sz, "%s", g_clan_tag);
}

void firefight_stats_set_clan_tag(long profile_index, char const *tag)
{
	char clean[8];
	size_t n = 0;
	load_profile_records(profile_index);
	if (tag)
	{
		size_t i;
		for (i = 0; tag[i] && n < 6; i++)
		{
			unsigned char ch = (unsigned char)tag[i];
			if ((ch >= 'a' && ch <= 'z'))
				ch = (unsigned char)(ch - 'a' + 'A');
			if ((ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '_' || ch == '-')
				clean[n++] = (char)ch;
		}
	}
	clean[n] = '\0';
	snprintf(g_clan_tag, sizeof(g_clan_tag), "%s", clean);
	save_profile_records(profile_index);
}

void firefight_stats_force_save(long profile_index)
{
	struct firefight_telemetry_session sync_session;
	char cpath[512];
	struct posix_file_information existing_info;
	load_profile_records(profile_index);
	save_profile_records(profile_index);
	resolve_suite_cosmetics_path(cpath, sizeof(cpath));
	if (cpath[0] && posix_stat(cpath, &existing_info) == 0)
		write_suite_cosmetics_preserving_visor(cpath);
	fill_sync_telemetry_session(profile_index, "auto_sync", &sync_session);
	dispatch_telemetry_post_async(profile_index, &sync_session);
}

void firefight_stats_get_friend_code(long profile_index, char *out_code, size_t code_sz)
{
	size_t len;
	if (!out_code || code_sz == 0)
		return;
	load_profile_records(profile_index);
	len = strlen(g_player_id);
	if (len >= 4)
		snprintf(out_code, code_sz, "FBR-%s", g_player_id + (len - 4));
	else
		snprintf(out_code, code_sz, "FBR-1170");
}

void firefight_stats_get_api_base_url(char *out_base, size_t base_sz)
{
	char const *url = get_stats_telemetry_url();
	char *p;
	size_t l;
	if (!out_base || base_sz == 0)
		return;
	if (!stats_url_trim_https(url, out_base, base_sz))
	{
		snprintf(out_base, base_sz, "https://halostats.cc");
		return;
	}
	p = strstr(out_base, "/api/stats");
	if (p)
		*p = '\0';
	l = strlen(out_base);
	while (l > 0 && out_base[l - 1] == '/')
		out_base[--l] = '\0';
	if (strncmp(out_base, "https://", 8) != 0 || out_base[8] == '\0')
		snprintf(out_base, base_sz, "https://halostats.cc");
}

boolean firefight_stats_build_signed_headers_ex(
	char const *method,
	char const *path,
	char const *body,
	char *out_headers,
	size_t headers_sz)
{
	uint8_t body_digest[32];
	unsigned char ed_seed[32], ed_pub[32], ed_sig[64];
	char enroll_hex[65];
	char body_hash_hex[65];
	char sig_hex[65];
	char ed_pubkey_hex[80];
	char ed_sig_hex[129];
	char canonical[512];
	long ts;
	char const *req_method = (method && method[0]) ? method : "POST";
	char const *req_path = (path && path[0]) ? path : "/api/stats";
	char const *req_body = body ? body : "";
	boolean include_ct = (strcmp(req_method, "GET") != 0 && strcmp(req_method, "HEAD") != 0) ? TRUE : FALSE;

	if (!out_headers || headers_sz == 0)
		return FALSE;

	load_profile_records(NONE);
	if (!g_player_id[0])
		return FALSE;

	ts = (long)time(NULL);
	derive_wire_auth_secret(g_stats_key, enroll_hex);
	derive_ed25519_keypair(g_stats_key, ed_seed, ed_pub, ed_pubkey_hex);

	faber_sha256((uint8_t const *)req_body, strlen(req_body), body_digest);
	faber_bytes_to_hex(body_digest, 32, body_hash_hex);

	snprintf(canonical, sizeof(canonical), "%s\n%s\n%ld\n%s\n%s",
		req_method, req_path, ts, g_player_id, body_hash_hex);
	faber_hmac_sha256_hex(
		enroll_hex,
		strlen(enroll_hex),
		(uint8_t const *)canonical,
		strlen(canonical),
		sig_hex);
	p2p_ed25519_sign(ed_seed, ed_pub, canonical, (int)strlen(canonical), ed_sig);
	csmemset(ed_seed, 0, sizeof(ed_seed));
	faber_bytes_to_hex(ed_sig, 64, ed_sig_hex);

	snprintf(
		out_headers,
		headers_sz,
		"%s"
		"X-Faber-Player: %s\r\n"
		"X-Faber-Ts: %ld\r\n"
		"X-Faber-Enroll: %s\r\n"
		"X-Faber-Sig: %s\r\n"
		"X-Faber-PubKey: %s\r\n"
		"X-Faber-EdSig: %s\r\n",
		include_ct ? "Content-Type: application/json; charset=utf-8\r\n" : "",
		g_player_id,
		ts,
		enroll_hex,
		sig_hex,
		ed_pubkey_hex,
		ed_sig_hex);
	return TRUE;
}

boolean firefight_stats_build_signed_headers(
	char const *path,
	char const *body,
	char *out_headers,
	size_t headers_sz)
{
	return firefight_stats_build_signed_headers_ex("POST", path, body, out_headers, headers_sz);
}

boolean firefight_stats_get_ed25519_pubkey(long profile_index, char *out_buf, size_t out_sz)
{
	char pub_prefixed[80];
	if (!out_buf || out_sz == 0)
		return FALSE;
	load_profile_records(profile_index);
	derive_ed25519_keypair(g_stats_key, NULL, NULL, pub_prefixed);
	snprintf(out_buf, out_sz, "%s", pub_prefixed);
	return TRUE;
}

boolean firefight_stats_copy_key_to_clipboard(long profile_index)
{
	char pub[80];
	if (!firefight_stats_get_ed25519_pubkey(profile_index, pub, sizeof(pub)))
		return FALSE;
	platform_clipboard_set(pub);
	return TRUE;
}

boolean firefight_stats_reset_career(long profile_index, char const *scope_in)
{
	char const *scope = (scope_in && scope_in[0]) ? scope_in : "all";
	boolean reset_all = (strcmp(scope, "all") == 0);
	boolean reset_ff = (reset_all || strcmp(scope, "firefight") == 0);
	boolean reset_soc = (reset_all || strcmp(scope, "social") == 0);
	boolean reset_rk = (reset_all || strcmp(scope, "ranked") == 0);
	boolean reset_cust = (reset_all || strcmp(scope, "custom") == 0);

	profile_index = get_active_profile_index(profile_index);
	load_profile_records(profile_index);

	if (reset_ff)
	{
		g_career_stats.ff_matches = 0;
		g_career_stats.ff_kills = 0;
		g_career_stats.ff_deaths = 0;
		g_career_stats.ff_assists = 0;
		g_career_stats.ff_seconds = 0;
		g_career_stats.total_sets_completed = 0;
		g_career_stats.total_waves_cleared = 0;
		g_career_stats.total_boss_kills = 0;
	}
	if (reset_soc)
	{
		g_career_stats.mp_matches = 0;
		g_career_stats.mp_kills = 0;
		g_career_stats.mp_deaths = 0;
		g_career_stats.mp_assists = 0;
		g_career_stats.mp_score = 0;
		g_career_stats.mp_seconds = 0;
		csmemset(g_gametype_stats, 0, sizeof(g_gametype_stats));
	}
	if (reset_rk)
	{
		g_career_stats.ranked_matches = 0;
		g_career_stats.ranked_kills = 0;
		g_career_stats.ranked_deaths = 0;
		g_career_stats.ranked_assists = 0;
		g_career_stats.ranked_seconds = 0;
		g_career_stats.ranked_wins = 0;
		g_career_stats.ranked_losses = 0;
		g_career_stats.ranked_draws = 0;
		g_career_stats.ranked_points = 0;
		g_career_stats.ranked_csr = 0;
	}
	if (reset_cust)
	{
		csmemset(&g_custom_social_stats, 0, sizeof(g_custom_social_stats));
	}
	if (reset_all)
	{
		g_career_stats.total_score = 0;
		g_career_stats.best_kill_spree = 0;
		csmemset(g_career_stats.medal_counts, 0, sizeof(g_career_stats.medal_counts));
		csmemset(g_career_stats.mp_medal_counts, 0, sizeof(g_career_stats.mp_medal_counts));
		csmemset(g_career_stats.weapon_kills, 0, sizeof(g_career_stats.weapon_kills));
		g_career_stats.total_headshots = 0;
		g_recent_match_count = 0;
	}

	g_career_stats.total_matches = g_career_stats.ff_matches + g_career_stats.mp_matches + g_career_stats.ranked_matches;
	g_career_stats.total_kills = g_career_stats.ff_kills + g_career_stats.mp_kills + g_career_stats.ranked_kills;
	g_career_stats.total_deaths = g_career_stats.ff_deaths + g_career_stats.mp_deaths + g_career_stats.ranked_deaths;
	g_career_stats.total_assists = g_career_stats.ff_assists + g_career_stats.mp_assists + g_career_stats.ranked_assists;
	g_career_stats.total_seconds = g_career_stats.ff_seconds + g_career_stats.mp_seconds + g_career_stats.ranked_seconds;
	g_career_stats.reset_epoch++;

	save_profile_records(profile_index);

	if (config_boolean("stats.web_sync"))
	{
		char payload[256];
		snprintf(payload, sizeof(payload),
			"{\"action\":\"reset_stats\",\"player_id\":\"%s\",\"scope\":\"%s\",\"reset_epoch\":%ld}",
			g_player_id, scope, g_career_stats.reset_epoch);
		if (!fl_loader_is_hub_managed())
		{
			if (fl_loader_is_ready() && fl_loader_is_signed_in())
				fl_loader_submit_stats(payload);
		}
		else
		{
			char const *api_url = get_stats_telemetry_url();
			if (api_url && api_url[0])
			{
				struct firefight_telemetry_post_job *job =
					(struct firefight_telemetry_post_job *)calloc(1, sizeof(*job));
				if (job)
				{
					HANDLE thread_handle;
					snprintf(job->url, sizeof(job->url), "%s", api_url);
					job->json_payload = (char *)malloc(strlen(payload) + 1);
					if (job->json_payload)
					{
						strcpy(job->json_payload, payload);
						if (!firefight_stats_build_signed_headers("/api/stats", job->json_payload, job->headers, sizeof(job->headers)))
							snprintf(job->headers, sizeof(job->headers), "Content-Type: application/json; charset=utf-8\r\n");
						thread_handle = CreateThread(NULL, 0, stats_telemetry_thread_proc, job, 0, NULL);
						if (thread_handle)
							CloseHandle(thread_handle);
						else
						{
							free(job->json_payload);
							free(job);
						}
					}
					else
					{
						free(job);
					}
				}
			}
		}
	}
	return TRUE;
}
