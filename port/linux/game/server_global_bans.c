/*
 * SERVER_GLOBAL_BANS.C
 * Suite-wide Ed25519-signed banlist fetcher, atomic cache, and fail-open
 * join checker keyed strictly on verified player_id / Ed25519 pubkey / HWID SHA-256
 * (never raw IPs). Strict C89 (gnu89), -Wall -Wextra clean.
 */

#include "server_global_bans.h"

#include "../src/community_net.h"
#include "../src/port_config.h"

#define GB_P2P_KEY_SIZE       32
#define GB_P2P_SIGNATURE_SIZE 64
extern int p2p_ed25519_verify(
	const unsigned char *public_key,
	const void *message,
	int size,
	const unsigned char *signature);

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#include <direct.h>
#ifndef GB_MOVEFILE_DECLARED
#define GB_MOVEFILE_DECLARED
__declspec(dllimport) int __stdcall MoveFileExA(
	const char *lpExistingFileName,
	const char *lpNewFileName,
	unsigned long dwFlags);
#endif
#else
#include <sys/stat.h>
#endif

#define GLOBAL_BANS_MAX_ENTRIES   512
#define GLOBAL_BANS_ID_SIZE       96
#define GLOBAL_BANS_REASON_SIZE   128
#define GLOBAL_BANS_CACHE_REL     "Faber_data/cache/global_bans.json"
#define GLOBAL_BANS_CACHE_TMP     "Faber_data/cache/global_bans.json.tmp"
#define GLOBAL_BANS_POLL_SEC      300UL
#define GLOBAL_BANS_MAX_BODY      49152

struct global_ban_entry
{
	char id[GLOBAL_BANS_ID_SIZE];
	char reason[GLOBAL_BANS_REASON_SIZE];
	unsigned long expires_at;
};

static struct global_ban_entry s_bans[GLOBAL_BANS_MAX_ENTRIES];
static int s_ban_count = 0;
static unsigned long s_last_sync_unix = 0;
static unsigned long s_next_poll_unix = 0;
static int s_fetch_ticket = 0;
static int s_initialized = 0;
static int s_runtime_override = -1;

static int gb_hex_val(char c)
{
	if (c >= '0' && c <= '9') return c - '0';
	if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
	if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
	return -1;
}

static int gb_hex_decode(const char *hex, unsigned char *out, int out_bytes)
{
	int i;
	if (!hex || !out || out_bytes <= 0)
		return 0;
	if (strncmp(hex, "ed25519:", 8) == 0)
		hex += 8;
	if ((int)strlen(hex) != out_bytes * 2)
		return 0;
	for (i = 0; i < out_bytes; i++)
	{
		int hi = gb_hex_val(hex[i * 2]);
		int lo = gb_hex_val(hex[i * 2 + 1]);
		if (hi < 0 || lo < 0)
			return 0;
		out[i] = (unsigned char)((hi << 4) | lo);
	}
	return 1;
}

static int gb_streq_ci(const char *a, const char *b)
{
	if (!a || !b)
		return 0;
	while (*a && *b)
	{
		int ca = tolower((unsigned char)*a);
		int cb = tolower((unsigned char)*b);
		if (ca != cb)
			return 0;
		a++;
		b++;
	}
	return *a == *b;
}

static int gb_is_ip_literal(const char *s)
{
	int dots = 0;
	int colons = 0;
	int digits = 0;
	const char *p;

	if (!s || !s[0])
		return 0;
	for (p = s; *p; p++)
	{
		if (*p == '.') dots++;
		else if (*p == ':') colons++;
		else if (*p >= '0' && *p <= '9') digits++;
		else if (!((*p >= 'a' && *p <= 'f') || (*p >= 'A' && *p <= 'F')))
			return 0;
	}
	if (dots == 3 && colons == 0 && digits >= 4)
		return 1;
	if (colons >= 2 && dots == 0)
		return 1;
	return 0;
}

static void gb_ensure_cache_dir(void)
{
#ifdef _WIN32
	_mkdir("Faber_data");
	_mkdir("Faber_data/cache");
#else
	mkdir("Faber_data", 0755);
	mkdir("Faber_data/cache", 0755);
#endif
}

static int gb_json_extract_string(const char *json, const char *key, char *out, int out_sz)
{
	char needle[64];
	const char *p;
	const char *s;
	int pos = 0;

	if (!json || !key || !out || out_sz <= 0)
		return 0;
	out[0] = 0;
	snprintf(needle, sizeof(needle), "\"%s\"", key);
	p = strstr(json, needle);
	if (!p)
		return 0;
	p += strlen(needle);
	while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
	if (*p != ':')
		return 0;
	p++;
	while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
	if (*p != '"')
		return 0;
	p++;
	s = p;
	while (*s && *s != '"' && pos < out_sz - 1)
	{
		if (*s == '\\' && s[1])
		{
			s++;
			if (*s == '"' || *s == '\\' || *s == '/')
				out[pos++] = *s++;
			else if (*s == 'n' || *s == 'r' || *s == 't')
			{
				out[pos++] = ' ';
				s++;
			}
			else
			{
				out[pos++] = *s++;
			}
		}
		else
		{
			out[pos++] = *s++;
		}
	}
	out[pos] = 0;
	return (*s == '"');
}

static int gb_json_extract_ulong(const char *json, const char *key, unsigned long *out_val)
{
	char needle[64];
	const char *p;
	char *endp = NULL;
	unsigned long v;

	if (!json || !key || !out_val)
		return 0;
	snprintf(needle, sizeof(needle), "\"%s\"", key);
	p = strstr(json, needle);
	if (!p)
		return 0;
	p += strlen(needle);
	while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
	if (*p != ':')
		return 0;
	p++;
	while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
	v = strtoul(p, &endp, 10);
	if (endp == p)
		return 0;
	*out_val = v;
	return 1;
}

static void gb_write_cache_atomic(const char *json)
{
	FILE *f;
	size_t len;

	if (!json)
		return;
	len = strlen(json);
	if (len == 0 || len >= GLOBAL_BANS_MAX_BODY)
		return;
	gb_ensure_cache_dir();
	f = fopen(GLOBAL_BANS_CACHE_TMP, "wb");
	if (!f)
		return;
	if (fwrite(json, 1, len, f) != len)
	{
		fclose(f);
		remove(GLOBAL_BANS_CACHE_TMP);
		return;
	}
	fclose(f);
#ifdef _WIN32
	/* MOVEFILE_REPLACE_EXISTING (0x1) | MOVEFILE_WRITE_THROUGH (0x8) */
	if (!MoveFileExA(GLOBAL_BANS_CACHE_TMP, GLOBAL_BANS_CACHE_REL, 0x1UL | 0x8UL))
		remove(GLOBAL_BANS_CACHE_TMP);
#else
	if (rename(GLOBAL_BANS_CACHE_TMP, GLOBAL_BANS_CACHE_REL) != 0)
		remove(GLOBAL_BANS_CACHE_TMP);
#endif
}

int server_global_bans_enabled(void)
{
	const char *cfg;
	const char *suite_mode;
	if (s_runtime_override >= 0)
		return s_runtime_override;
	cfg = config_string("server.global_bans");
	if (cfg && cfg[0])
	{
		if (gb_streq_ci(cfg, "true") || strcmp(cfg, "1") == 0 || gb_streq_ci(cfg, "on"))
			return 1;
		if (gb_streq_ci(cfg, "false") || strcmp(cfg, "0") == 0 || gb_streq_ci(cfg, "off"))
			return 0;
	}
	suite_mode = getenv("HALO_SUITE_MODE");
	if (suite_mode && strcmp(suite_mode, "faberce") == 0)
		return 1;
	return 0;
}

void server_global_bans_set_enabled(int enabled)
{
	if (enabled < 0)
		s_runtime_override = -1;
	else
		s_runtime_override = enabled ? 1 : 0;
}

int server_global_bans_apply_json(
	const char *json,
	const char *pubkey_hex,
	unsigned long now_unix,
	int write_cache)
{
	unsigned char pubkey[GB_P2P_KEY_SIZE];
	unsigned char sig[GB_P2P_SIGNATURE_SIZE];
	char sig_hex[160];
	char *payload = NULL;
	const char *arr;
	const char *cur;
	struct global_ban_entry next_bans[GLOBAL_BANS_MAX_ENTRIES];
	int next_count = 0;
	unsigned long expires_at = 0;
	unsigned long gen_at = 0;

	if (!json || !pubkey_hex || !pubkey_hex[0])
		return 0;
	if (!gb_hex_decode(pubkey_hex, pubkey, GB_P2P_KEY_SIZE))
		return 0;
	if (!gb_json_extract_string(json, "sig_hex", sig_hex, (int)sizeof(sig_hex)))
		return 0;
	if (!gb_hex_decode(sig_hex, sig, GB_P2P_SIGNATURE_SIZE))
		return 0;

	payload = (char *)malloc(GLOBAL_BANS_MAX_BODY);
	if (!payload)
		return 0;
	if (!gb_json_extract_string(json, "payload", payload, GLOBAL_BANS_MAX_BODY))
	{
		free(payload);
		return 0;
	}
	if (!p2p_ed25519_verify(pubkey, payload, (int)strlen(payload), sig))
	{
		free(payload);
		return 0;
	}

	/* String-aware scan for top-level snapshot expires_at / generated_at
	 * after the closing ']' of "bans":[...], ignoring ']' inside JSON strings. */
	arr = strstr(payload, "\"bans\"");
	{
		const char *arr_open = arr ? strchr(arr, '[') : NULL;
		const char *arr_close = NULL;
		if (arr_open)
		{
			const char *q = arr_open + 1;
			int in_str = 0;
			int depth = 1;
			while (*q)
			{
				if (in_str)
				{
					if (*q == '\\' && q[1]) q++;
					else if (*q == '"') in_str = 0;
				}
				else
				{
					if (*q == '"') in_str = 1;
					else if (*q == '[') depth++;
					else if (*q == ']')
					{
						depth--;
						if (depth == 0)
						{
							arr_close = q;
							break;
						}
					}
				}
				q++;
			}
		}
		{
			const char *top_search = arr_close ? (arr_close + 1) : payload;
			if (!gb_json_extract_ulong(top_search, "expires_at", &expires_at))
				gb_json_extract_ulong(json, "expires_at", &expires_at);
			if (expires_at > 0 && now_unix > expires_at)
			{
				free(payload);
				return 0;
			}
			if (!gb_json_extract_ulong(top_search, "generated_at", &gen_at))
				gb_json_extract_ulong(json, "generated_at", &gen_at);
		}
		if (arr_open && arr_close)
		{
			cur = arr_open + 1;
			while (cur < arr_close && next_count < GLOBAL_BANS_MAX_ENTRIES)
			{
				const char *obj = NULL;
				const char *end = NULL;
				const char *scan = cur;
				int in_str = 0;
				int depth = 0;
				char obj_buf[512];
				size_t obj_len;
				char pid[GLOBAL_BANS_ID_SIZE];
				char reason[GLOBAL_BANS_REASON_SIZE];
				unsigned long exp = 0;

				while (scan < arr_close)
				{
					if (in_str)
					{
						if (*scan == '\\' && scan + 1 < arr_close) scan++;
						else if (*scan == '"') in_str = 0;
					}
					else
					{
						if (*scan == '"') in_str = 1;
						else if (*scan == '{')
						{
							if (depth == 0) obj = scan;
							depth++;
						}
						else if (*scan == '}' && depth > 0)
						{
							depth--;
							if (depth == 0)
							{
								end = scan;
								break;
							}
						}
					}
					scan++;
				}
				if (!obj || !end)
					break;
				obj_len = (size_t)(end - obj + 1);
				if (obj_len >= sizeof(obj_buf))
					obj_len = sizeof(obj_buf) - 1;
				memcpy(obj_buf, obj, obj_len);
				obj_buf[obj_len] = 0;

				pid[0] = 0;
				reason[0] = 0;
				gb_json_extract_string(obj_buf, "player_id", pid, (int)sizeof(pid));
				gb_json_extract_string(obj_buf, "reason", reason, (int)sizeof(reason));
				gb_json_extract_ulong(obj_buf, "expires_at", &exp);

				if (pid[0] && !gb_is_ip_literal(pid) && (exp == 0 || exp > now_unix))
				{
					snprintf(next_bans[next_count].id, sizeof(next_bans[next_count].id), "%s", pid);
					snprintf(next_bans[next_count].reason, sizeof(next_bans[next_count].reason), "%s", reason);
					next_bans[next_count].expires_at = exp;
					next_count++;
				}
				cur = end + 1;
			}
		}
	}

	free(payload);
	memcpy(s_bans, next_bans, sizeof(struct global_ban_entry) * (size_t)next_count);
	s_ban_count = next_count;
	s_last_sync_unix = gen_at ? gen_at : now_unix;
	if (write_cache)
		gb_write_cache_atomic(json);
	return 1;
}

void server_global_bans_init(void)
{
	FILE *f;
	long fsz;
	char *buf;
	const char *pub;

	if (s_initialized)
		return;
	s_initialized = 1;
	pub = config_string("server.global_bans_pubkey");
	if (!pub || !pub[0])
		return;
	f = fopen(GLOBAL_BANS_CACHE_REL, "rb");
	if (!f)
		return;
	if (fseek(f, 0, SEEK_END) != 0 || (fsz = ftell(f)) <= 0 || fsz >= GLOBAL_BANS_MAX_BODY)
	{
		fclose(f);
		return;
	}
	fseek(f, 0, SEEK_SET);
	buf = (char *)malloc((size_t)fsz + 1u);
	if (!buf)
	{
		fclose(f);
		return;
	}
	if (fread(buf, 1, (size_t)fsz, f) == (size_t)fsz)
	{
		buf[fsz] = 0;
		server_global_bans_apply_json(buf, pub, (unsigned long)time(NULL), 0);
	}
	free(buf);
	fclose(f);
}

void server_global_bans_refresh_now(void)
{
	const char *url;
	if (!s_initialized)
		server_global_bans_init();
	if (s_fetch_ticket > 0)
		return;
	url = config_string("server.global_bans_url");
	if (!url || !url[0])
		url = COMMUNITY_NET_DEFAULT_SERVER "/api/blam-live/bans";
	if (strncmp(url, "https://", 8) != 0 && strncmp(url, "http://127.0.0.1", 16) != 0)
		return;
	s_fetch_ticket = community_net_get(url, "Accept: application/json\r\n", GLOBAL_BANS_MAX_BODY);
	s_next_poll_unix = (unsigned long)time(NULL) + GLOBAL_BANS_POLL_SEC;
}

void server_global_bans_tick(void)
{
	unsigned long now = (unsigned long)time(NULL);

	if (!s_initialized)
		server_global_bans_init();
	if (!server_global_bans_enabled())
		return;

	if (s_fetch_ticket > 0)
	{
		int status = 0;
		char *ans = (char *)malloc(GLOBAL_BANS_MAX_BODY);
		int rc;
		if (!ans)
			return;
		rc = community_net_poll(s_fetch_ticket, &status, ans, GLOBAL_BANS_MAX_BODY);
		if (rc == _community_net_waiting)
		{
			free(ans);
			return;
		}
		s_fetch_ticket = 0;
		if (rc == _community_net_answered && status == 200)
		{
			const char *pub = config_string("server.global_bans_pubkey");
			if (pub && pub[0])
				server_global_bans_apply_json(ans, pub, now, 1);
		}
		free(ans);
		return;
	}

	if (now >= s_next_poll_unix)
		server_global_bans_refresh_now();
}

int server_global_bans_check(
	const char *player_id,
	const char *ed25519_pubkey,
	const char *hwid_sha256,
	char *out_reason,
	int out_reason_size)
{
	int i;
	unsigned long now = (unsigned long)time(NULL);

	if (out_reason && out_reason_size > 0)
		out_reason[0] = 0;
	if (!server_global_bans_enabled())
		return 0;

	for (i = 0; i < s_ban_count; i++)
	{
		if (s_bans[i].expires_at > 0 && now > s_bans[i].expires_at)
			continue;
		if ((player_id && player_id[0] && gb_streq_ci(s_bans[i].id, player_id)) ||
			(ed25519_pubkey && ed25519_pubkey[0] && gb_streq_ci(s_bans[i].id, ed25519_pubkey)) ||
			(hwid_sha256 && hwid_sha256[0] && gb_streq_ci(s_bans[i].id, hwid_sha256)))
		{
			if (out_reason && out_reason_size > 0)
				snprintf(out_reason, (size_t)out_reason_size, "%s",
					s_bans[i].reason[0] ? s_bans[i].reason : "banned by suite moderation");
			return 1;
		}
	}
	return 0;
}

int server_global_bans_count(void)
{
	return s_ban_count;
}

unsigned long server_global_bans_last_sync(void)
{
	return s_last_sync_unix;
}
